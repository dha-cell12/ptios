#import <Foundation/Foundation.h>
#import <JavaScriptCore/JavaScriptCore.h>
#include "../shared/jsruntime/TLinkJSZoomBindings.h"
#include "../shared/jsruntime/TLinkJSTouchNative.h"
#include "../shared/jsruntime/TLinkJSSDKBootstrap.h"
#include "../shared/TLinkNativeBudget.h"
#include "js-sdk-v2-touch-driver.h"
#include <array>
#include <cassert>
#include <cstdio>
#include <vector>

namespace Z=TLinkJSSDK::Zoom;
namespace T=TLinkJSSDK::Touch;
using TLinkJSTouchTest::FakeDriver;

static NSDictionary *point(NSNumber *x,NSNumber *y,NSString *space=@"touch-pixels"){
    return @{@"x":x,@"y":y,@"space":space};
}
static NSDictionary *pixel(){
    return @{@"from":@[point(@50,@150),point(@150,@150)],@"to":@[point(@25,@150),point(@175,@150)],@"durationMs":@400};
}
static NSDictionary *normalized(){
    return @{@"from":@[point(@0.25,@0.5,@"normalized"),point(@0.75,@0.5,@"normalized")],
        @"to":@[point(@0.125,@0.5,@"normalized"),point(@0.875,@0.5,@"normalized")],@"durationMs":@400};
}
static void accepted(NSDictionary *result,NSUInteger frames){
    NSDictionary *value=result[@"value"];
    assert([result[@"ok"] isEqual:@YES]&&[result[@"code"] isEqual:@"ok"]&&value.count==5&&
        [value[@"completedCommands"] isEqual:@1]&&[value[@"injectedFrames"] unsignedIntegerValue]==frames&&
        [value[@"effect"] isEqual:@"injected"]&&[value[@"cleanupComplete"] isEqual:@YES]&&
        [value[@"physicalCompletionVerified"] isEqual:@NO]);
}
static void failure(NSDictionary *result,NSString *code){
    assert([result[@"ok"] isEqual:@NO]&&[result[@"code"] isEqual:code]&&[result[@"retryable"] isEqual:@NO]&&!result[@"value"]);
}
static void noProgress(NSDictionary *result,NSString *code){
    failure(result,code);NSDictionary *progress=result[@"progress"];
    assert([progress[@"completedCommands"] isEqual:@0]&&[progress[@"injectedFrames"] isEqual:@0]&&
        [progress[@"effect"] isEqual:@"none"]&&[progress[@"cleanupComplete"] isEqual:@YES]&&
        [progress[@"physicalCompletionVerified"] isEqual:@NO]);
}

struct PairDriver:FakeDriver {
    struct Event {T::Phase phase;T::Pair points;bool cleanup;};
    std::vector<Event> pairs;
    unsigned singles=0;bool pairSupport=true,remote=false,uncertainDown=false,uncertainUp=false;
    uint64_t generation=7;
    bool atomicPairs()override{return pairSupport;}
    bool remoteOperations()override{return remote;}
    uint64_t geometryGeneration()override{return generation;}
    T::Delivery emit(const T::Owner &,uint64_t,T::Phase,unsigned,const T::Point &,bool)override{
        ++singles;return T::Delivery::Rejected; // No sequential fallback.
    }
    T::Delivery emitPair(const T::Owner &owner,uint64_t lease,T::Phase phase,const T::Pair &pair,bool cleanup)override{
        assert(T::same(owner,current)&&held&&lease==token&&reserved==3u);
        assert(pair[0].space==TLinkJSSDK::Coordinate::Space::TouchPixels&&pair[1].space==pair[0].space);
        assert(cleanup==(phase==T::Phase::Up));pairs.push_back({phase,pair,cleanup});
        if(phase==T::Phase::Down){assert(!down);down=true;if(uncertainDown)return T::Delivery::Uncertain;}
        else if(phase==T::Phase::Move){assert(down);}
        else{assert(down);down=false;if(uncertainUp)return T::Delivery::Uncertain;}
        return T::Delivery::Accepted;
    }
};
static void assertPixelPairs(const PairDriver &driver){
    assert(driver.pairs.size()==27&&driver.singles==0&&driver.releases==1&&driver.acquireCalls==1&&!driver.down&&!driver.held);
    for(size_t i=0;i<driver.pairs.size();++i){
        const auto &event=driver.pairs[i];const auto &a=event.points[0],&b=event.points[1];
        assert(event.phase==(i==0?T::Phase::Down:i==26?T::Phase::Up:T::Phase::Move));
        assert(event.cleanup==(i==26)&&a.y==150&&b.y==150&&a.x+b.x==200&&a.x<b.x);
        const double first=50-double(i<26?i:25);
        assert(a.x==first&&b.x==200-first);
    }
}
static void localCases(){
    for(NSDictionary *options in @[pixel(),normalized()]){
        auto driver=std::make_shared<PairDriver>();accepted(Z::invoke(options,driver),27);
        assertPixelPairs(*driver);assert(driver->deadlines.size()==25&&driver->deadlines.back()==100000+400000000);
    }
    for(id options in @[@{},@[],@{@"from":pixel()[@"from"],@"to":pixel()[@"to"]},
        @{@"from":pixel()[@"from"],@"to":pixel()[@"to"],@"durationMs":@49},
        @{@"from":pixel()[@"from"],@"to":pixel()[@"to"],@"durationMs":@5001},
        @{@"from":pixel()[@"from"],@"to":pixel()[@"to"],@"durationMs":@YES},
        @{@"from":pixel()[@"from"],@"to":pixel()[@"to"],@"durationMs":[NSDecimalNumber decimalNumberWithString:@"400.000000000000000001"]},
        @{@"from":pixel()[@"from"],@"to":@[point(@25,@150),point(@176,@150)],@"durationMs":@400},
        @{@"from":pixel()[@"from"],@"to":@[point(@100,@150),point(@100,@150)],@"durationMs":@400},
        @{@"from":pixel()[@"from"],@"to":@[point(@175,@150),point(@25,@150)],@"durationMs":@400},
        @{@"from":pixel()[@"from"],@"to":@[point(@50,@150),point(@150,@150)],@"durationMs":@400},
        @{@"from":pixel()[@"from"],@"to":@[point(@0.125,@0.5,@"normalized"),point(@0.875,@0.5,@"normalized")],@"durationMs":@400}]){
        auto driver=std::make_shared<PairDriver>();noProgress(Z::invoke(options,driver),@"invalid_argument");
        assert(driver->acquireCalls==0&&driver->pairs.empty()&&driver->singles==0);
    }
    {
        auto driver=std::make_shared<PairDriver>();driver->pairSupport=false;
        noProgress(Z::invoke(pixel(),driver),@"unsupported");assert(driver->acquireCalls==0&&driver->singles==0);
        driver->pairSupport=true;driver->remote=true;
        noProgress(Z::invoke(pixel(),driver),@"unsupported");assert(driver->acquireCalls==0&&driver->singles==0);
        driver->remote=false;driver->generation=0;
        noProgress(Z::invoke(pixel(),driver),@"backend_unavailable");assert(driver->acquireCalls==0&&driver->singles==0);
    }
    {
        auto driver=std::make_shared<PairDriver>();driver->waitCode=T::Code::LicenseRequired;
        NSDictionary *revoked=Z::invoke(pixel(),driver);failure(revoked,@"license_required");
        assert([revoked[@"progress"][@"completedCommands"] isEqual:@0]&&[revoked[@"progress"][@"cleanupComplete"] isEqual:@YES]&&
            [revoked[@"progress"][@"effect"] isEqual:@"partial_or_uncertain"]&&driver->pairs.size()==2&&
            driver->pairs.front().phase==T::Phase::Down&&driver->pairs.back().phase==T::Phase::Up&&!driver->held&&driver->singles==0);
    }
    for(bool unknownUp:{false,true}){
        auto driver=std::make_shared<PairDriver>();driver->uncertainDown=true;driver->uncertainUp=unknownUp;
        NSDictionary *uncertain=Z::invoke(pixel(),driver);failure(uncertain,@"outcome_uncertain");
        assert([uncertain[@"progress"][@"completedCommands"] isEqual:@0]&&
            [uncertain[@"progress"][@"cleanupComplete"] isEqual:@(!unknownUp)]&&
            [uncertain[@"progress"][@"physicalCompletionVerified"] isEqual:@NO]&&driver->pairs.size()==2&&
            driver->pairs.front().phase==T::Phase::Down&&driver->pairs.back().phase==T::Phase::Up&&driver->singles==0);
    }
}

// Actual numeric endpoint adapter and process InputBroker, with a controlled
// in-memory injector instead of a physical HID client. Every callback must
// receive one and only one two-contact parent frame.
static std::vector<std::array<TLinkTouchPoint,2>> nativePairs;
static unsigned nativeSingles=0;
static T::Code nativeAuthority=T::Code::OK;
static bool revokeAfterDown=false;
static bool fixtureNumericPair(const TLinkTouchPoint *points,int count){
    if(count!=2){++nativeSingles;T::recordDispatch(T::Delivery::Rejected);return false;}
    assert(points&&points[0].index==0&&points[1].index==1&&points[0].type==points[1].type);
    T::InputBroker::Frame input(T::processInputBroker(),points,count);if(!input)return false;
    if(!T::permitDispatch()){T::recordDispatch(T::Delivery::Rejected);return false;}
    input.dispatching();nativePairs.push_back(std::array<TLinkTouchPoint,2>{{points[0],points[1]}});
    if(revokeAfterDown&&points[0].type==1)nativeAuthority=T::Code::LicenseRequired;
    T::recordDispatch(T::Delivery::Accepted);input.commit();return true;
}
static void install(T::NativePlatform platform,bool pairs=true){
    auto endpoint=T::numericEndpoint(platform,[]{return nativeAuthority;},
        [](double &w,double &h){w=200;h=300;return true;},fixtureNumericPair);
    if(!pairs)endpoint.emitPair={};
    T::installNativeEndpoint(std::move(endpoint));
}
static void checkNativeFrames(){
    assert(nativePairs.size()==54&&nativeSingles==0);
    for(size_t gesture=0;gesture<2;++gesture){
        for(size_t i=0;i<27;++i){
            const auto &pair=nativePairs[gesture*27+i];
            const int first=50-int(i<26?i:25),phase=i==0?1:i==26?0:2;
            assert(pair[0].type==phase&&pair[1].type==phase&&pair[0].index==0&&pair[1].index==1&&
                pair[0].x==first&&pair[1].x==200-first&&pair[0].y==150&&pair[1].y==150);
        }
    }
    assert(T::inputClaim().broker==nullptr&&T::activeInputFrame()==nullptr);
}
static NSString *child(NSString *root,NSString *name){return [root stringByAppendingPathComponent:name];}
static TLinkJSManifest *project(NSString *root,NSString *execution,NSArray *required,NSArray *optional,NSString *source){
    NSString *path=child(root,[NSUUID.UUID.UUIDString stringByAppendingString:@".tl"]);
    assert([[NSFileManager defaultManager] createDirectoryAtPath:path withIntermediateDirectories:NO attributes:nil error:nullptr]);
    NSDictionary *manifest=@{@"name":@"Zoom fixture",@"runtime":@"javascriptcore",@"apiVersion":@2,
        @"entry":@"main.js",@"coordinateSpace":@"native-pixels",@"execution":execution,@"profile":@"rich",
        @"requiredCapabilities":required,@"optionalCapabilities":optional};
    NSData *encoded=[NSJSONSerialization dataWithJSONObject:manifest options:0 error:nullptr];assert(encoded);
    assert([encoded writeToFile:child(path,@"manifest.json") atomically:YES]);
    assert([[source dataUsingEncoding:NSUTF8StringEncoding] writeToFile:child(path,@"main.js") atomically:YES]);
    TLinkJSManifest *bundle=[TLinkJSManifest openBundle:path underRoot:root error:nullptr];assert(bundle);return bundle;
}
static BOOL run(JSContext *context,TLinkJSManifest *bundle,NSString *platform,NSString *execution,NSString *runID){
    return TLinkJSSDKRun(context,bundle,platform,execution,runID,^NSString *{return nil;},
        ^(NSString *level,NSString *message){(void)level;(void)message;},^BOOL{return YES;});
}
static void jscCases(NSString *root){
    const auto original=T::nativeEndpointSnapshot();
    @try{
        NSString *one=@"this.plan={from:[{x:50,y:150,space:'touch-pixels'},{x:150,y:150,space:'touch-pixels'}],"
            @"to:[{x:25,y:150,space:'touch-pixels'},{x:175,y:150,space:'touch-pixels'}],durationMs:400};"
            @"this.zoomType=typeof device.touch.zoom;this.first=device.touch.zoom(plan);";
        NSString *both=[one stringByAppendingString:@"this.second=device.touch.zoom({"
            @"from:[{x:.25,y:.5,space:'normalized'},{x:.75,y:.5,space:'normalized'}],"
            @"to:[{x:.125,y:.5,space:'normalized'},{x:.875,y:.5,space:'normalized'}],durationMs:400});"
            @"var bad=JSON.parse(JSON.stringify(plan));bad.to[1].x=176;this.drift=device.touch.zoom(bad);"
            @"bad=JSON.parse(JSON.stringify(plan));bad.to[0].x=100;bad.to[1].x=100;this.collision=device.touch.zoom(bad);"
            @"bad=JSON.parse(JSON.stringify(plan));bad.to[0].space='normalized';this.mixed=device.touch.zoom(bad);"];
        NSArray *required=@[@"runtime.info",@"touch.zoom"];
        TLinkJSManifest *bundle=project(root,@"native",required,@[],both);
        TLinkJSManifest *optional=project(root,@"native",@[@"runtime.info"],@[@"touch.zoom"],one);
        TLinkJSManifest *undeclared=project(root,@"native",@[@"runtime.info"],@[],one);
        for(NSString *platform in @[@"rootfull",@"trollstore"]){
            const auto nativePlatform=[platform isEqual:@"rootfull"]?T::NativePlatform::Rootfull:T::NativePlatform::TrollStore;
            nativePairs.clear();nativeSingles=0;nativeAuthority=T::Code::OK;revokeAfterDown=false;
            install(nativePlatform);
            NSError *error=nil;assert(TLinkJSSDKPreflight(bundle.manifest,platform,@"native",&error)&&!error&&nativePairs.empty());
            NSDictionary *cap=TLinkJSSDKCapabilities(platform,@"native")[@"features"][@"touch.zoom"];
            assert([cap[@"apiAvailable"] boolValue]&&[cap[@"backendAvailable"] boolValue]&&[cap[@"authorized"] boolValue]&&
                [cap[@"qualification"] isEqual:@"not_run"]&&[cap[@"physicalCompletionVerified"] isEqual:@NO]);
            JSContext *context=[JSContext new];assert(run(context,bundle,platform,@"native",@"zoom-paired")&&!context.exception);
            assert([[context[@"zoomType"] toString] isEqual:@"function"]);
            accepted([context[@"first"] toDictionary],27);accepted([context[@"second"] toDictionary],27);
            noProgress([context[@"drift"] toDictionary],@"invalid_argument");
            noProgress([context[@"collision"] toDictionary],@"invalid_argument");
            failure([context[@"mixed"] toDictionary],@"invalid_argument");checkNativeFrames();
            JSValue *late=[context[@"device"][@"touch"] invokeMethod:@"zoom" withArguments:@[pixel()]];
            failure([late toDictionary],@"cancelled");checkNativeFrames();
            nativePairs.clear();
            // The JS capability check succeeds at the first armed poll. At
            // the second (native Zoom host) poll, cancel only the parent
            // budget, not the caller stop code; no pair may be dispatched.
            {
                NSString *source=[@"console.log('arm zoom budget stop');" stringByAppendingString:one];
                TLinkJSManifest *stoppedBundle=project(root,@"native",required,@[],source);
                auto cancellation=std::make_shared<TLinkNativeCancellation>();
                auto parent=std::make_shared<TLinkNativeBudget>(cancellation,TLinkNativeDeadline(30),1024*1024);
                TLinkNativeBudgetScope scope(parent);
                __block BOOL armed=NO;__block unsigned polls=0;
                JSContext *stopped=[JSContext new];
                const BOOL ran=TLinkJSSDKRun(stopped,stoppedBundle,platform,@"native",@"zoom-budget-stop",^NSString *{
                    if(armed&&++polls==2)cancellation->cancel();
                    return nil;
                },^(NSString *level,NSString *message){(void)level;(void)message;armed=YES;},^BOOL{return YES;});
                assert(!ran&&!stopped.exception&&armed&&polls>=2&&cancellation->cancelled());
                noProgress([stopped[@"first"] toDictionary],@"cancelled");
                assert(nativePairs.empty()&&nativeSingles==0);
            }
            JSContext *denied=[JSContext new];assert(run(denied,undeclared,platform,@"native",@"zoom-undeclared")&&!denied.exception);
            failure([denied[@"first"] toDictionary],@"permission_denied");assert(nativePairs.empty()&&nativeSingles==0);
            revokeAfterDown=true;JSContext *revoked=[JSContext new];
            assert(run(revoked,optional,platform,@"native",@"zoom-revoked")&&!revoked.exception);
            NSDictionary *denial=[revoked[@"first"] toDictionary];failure(denial,@"license_required");
            assert([denial[@"progress"][@"completedCommands"] isEqual:@0]&&[denial[@"progress"][@"cleanupComplete"] isEqual:@YES]);
            assert(nativePairs.size()==2&&nativePairs[0][0].type==1&&nativePairs[1][0].type==0&&nativeSingles==0);
            revokeAfterDown=false;nativeAuthority=T::Code::OK;nativePairs.clear();
            install(nativePlatform,false);error=nil;
            assert(!TLinkJSSDKPreflight(bundle.manifest,platform,@"native",&error)&&[error.userInfo[@"code"] isEqual:@"unsupported"]);
            JSContext *noPair=[JSContext new];assert(run(noPair,optional,platform,@"native",@"zoom-pairless")&&!noPair.exception);
            failure([noPair[@"first"] toDictionary],@"unsupported");assert(nativePairs.empty()&&nativeSingles==0);
        }
        install(T::NativePlatform::Rootfull);nativeAuthority=T::Code::OK;nativePairs.clear();
        TLinkJSManifest *helperRequired=project(root,@"helper",required,@[],one);
        TLinkJSManifest *helperOptional=project(root,@"helper",@[@"runtime.info"],@[@"touch.zoom"],one);
        NSError *error=nil;
        assert(!TLinkJSSDKPreflight(helperRequired.manifest,@"rootfull",@"helper",&error)&&[error.userInfo[@"code"] isEqual:@"unsupported"]);
        JSContext *helper=[JSContext new];assert(run(helper,helperOptional,@"rootfull",@"helper",@"zoom-helper")&&!helper.exception);
        assert([[helper[@"zoomType"] toString] isEqual:@"function"]);
        failure([helper[@"first"] toDictionary],@"unsupported");assert(nativePairs.empty()&&nativeSingles==0);
        assert(T::inputClaim().broker==nullptr&&T::activeInputFrame()==nullptr);
    }@finally{T::installNativeEndpoint(original);}
}
int main(){@autoreleasepool{
    localCases();
    NSString *root=child(NSTemporaryDirectory(),[NSString stringWithFormat:@"ptios-zoom-%@",NSUUID.UUID.UUIDString]);
    NSFileManager *fm=[NSFileManager defaultManager];
    assert([fm createDirectoryAtPath:root withIntermediateDirectories:NO attributes:nil error:nullptr]);
    root=[root stringByResolvingSymlinksInPath];
    @try{jscCases(root);}@finally{[fm removeItemAtPath:root error:nullptr];}
    puts("SDK v2 Apple Foundation/JavaScriptCore zoom: exact atomic Root/Troll pair frames, homogeneous geometry, cleanup/revocation and no sequential/helper fallback; device unqualified.");
}return 0;}
