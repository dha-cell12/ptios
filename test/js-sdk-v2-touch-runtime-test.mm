#import <Foundation/Foundation.h>
#import <JavaScriptCore/JavaScriptCore.h>
#include "../shared/jsruntime/TLinkJSTouchBindings.h"
#include "../shared/jsruntime/TLinkJSTouchBrokerDriver.h"
#include "../shared/jsruntime/TLinkJSTouchNative.h"
#include "../shared/jsruntime/TLinkJSTouchRPCBindings.h"
#import "../shared/jsruntime/TLinkJSSDKBootstrap.h"
#include "js-sdk-v2-touch-driver.h"
#include <cassert>
#include <cstdio>
using namespace TLinkJSSDK;
using namespace TLinkJSSDK::Touch;
using TLinkJSTouchTest::FakeDriver;
static NSDictionary *tap(){return @{@"type":@"tap",@"x":@10,@"y":@20,@"space":@"touch-pixels",@"durationMs":@20};}
static size_t nativeDowns=0,nativeUps=0;
static int lastNativeX=-1,lastNativeY=-1;
static Code nativeAuthorization=Code::OK;
static bool nativeNoClient=false,nativeRevokeAfterDown=false;
static bool fixtureNumericFrame(const TLinkTouchPoint *points,int count){
    InputBroker::Frame input(processInputBroker(),points,count);if(!input)return false;
    if(nativeNoClient){recordDispatch(Delivery::Rejected);return false;}
    if(!permitDispatch()){recordDispatch(Delivery::Rejected);return false;}
    input.dispatching();
    for(int i=0;i<count;++i){
        if(points[i].type==1){++nativeDowns;lastNativeX=points[i].x;lastNativeY=points[i].y;if(nativeRevokeAfterDown)nativeAuthorization=Code::LicenseRequired;}
        if(points[i].type==0)++nativeUps;
    }
    recordDispatch(Delivery::Accepted);input.commit();return true;
}
struct ThrowingDriver : FakeDriver {
    Delivery emit(const Owner &o,uint64_t lease,Phase phase,unsigned finger,const TLinkJSSDK::Touch::Point &p,bool cleanup)override{
        if(phase==Phase::Down){down=true;++downs;@throw [NSException exceptionWithName:@"Fixture" reason:@"partial native DOWN" userInfo:nil];}
        return FakeDriver::emit(o,lease,phase,finger,p,cleanup);
    }
};
static void remoteCases(){
    const auto original=nativeEndpointSnapshot();
    @try {
        nativeAuthorization=Code::OK;nativeNoClient=false;nativeRevokeAfterDown=false;nativeDowns=0;nativeUps=0;
        installNativeEndpoint(numericEndpoint(NativePlatform::Rootfull,[]{return nativeAuthorization;},
            [](double &w,double &h){w=1242;h=2208;return true;},fixtureNumericFrame));
        NSDictionary *owner=RPC::identity(@"helper",@"session",@"run");
        uint64_t now=TLinkHelperIO::nowMs();RPC::Window window{now,TLinkSaturatedTimeAdd(now,RPC::WindowMs)};
        // Exercise the strong C++ out-reference used by the Root/helper callers
        // under ARC, retaining the validated body after its input scope ends.
        NSDictionary *__strong parsedBody=nil;RPC::Window parsedWindow;
        @autoreleasepool {
            NSDictionary *request=RPC::request(owner,window);
            assert(RPC::readRequest(RPC::snapshotMethod(),@[request],owner,parsedBody,parsedWindow));
            assert(parsedBody==request);
        }
        assert([parsedBody[@"owner"] isEqual:owner]&&parsedWindow.issued==window.issued&&parsedWindow.expires==window.expires);
        NSDictionary *snapshot=RPC::serve(RPC::snapshotMethod(),@[RPC::request(owner,window)],owner,[]{return Code::OK;});
        assert([snapshot[@"value"][@"status"] isEqual:@"ok"]&&nativeDowns==0&&nativeUps==0);
        unsigned effects=0,mode=0;Code stopped=Code::OK;
        auto driver=std::make_shared<RPC::RemoteDriver>(owner,snapshot,[&](NSString *method,NSDictionary *body)->NSDictionary *{
            ++effects;assert([method isEqual:RPC::effectMethod()]&&[body[@"owner"] isEqual:owner]);
            assert([body[@"contract"] isEqual:@"sdk_v2_touch_rpc_2"]);
            assert([body[@"geometry"][@"space"] isEqual:@"touch-pixels"]&&[body[@"geometry"][@"generation"] isEqual:snapshot[@"value"][@"geometry"][@"generation"]]);
            if(mode==1)return nil; // Lost reply after publication: never send again.
            if(mode==2)return @{@"ok":@YES,@"code":@"ok",@"value":@{
                @"completedCommands":@1,@"injectedFrames":@99999,@"effect":@"injected",@"cleanupComplete":@YES,@"physicalCompletionVerified":@NO}};
            return RPC::serve(method,@[body],owner,[&]{return stopped;});
        },[&]{return stopped;});
        NSDictionary *response=invoke(Operation::TouchBatch,@[tap(),tap()],driver);
        assert([response[@"ok"] boolValue]&&effects==1&&nativeDowns==2&&nativeUps==2);
        assert([response[@"value"][@"completedCommands"] intValue]==2&&[response[@"value"][@"injectedFrames"] intValue]==4);
        assert(![response[@"value"][@"physicalCompletionVerified"] boolValue]);
        // Whole batch must fit the same transport deadline before any call.
        NSMutableDictionary *longTap=[tap() mutableCopy];longTap[@"durationMs"]=@5000;
        assert([invoke(Operation::TouchTap,longTap,driver)[@"code"] isEqual:@"timeout"]&&effects==1&&nativeDowns==2);
        mode=1;response=invoke(Operation::TouchTap,tap(),driver);
        assert([response[@"code"] isEqual:@"outcome_uncertain"]&&! [response[@"progress"][@"cleanupComplete"] boolValue]&&effects==2);
        mode=2;response=invoke(Operation::TouchTap,tap(),driver);
        assert([response[@"code"] isEqual:@"outcome_uncertain"]&&effects==3);
        mode=0;stopped=Code::Cancelled;
        assert([invoke(Operation::TouchTap,tap(),driver)[@"code"] isEqual:@"cancelled"]&&effects==3);
        stopped=Code::OK;
        NSMutableDictionary *bad=[snapshot mutableCopy];NSMutableDictionary *meta=[snapshot[@"value"] mutableCopy];
        meta[@"owner"]=RPC::identity(@"helper",@"other",@"run");bad[@"value"]=meta;
        auto stranger=std::make_shared<RPC::RemoteDriver>(owner,bad,RPC::Send{},[]{return Code::OK;});
        assert(stranger->availability()==Code::Unsupported);
        // Receiver refuses wrong owner, unrelated revision, invalid op and expiry before any new frames.
        now=TLinkHelperIO::nowMs();window=RPC::Window{now,TLinkSaturatedTimeAdd(now,RPC::WindowMs)};
        NSMutableDictionary *body=[RPC::request(owner,window) mutableCopy];
        body[@"operation"]=@(static_cast<unsigned>(Operation::TouchTap));body[@"value"]=tap();
        body[@"geometry"]=@{@"width":@1243,@"height":@2208,@"space":@"touch-pixels",@"generation":snapshot[@"value"][@"geometry"][@"generation"]};
        assert([RPC::serve(RPC::effectMethod(),@[body],owner,[]{return Code::OK;})[@"code"] isEqual:@"context_changed"]);
        assert([RPC::serve(RPC::effectMethod(),@[body],RPC::identity(@"helper",@"session",@"other"),[]{return Code::OK;})[@"code"] isEqual:@"owner_mismatch"]);
        body[@"operation"]=@9999;
        assert([RPC::serve(RPC::effectMethod(),@[body],owner,[]{return Code::OK;})[@"code"] isEqual:@"invalid_argument"]);
        const auto expired=RPC::Window{now>1?now-2:0,now>1?now-1:1};
        assert([RPC::serve(RPC::snapshotMethod(),@[RPC::request(owner,expired)],owner,[]{return Code::OK;})[@"code"] isEqual:@"timeout"]);
        assert(nativeDowns==2&&nativeUps==2);
        // The new wire is explicit driver space, never interpreted as script space.
        NSMutableDictionary *geometry=[snapshot[@"value"][@"geometry"] mutableCopy];body[@"geometry"]=geometry;
        body[@"operation"]=@(static_cast<unsigned>(Operation::TouchTap));body[@"value"]=tap();
        body[@"contract"]=@"sdk_v2_touch_rpc_1";
        assert([RPC::serve(RPC::effectMethod(),@[body],owner,[]{return Code::OK;})[@"code"] isEqual:@"owner_mismatch"]);
        body[@"contract"]=RPC::contract();
        NSMutableDictionary *oldSnapshot=[snapshot mutableCopy],*oldMeta=[snapshot[@"value"] mutableCopy];
        oldMeta[@"contract"]=@"sdk_v2_touch_rpc_1";oldSnapshot[@"value"]=oldMeta;
        auto oldPeer=std::make_shared<RPC::RemoteDriver>(owner,oldSnapshot,RPC::Send{},[]{return Code::OK;});
        assert(oldPeer->availability()==Code::Unsupported);
        for(id invalidSpace in @[@"native-pixels",@"normalized", @"unknown", NSNull.null]){
            NSMutableDictionary *invalid=[tap() mutableCopy];invalid[@"space"]=invalidSpace;if([invalidSpace isEqual:@"normalized"]){invalid[@"x"]=@0.2;invalid[@"y"]=@0.3;}body[@"value"]=invalid;
            assert([RPC::serve(RPC::effectMethod(),@[body],owner,[]{return Code::OK;})[@"code"] isEqual:@"invalid_argument"]);
        }
        NSMutableDictionary *omitted=[tap() mutableCopy];[omitted removeObjectForKey:@"space"];body[@"value"]=omitted;
        assert([RPC::serve(RPC::effectMethod(),@[body],owner,[]{return Code::OK;})[@"code"] isEqual:@"invalid_argument"]);
        body[@"operation"]=@(static_cast<unsigned>(Operation::TouchBatch));
        body[@"value"]=@[tap(),@{@"type":@"gesture",@"durationMs":@20,@"points":@[@{@"x":@1,@"y":@2,@"space":@"touch-pixels"},@{@"x":@0.3,@"y":@0.4,@"space":@"normalized"}]}];
        assert([RPC::serve(RPC::effectMethod(),@[body],owner,[]{return Code::OK;})[@"code"] isEqual:@"invalid_argument"]);
        body[@"operation"]=@(static_cast<unsigned>(Operation::TouchTap));body[@"value"]=tap();
        geometry[@"space"]=@"native-pixels";
        assert([RPC::serve(RPC::effectMethod(),@[body],owner,[]{return Code::OK;})[@"code"] isEqual:@"invalid_argument"]);
        geometry[@"space"]=@"touch-pixels";geometry[@"generation"]=@0;
        assert([RPC::serve(RPC::effectMethod(),@[body],owner,[]{return Code::OK;})[@"code"] isEqual:@"invalid_argument"]);
        geometry[@"generation"]=@([snapshot[@"value"][@"geometry"][@"generation"] unsignedLongLongValue]+1);
        assert([RPC::serve(RPC::effectMethod(),@[body],owner,[]{return Code::OK;})[@"code"] isEqual:@"context_changed"]);
        assert(effects==3&&nativeDowns==2&&nativeUps==2);
        NSMutableDictionary *normalized=[tap() mutableCopy];normalized[@"space"]=@"normalized";normalized[@"x"]=@0.5;normalized[@"y"]=@0.5;
        response=invoke(Operation::TouchTap,normalized,driver);
        assert([response[@"ok"] boolValue]&&effects==4&&nativeDowns==3&&nativeUps==3&&lastNativeX==621&&lastNativeY==1104);
        normalized[@"space"]=@"native-pixels";normalized[@"x"]=@10;normalized[@"y"]=@20;
        assert([invoke(Operation::TouchTap,normalized,driver)[@"code"] isEqual:@"geometry_transform_unsupported"]&&effects==4&&nativeDowns==3);
        [normalized removeObjectForKey:@"space"];
        assert([invoke(Operation::TouchTap,normalized,driver)[@"code"] isEqual:@"invalid_argument"]&&effects==4&&nativeDowns==3);
        normalized[@"space"]=@"unknown";
        assert([invoke(Operation::TouchTap,normalized,driver)[@"code"] isEqual:@"invalid_argument"]&&effects==4&&nativeDowns==3);
        // Re-register the same dimensions; a stale helper generation cannot dispatch.
        installNativeEndpoint(numericEndpoint(NativePlatform::Rootfull,[]{return nativeAuthorization;},
            [](double &w,double &h){w=1242;h=2208;return true;},fixtureNumericFrame));
        response=invoke(Operation::TouchTap,tap(),driver);
        assert([response[@"code"] isEqual:@"context_changed"]&&effects==5&&nativeDowns==3&&nativeUps==3);
        driver->close();assert(driver->availability()==Code::Cancelled);
    }@finally{installNativeEndpoint(original);}
}
int main(){@autoreleasepool{
    remoteCases();
    for(NSNumber *duration in @[@1,@10,@20,@21,@100,@300,@1000]){
        auto driver=std::make_shared<FakeDriver>();NSMutableDictionary *value=[tap() mutableCopy];value[@"durationMs"]=duration;
        NSDictionary *result=invoke(Operation::TouchTap,value,driver);
        assert([result[@"ok"] boolValue]&&driver->deadlines.back()==100000+duration.unsignedLongLongValue*1000000);
        assert(!result[@"raw"]&&!result[@"parts"]&&![result[@"value"][@"physicalCompletionVerified"] boolValue]);
    }
    for(id bad in @[@YES,@"20",@0,@-1,@60001,@1.5,NSNull.null]){
        auto driver=std::make_shared<FakeDriver>();NSMutableDictionary *value=[tap() mutableCopy];value[@"durationMs"]=bad;
        NSDictionary *result=invoke(Operation::TouchTap,value,driver);
        assert([result[@"code"] isEqual:@"invalid_argument"]&&driver->acquireCalls==0);
    }
    {auto driver=std::make_shared<FakeDriver>();NSMutableDictionary *press=[tap() mutableCopy];press[@"type"]=@"longPress";
        assert([invoke(Operation::TouchLongPress,press,driver)[@"ok"] boolValue]);
        NSDictionary *gesture=@{@"type":@"gesture",@"points":@[@{@"x":@1,@"y":@2,@"space":@"touch-pixels"},@{@"x":@10,@"y":@20,@"space":@"touch-pixels"},@{@"x":@30,@"y":@40,@"space":@"touch-pixels"}],@"durationMs":@21,@"finger":@3};
        assert([invoke(Operation::TouchGesture,gesture,driver)[@"ok"] boolValue]);
        assert(driver->downs==2&&driver->reserved==8&&!driver->down&&!driver->held);}
    {auto driver=std::make_shared<FakeDriver>();NSMutableDictionary *bad=[tap() mutableCopy];bad[@"task"]=@62;
        assert([invoke(Operation::TouchBatch,@[tap(),bad],driver)[@"code"] isEqual:@"invalid_argument"]&&driver->downs==0);
        assert([invoke(Operation(62),tap(),driver)[@"code"] isEqual:@"invalid_argument"]);
        bad=[tap() mutableCopy];bad[@"x"]=@10.5;
        assert([invoke(Operation::TouchTap,bad,driver)[@"code"] isEqual:@"invalid_argument"]&&driver->downs==0);
        bad[@"x"]=[NSDecimalNumber decimalNumberWithString:@"10.0000000000000000001"];
        assert([invoke(Operation::TouchTap,bad,driver)[@"code"] isEqual:@"invalid_argument"]&&driver->downs==0);
        assert([invoke(Operation::TouchBatch,@[@"6210;;20"],driver)[@"code"] isEqual:@"invalid_argument"]);}
    {auto driver=std::make_shared<ThrowingDriver>();NSDictionary *result=invoke(Operation::TouchTap,tap(),driver);
        assert([result[@"code"] isEqual:@"outcome_uncertain"]&&[result[@"progress"][@"cleanupComplete"] boolValue]);
        assert(driver->downs==1&&driver->ups==1&&!driver->down&&!driver->held);}
    {InputBroker broker;Owner owner{1,2,3};size_t downs=0,ups=0,retired=0;uint64_t clock=1;
        DriverCallbacks callbacks;callbacks.admission=[]{return Code::OK;};
        callbacks.geometry=[](double &w,double &h){w=200;h=300;return true;};
        callbacks.now=[&]{return clock;};callbacks.waitUntil=[&](uint64_t ns){clock=ns;return Code::OK;};
        callbacks.emit=[&](Phase phase,unsigned finger,const TLinkJSSDK::Touch::Point &p,bool){
            const TLinkTouchPoint point{phase==Phase::Down?1:phase==Phase::Move?2:0,int(finger),int(p.x),int(p.y)};
            InputBroker::Frame input(broker,&point,1);if(!input)return Delivery::Rejected;
            input.dispatching();auto parent=retireDispatch([&]{++retired;});
            if(phase==Phase::Down){++downs;@throw [NSException exceptionWithName:@"Fixture" reason:@"native dispatch" userInfo:nil];}
            if(phase==Phase::Up)++ups;
            input.commit();return Delivery::Accepted;
        };
        auto driver=std::make_shared<BrokerDriver>(broker,owner,callbacks);
        NSDictionary *result=invoke(Operation::TouchTap,tap(),driver);
        assert([result[@"code"] isEqual:@"outcome_uncertain"]&&[result[@"progress"][@"cleanupComplete"] boolValue]);
        assert(downs==1&&ups==1&&retired==2&&inputClaim().broker==nullptr&&activeInputFrame()==nullptr);
        uint64_t lease=0;assert(broker.acquire(Owner{4,5,6},1,lease)==Code::OK&&broker.release(Owner{4,5,6},lease));}
    NSString *root=[NSTemporaryDirectory() stringByAppendingPathComponent:NSUUID.UUID.UUIDString];
    @try{
        [[NSFileManager defaultManager] createDirectoryAtPath:root withIntermediateDirectories:YES attributes:nil error:nil];
        NSDictionary *manifest=@{@"name":@"Typed touch fixture",@"runtime":@"javascriptcore",@"apiVersion":@2,@"entry":@"main.js",
            @"coordinateSpace":@"native-pixels",@"execution":@"auto",@"profile":@"core",@"requiredCapabilities":@[@"touch.tap",@"touch.batch"],@"optionalCapabilities":@[]};
        [[NSJSONSerialization dataWithJSONObject:manifest options:0 error:nil] writeToFile:[root stringByAppendingPathComponent:@"manifest.json"] atomically:YES];
        [@"this.first=device.touch.tap({x:10,y:20,space:'touch-pixels',durationMs:20}); this.batch=device.touch.batch([{type:'tap',x:5,y:6,space:'touch-pixels',durationMs:1},{type:'swipe',from:{x:1,y:2,space:'touch-pixels'},to:{x:20,y:30,space:'touch-pixels'},durationMs:21}]);" writeToFile:[root stringByAppendingPathComponent:@"main.js"] atomically:YES encoding:NSUTF8StringEncoding error:nil];
        NSError *error=nil;TLinkJSManifest *bundle=[TLinkJSManifest openBundle:root error:&error];assert(bundle);
        for(NSArray *identity in @[@[@"rootfull",@"native"],@[@"rootfull",@"helper"],@[@"trollstore",@"native"]]){
            auto driver=std::make_shared<FakeDriver>();JSContext *context=[[JSContext alloc] init];
            BOOL success=TLinkJSSDKRunWithTouch(context,bundle,identity[0],identity[1],@"fixture",^NSString *{return nil;},
                ^(NSString *level,NSString *message){(void)level;(void)message;},^BOOL{return YES;},driver);
            assert(success&&!context.exception&&[context[@"first"][@"ok"] toBool]&&[context[@"batch"][@"ok"] toBool]);
            assert(driver->downs==3&&driver->acquireCalls==2&&driver->releases==2);
            size_t before=driver->downs;
            JSValue *late=[context[@"device"][@"touch"] invokeMethod:@"tap" withArguments:@[@{@"x":@10,@"y":@20,@"space":@"touch-pixels"}]];
            assert([[late[@"code"] toString] isEqual:@"cancelled"]&&driver->downs==before);
            assert([[context[@"device"][@"runtime"] invokeMethod:@"shouldStop" withArguments:@[]] toBool]);
            JSContext *closed=[[JSContext alloc] init];
            assert(!TLinkJSSDKRun(closed,bundle,identity[0],identity[1],@"no-broker",^NSString *{return nil;},
                ^(NSString *level,NSString *message){(void)level;(void)message;},^BOOL{return YES;}));
            assert(closed.exception&&[closed[@"first"] isUndefined]);
            NSDictionary *features=TLinkJSSDKCapabilities(identity[0],identity[1])[@"features"];
            assert([features[@"touch.tap"][@"apiAvailable"] boolValue]&&![features[@"touch.tap"][@"backendAvailable"] boolValue]);
            assert([features[@"touch.tap"][@"qualification"] isEqual:@"not_run"]);
        }
        NativeEndpoint original=nativeEndpointSnapshot();
        @try{
            for(NSString *platform in @[@"rootfull",@"trollstore"]){
                nativeAuthorization=Code::OK;nativeNoClient=false;nativeRevokeAfterDown=false;nativeDowns=0;nativeUps=0;
                installNativeEndpoint(numericEndpoint([platform isEqual:@"rootfull"]?NativePlatform::Rootfull:NativePlatform::TrollStore,
                    []{return nativeAuthorization;},[](double &w,double &h){w=200;h=300;return true;},fixtureNumericFrame));
                JSContext *context=[[JSContext alloc] init];
                assert(TLinkJSSDKRun(context,bundle,platform,@"native",@"registered-provider",^NSString *{return nil;},
                    ^(NSString *level,NSString *message){(void)level;(void)message;},^BOOL{return YES;}));
                assert([context[@"first"][@"ok"] toBool]&&[context[@"batch"][@"ok"] toBool]&&nativeDowns==3&&nativeUps==3);
                JSValue *lateNative=[context[@"device"][@"touch"] invokeMethod:@"tap" withArguments:@[@{@"x":@1,@"y":@2,@"space":@"touch-pixels"}]];
                assert([[lateNative[@"code"] toString] isEqual:@"cancelled"]);
                assert(nativeDowns==3);
                NSDictionary *feature=TLinkJSSDKCapabilities(platform,@"native")[@"features"][@"touch.tap"];
                assert([feature[@"backendAvailable"] boolValue]&&[feature[@"authorized"] boolValue]&&[feature[@"qualification"] isEqual:@"not_run"]);
                assert([feature[@"coordinateContract"] isEqual:@"explicit_touch_coordinates_v2"]&&[feature[@"explicitCoordinateSpaceRequired"] boolValue]);
                assert(([feature[@"supportedCoordinateSpaces"] isEqual:@[@"touch-pixels",@"normalized"]]&&![feature[@"crossSpaceMappingVerified"] boolValue]));
                JSContext *helper=[[JSContext alloc] init];
                assert(!TLinkJSSDKRun(helper,bundle,@"rootfull",@"helper",@"no-rpc-provider",^NSString *{return nil;},
                    ^(NSString *level,NSString *message){(void)level;(void)message;},^BOOL{return YES;}));
                assert(helper.exception&&nativeDowns==3);
                nativeNoClient=true;nativeDowns=0;nativeUps=0;JSContext *missing=[[JSContext alloc] init];
                assert(TLinkJSSDKRun(missing,bundle,platform,@"native",@"no-client",^NSString *{return nil;},
                    ^(NSString *level,NSString *message){(void)level;(void)message;},^BOOL{return YES;}));
                assert([[missing[@"first"][@"code"] toString] isEqual:@"backend_unavailable"]&&nativeDowns==0&&nativeUps==0);
                nativeNoClient=false;nativeRevokeAfterDown=true;JSContext *revoked=[[JSContext alloc] init];
                assert(TLinkJSSDKRun(revoked,bundle,platform,@"native",@"revoke",^NSString *{return nil;},
                    ^(NSString *level,NSString *message){(void)level;(void)message;},^BOOL{return YES;}));
                assert([[revoked[@"first"][@"code"] toString] isEqual:@"license_required"]&&nativeDowns==1&&nativeUps==1);
                assert([revoked[@"first"][@"progress"][@"cleanupComplete"] toBool]);
                JSContext *denied=[[JSContext alloc] init];
                assert(!TLinkJSSDKRun(denied,bundle,platform,@"native",@"preflight-denied",^NSString *{return nil;},
                    ^(NSString *level,NSString *message){(void)level;(void)message;},^BOOL{return YES;}));
                assert(denied.exception&&[denied[@"first"] isUndefined]&&nativeDowns==1);
            }
        }@finally{installNativeEndpoint(original);}
    }@finally{[[NSFileManager defaultManager] removeItemAtPath:root error:nil];}
    puts("SDK v2 touch Foundation/JSC decoder/broker/native registration fixtures PASS; physical iOS dispatch not qualified.");
}return 0;}
