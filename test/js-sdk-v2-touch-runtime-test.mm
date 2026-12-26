#import <Foundation/Foundation.h>
#import <JavaScriptCore/JavaScriptCore.h>
#include "../shared/jsruntime/TLinkJSTouchBindings.h"
#include "../shared/jsruntime/TLinkJSTouchBrokerDriver.h"
#import "../shared/jsruntime/TLinkJSSDKBootstrap.h"
#include "js-sdk-v2-touch-driver.h"
#include <cassert>
#include <cstdio>
using namespace TLinkJSSDK;
using namespace TLinkJSSDK::Touch;
using TLinkJSTouchTest::FakeDriver;
static NSDictionary *tap(){return @{@"type":@"tap",@"x":@10,@"y":@20,@"space":@"native-pixels",@"durationMs":@20};}
struct ThrowingDriver : FakeDriver {
    Delivery emit(const Owner &o,uint64_t lease,Phase phase,unsigned finger,const TLinkJSSDK::Touch::Point &p,bool cleanup)override{
        if(phase==Phase::Down){down=true;++downs;@throw [NSException exceptionWithName:@"Fixture" reason:@"partial native DOWN" userInfo:nil];}
        return FakeDriver::emit(o,lease,phase,finger,p,cleanup);
    }
};
int main(){@autoreleasepool{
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
        NSDictionary *gesture=@{@"type":@"gesture",@"points":@[@{@"x":@1,@"y":@2},@{@"x":@10,@"y":@20},@{@"x":@30,@"y":@40}],@"durationMs":@21,@"finger":@3};
        assert([invoke(Operation::TouchGesture,gesture,driver)[@"ok"] boolValue]);
        assert(driver->downs==2&&driver->reserved==8&&!driver->down&&!driver->held);}
    {auto driver=std::make_shared<FakeDriver>();NSMutableDictionary *bad=[tap() mutableCopy];bad[@"task"]=@62;
        assert([invoke(Operation::TouchBatch,@[tap(),bad],driver)[@"code"] isEqual:@"invalid_argument"]&&driver->downs==0);
        assert([invoke(Operation(62),tap(),driver)[@"code"] isEqual:@"invalid_argument"]);
        bad=[tap() mutableCopy];bad[@"x"]=@10.5;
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
        [@"this.first=device.touch.tap({x:10,y:20,durationMs:20}); this.batch=device.touch.batch([{type:'tap',x:5,y:6,durationMs:1},{type:'swipe',from:{x:1,y:2},to:{x:20,y:30},durationMs:21}]);" writeToFile:[root stringByAppendingPathComponent:@"main.js"] atomically:YES encoding:NSUTF8StringEncoding error:nil];
        NSError *error=nil;TLinkJSManifest *bundle=[TLinkJSManifest openBundle:root error:&error];assert(bundle);
        for(NSArray *identity in @[@[@"rootfull",@"native"],@[@"rootfull",@"helper"],@[@"trollstore",@"native"]]){
            auto driver=std::make_shared<FakeDriver>();JSContext *context=[[JSContext alloc] init];
            BOOL success=TLinkJSSDKRunWithTouch(context,bundle,identity[0],identity[1],@"fixture",^NSString *{return nil;},
                ^(NSString *level,NSString *message){(void)level;(void)message;},^BOOL{return YES;},driver);
            assert(success&&!context.exception&&[context[@"first"][@"ok"] toBool]&&[context[@"batch"][@"ok"] toBool]);
            assert(driver->downs==3&&driver->acquireCalls==2&&driver->releases==2);
            size_t before=driver->downs;
            JSValue *late=[context[@"device"][@"touch"] invokeMethod:@"tap" withArguments:@[@{@"x":@10,@"y":@20}]];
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
    }@finally{[[NSFileManager defaultManager] removeItemAtPath:root error:nil];}
    puts("SDK v2 touch Foundation/JSC decoder/broker fixtures PASS; production touch remains gated.");
}return 0;}
