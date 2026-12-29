#import <Foundation/Foundation.h>
#import <JavaScriptCore/JavaScriptCore.h>
#include "../shared/jsruntime/TLinkJSSDKBootstrap.h"
#include "../shared/jsruntime/TLinkJSAppOpenBindings.h"
#include <atomic>
#include <cassert>
#include <cstdio>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <stdexcept>
namespace O=TLinkJSSDK::AppOpen;
static std::atomic<unsigned> calls{0},launchCalls{0};
static std::atomic<O::Code> authorization{O::Code::OK},supported{O::Code::OK},caller{O::Code::OK};
enum class Mode {Normal,Busy,StopBefore,StopAfter,RevokeAfter,SupportLostAfter,Throw,Malformed,Uncertain,BlockedAfter};
static std::atomic<Mode> mode{Mode::Normal};
static std::mutex observationMutex,gateMutex;
static std::condition_variable gateChanged;
static bool gateEntered=false,gateRelease=false;
static O::Owner lastOwner;
static O::Plan lastPlan;
static O::Endpoint endpoint(){
    O::Endpoint value;value.platform=O::Platform::Rootfull;
    value.support=[] {return supported.load();};
    value.authorize=[] {return authorization.load();};
    value.launch=[](const O::Owner &owner,const O::Plan &plan,const O::Stop &check,const O::Stop &commit)->O::Result{
        @autoreleasepool{
            assert(![NSThread isMainThread]&&owner.valid()&&check()==O::Code::OK);
            assert(TLinkCurrentNativeBudget()&&TLinkCurrentNativeBudget()->deadline());
            ++launchCalls;{
                std::lock_guard<std::mutex> lock(observationMutex);lastOwner=owner;lastPlan=plan;
            }
            const Mode current=mode.load();
            if(current==Mode::Busy)return {O::Code::Busy,false};
            if(current==Mode::StopBefore){
                caller.store(O::Code::Cancelled);assert(check()==O::Code::Cancelled);
                const auto refused=commit();assert(refused==O::Code::Cancelled);return {refused,false};
            }
            const auto admitted=commit();if(admitted!=O::Code::OK)return {admitted,false};
            ++calls;
            switch(current){
                case Mode::StopAfter:caller.store(O::Code::Cancelled);return {O::Code::Cancelled,true};
                case Mode::RevokeAfter:authorization.store(O::Code::LicenseRequired);return {O::Code::OK,true};
                case Mode::SupportLostAfter:supported.store(O::Code::Unsupported);return {O::Code::OK,true};
                case Mode::Throw:throw std::runtime_error("fixture launch uncertain");
                case Mode::Malformed:return {O::Code::OK,false};
                case Mode::Uncertain:return {O::Code::OutcomeUncertain,true};
                case Mode::Normal:return {O::Code::OK,true};
                case Mode::BlockedAfter:{
                    std::unique_lock<std::mutex> lock(gateMutex);gateEntered=true;gateChanged.notify_all();
                    gateChanged.wait(lock,[]{return gateRelease;});return {O::Code::OK,true};
                }
                case Mode::Busy:case Mode::StopBefore:assert(false);break;
            }
            return {O::Code::BackendUnavailable,false};
        }
    };
    return value;
}
static NSDictionary *options(){return @{@"bundleId":@"com.apple.calculator"};}
static O::Stop stop(){return []{return caller.load();};}
static void reset(){caller.store(O::Code::OK);authorization.store(O::Code::OK);supported.store(O::Code::OK);mode.store(Mode::Normal);}
static void failure(NSDictionary *reply,NSString *code,NSString *effect=@"none"){
    assert(![reply[@"ok"] boolValue]&&[reply[@"code"] isEqual:code]&&
        [reply[@"retryable"] isEqual:@NO]&&[reply[@"effect"] isEqual:effect]&&!reply[@"value"]);
}
static void accepted(NSDictionary *reply){
    NSDictionary *value=reply[@"value"];
    assert([reply[@"ok"] boolValue]&&[reply[@"code"] isEqual:@"ok"]&&
        [value[@"schema"] isEqual:@"app_open_v2"]&&[value[@"effect"] isEqual:@"accepted"]&&
        [value[@"foregroundVerified"] isEqual:@NO]&&[value[@"deviceQualified"] isEqual:@NO]&&value.count==4);
    assert(!value[@"bundleId"]&&!value[@"foreground"]&&!value[@"raw"]);
}
static void requireOwner(const char *run,uint32_t sequence){
    std::lock_guard<std::mutex> lock(observationMutex);
    assert(lastOwner.runId==run&&lastOwner.sequence==sequence&&lastPlan.bundleId=="com.apple.calculator");
}
static void waitRetired(){
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
    while(O::workerBusy().load()&&std::chrono::steady_clock::now()<deadline)
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    assert(!O::workerBusy().load());
}
static void nativeCases(){
    reset();auto p=O::nativeProvider("rootfull","native","native-app-open-fixture");
    assert(p&&O::availability(p)==O::Code::OK&&calls.load()==0);
    NSString *max=[@"" stringByPaddingToLength:255 withString:@"a" startingAtIndex:0];
    NSString *over=[max stringByAppendingString:@"a"];
    O::Plan parsed;
    assert(O::readPlan(@{@"bundleId":max},parsed)&&parsed.bundleId.size()==255);
    for(id bad in @[@[],NSNull.null,@{},@"com.apple.calculator",@{@"bundleId":@YES},@{@"bundleId":NSNull.null},
        @{@"bundleId":@""},@{@"bundleId":@".bad"},@{@"bundleId":@"bad."},@{@"bundleId":@"bad..id"},
        @{@"bundleId":@"a\nb"},@{@"bundleId":@"a\n"},@{@"bundleId":@"a\r"},@{@"bundleId":@"x\u2028"},
        @{@"bundleId":@"x\u2029"},@{@"bundleId":@"\u00e9"},@{@"bundleId":@"x y"},@{@"bundleId":@"a/b"},
        @{@"bundleId":@"x:y"},@{@"bundleId":over},@{@"bundleId":@"com.apple.calculator",@"timeoutMs":@1000}])
        failure(O::invoke(bad,p,stop()),@"invalid_argument");
    unichar units[]{'x',0,'y'};NSString *withNUL=[NSString stringWithCharacters:units length:3];
    failure(O::invoke(@{@"bundleId":withNUL},p,stop()),@"invalid_argument");
    assert(calls.load()==0);
    caller.store(O::Code::Cancelled);failure(O::invoke(options(),p,stop()),@"cancelled");reset();
    authorization.store(O::Code::LicenseRequired);failure(O::invoke(options(),p,stop()),@"license_required");reset();
    supported.store(O::Code::Unsupported);failure(O::invoke(options(),p,stop()),@"unsupported");reset();
    {
        auto parent=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(1),32);
        TLinkNativeBudgetScope scope(parent);
        failure(O::invoke(options(),p,stop()),@"output_limit");assert(TLinkCurrentNativeBudget()==parent);
    }
    {
        auto parent=std::make_shared<TLinkNativeBudget>(nullptr,1,32768);
        TLinkNativeBudgetScope scope(parent);
        failure(O::invoke(options(),p,stop()),@"timeout");assert(TLinkCurrentNativeBudget()==parent);
    }
    assert(calls.load()==0);
    // A worker-level support/license refusal may consume a quota sequence
    // without reaching launch. Use a fresh exact run for sequence assertions.
    waitRetired();p=O::nativeProvider("rootfull","native","native-app-open-sequence");
    accepted(O::invoke(options(),p,stop()));assert(calls.load()==1);requireOwner("native-app-open-sequence",1);
    // An explicit subsequent request is permitted; the previous success is
    // not a verified foreground state and no implicit replay is performed.
    accepted(O::invoke(options(),p,stop()));assert(calls.load()==2);requireOwner("native-app-open-sequence",2);
    auto bounded=O::nativeProvider("rootfull","native","native-app-open-boundary");
    for(const auto fault:{Mode::Busy,Mode::StopBefore,Mode::StopAfter,Mode::RevokeAfter,
        Mode::SupportLostAfter,Mode::Throw,Mode::Malformed,Mode::Uncertain}){
        reset();mode.store(fault);
        const unsigned prior=calls.load(),launched=launchCalls.load();
        auto fixture=O::nativeProvider("rootfull","native","native-app-open-failure");
        NSDictionary *reply=O::invoke(options(),fixture,stop());
        waitRetired();
        if(fault==Mode::Busy)failure(reply,@"busy");
        else if(fault==Mode::StopBefore)failure(reply,@"cancelled");
        else failure(reply,@"outcome_uncertain",@"maybe_launched");
        const unsigned attempts=fault==Mode::Busy||fault==Mode::StopBefore?0u:1u;
        assert(calls.load()==prior+attempts&&launchCalls.load()==launched+1&&!TLinkCurrentNativeBudget());
        requireOwner("native-app-open-failure",1);
    }
    reset();mode.store(Mode::BlockedAfter);
    {
        std::lock_guard<std::mutex> lock(gateMutex);gateEntered=false;gateRelease=false;
    }
    const unsigned beforeBlocked=calls.load();
    auto blocked=O::nativeProvider("rootfull","native","native-app-open-blocked");
    NSDictionary *blockedReply=nil;
    std::thread requester([&]{@autoreleasepool{blockedReply=O::invoke(options(),blocked,stop());}});
    {
        std::unique_lock<std::mutex> lock(gateMutex);
        assert(gateChanged.wait_for(lock,std::chrono::seconds(5),[]{return gateEntered;}));
    }
    caller.store(O::Code::Cancelled);requester.join();
    failure(blockedReply,@"outcome_uncertain",@"maybe_launched");
    assert(O::workerBusy().load()&&calls.load()==beforeBlocked+1);
    auto duplicate=O::nativeProvider("rootfull","native","native-app-open-concurrent");
    failure(O::invoke(options(),duplicate,[]{return O::Code::OK;}),@"busy");
    assert(calls.load()==beforeBlocked+1);
    {
        std::lock_guard<std::mutex> lock(gateMutex);gateRelease=true;
    }
    gateChanged.notify_all();waitRetired();
    reset();unsigned prior=calls.load();
    O::installEndpoint(endpoint()); // The pinned provider must not migrate to a replacement endpoint.
    failure(O::invoke(options(),bounded,stop()),@"context_changed");assert(calls.load()==prior);
    const auto unsupported=O::nativeProvider("rootfull","helper","native-app-open-helper");
    failure(O::invoke(options(),unsupported,stop()),@"unsupported");
    failure(O::invoke(options(),O::nativeProvider("trollstore","native","native-app-open-troll"),stop()),@"unsupported");
    assert(calls.load()==prior);
}
static NSString *child(NSString *root,NSString *name){return [root stringByAppendingPathComponent:name];}
static TLinkJSManifest *project(NSString *root,NSString *execution,NSArray *required,NSArray *optional,NSString *source){
    NSString *path=child(root,[NSUUID.UUID.UUIDString stringByAppendingString:@".tl"]);
    assert([[NSFileManager defaultManager] createDirectoryAtPath:path withIntermediateDirectories:NO attributes:nil error:nullptr]);
    NSDictionary *manifest=@{@"name":@"App open fixture",@"runtime":@"javascriptcore",@"apiVersion":@2,
        @"entry":@"main.js",@"coordinateSpace":@"native-pixels",@"execution":execution,@"profile":@"rich",
        @"requiredCapabilities":required,@"optionalCapabilities":optional};
    NSData *encoded=[NSJSONSerialization dataWithJSONObject:manifest options:0 error:nullptr];assert(encoded);
    assert([encoded writeToFile:child(path,@"manifest.json") atomically:YES]);
    assert([[source dataUsingEncoding:NSUTF8StringEncoding] writeToFile:child(path,@"main.js") atomically:YES]);
    TLinkJSManifest *admitted=[TLinkJSManifest openBundle:path underRoot:root error:nullptr];assert(admitted);return admitted;
}
static BOOL run(JSContext *context,TLinkJSManifest *bundle,NSString *platform,NSString *execution,NSString *runID){
    return TLinkJSSDKRun(context,bundle,platform,execution,runID,^NSString *{return nil;},
        ^(NSString *level,NSString *message){(void)level;(void)message;},^BOOL{return YES;});
}
int main(){@autoreleasepool{
    O::installEndpoint(endpoint());nativeCases();reset();O::installEndpoint(endpoint());
    NSString *root=child(NSTemporaryDirectory(),[NSString stringWithFormat:@"ptios-app-open-%@",NSUUID.UUID.UUIDString]);
    NSFileManager *fm=[NSFileManager defaultManager];
    assert([fm createDirectoryAtPath:root withIntermediateDirectories:NO attributes:nil error:nullptr]);
    root=[root stringByResolvingSymlinksInPath];
    @try{
        NSDictionary *feature=TLinkJSSDKCapabilities(@"rootfull",@"native")[@"features"][@"app.open"];
        assert([feature[@"apiAvailable"] boolValue]&&[feature[@"backendAvailable"] boolValue]&&[feature[@"authorized"] boolValue]&&
            [feature[@"qualification"] isEqual:@"not_run"]);
        NSString *script=@"this.openType=typeof device.app.open;this.result=device.app.open({bundleId:'com.apple.calculator'});"
            @"this.invalid=device.app.open({bundleId:'com.apple.calculator',url:'https://example.invalid'});"
            @"this.noOther=typeof device.openApp==='undefined'&&typeof device.app.launch==='undefined';";
        NSArray *required=@[@"runtime.info",@"app.open"];
        TLinkJSManifest *bundle=project(root,@"native",required,@[],script);
        unsigned prior=calls.load();NSError *error=nil;
        assert(TLinkJSSDKPreflight(bundle.manifest,@"rootfull",@"native",&error)&&!error&&calls.load()==prior);
        JSContext *context=[JSContext new];
        assert(run(context,bundle,@"rootfull",@"native",@"sdk-app-open-actual")&&!context.exception);
        assert([[context[@"openType"] toString] isEqual:@"function"]&&[context[@"noOther"] toBool]);
        accepted([context[@"result"] toDictionary]);failure([context[@"invalid"] toDictionary],@"invalid_argument");
        assert(calls.load()==prior+1);requireOwner("sdk-app-open-actual",1);
        JSValue *late=[context[@"device"][@"app"] invokeMethod:@"open" withArguments:@[options()]];
        failure([late toDictionary],@"cancelled");assert(calls.load()==prior+1);
        TLinkJSManifest *optional=project(root,@"native",@[@"runtime.info"],@[@"app.open"],script);
        JSContext *permitted=[JSContext new];
        assert(run(permitted,optional,@"rootfull",@"native",@"sdk-app-open-optional")&&!permitted.exception);
        accepted([permitted[@"result"] toDictionary]);assert(calls.load()==prior+2);requireOwner("sdk-app-open-optional",1);
        TLinkJSManifest *undeclared=project(root,@"native",@[@"runtime.info"],@[],script);
        JSContext *denied=[JSContext new];assert(run(denied,undeclared,@"rootfull",@"native",@"sdk-app-open-denied")&&!denied.exception);
        failure([denied[@"result"] toDictionary],@"permission_denied");assert(calls.load()==prior+2);
        authorization.store(O::Code::LicenseRequired);error=nil;
        assert(!TLinkJSSDKPreflight(bundle.manifest,@"rootfull",@"native",&error)&&
            [error.userInfo[@"code"] isEqual:@"license_required"]&&calls.load()==prior+2);
        JSContext *licenseDenied=[JSContext new];
        assert(run(licenseDenied,optional,@"rootfull",@"native",@"sdk-app-open-license-denied")&&!licenseDenied.exception);
        failure([licenseDenied[@"result"] toDictionary],@"license_required");assert(calls.load()==prior+2);reset();
        for(NSArray *identity in @[@[@"rootfull",@"helper"],@[@"trollstore",@"native"]]){
            NSString *platform=identity[0],*execution=identity[1];
            NSDictionary *f=TLinkJSSDKCapabilities(platform,execution)[@"features"][@"app.open"];
            assert([f[@"apiAvailable"] boolValue]&&![f[@"backendAvailable"] boolValue]&&![f[@"authorized"] boolValue]);
            TLinkJSManifest *blocked=project(root,execution,@[@"runtime.info"],@[@"app.open"],script);
            JSContext *unavailable=[JSContext new];
            assert(run(unavailable,blocked,platform,execution,@"sdk-app-open-unavailable")&&!unavailable.exception);
            assert([[unavailable[@"openType"] toString] isEqual:@"function"]);
            failure([unavailable[@"result"] toDictionary],@"unsupported");assert(calls.load()==prior+2);
            TLinkJSManifest *must=project(root,execution,required,@[],script);error=nil;
            assert(!TLinkJSSDKPreflight(must.manifest,platform,execution,&error)&&
                [error.userInfo[@"code"] isEqual:@"unsupported"]&&calls.load()==prior+2);
        }
        JSContext *badOwner=[JSContext new];assert(!run(badOwner,bundle,@"rootfull",@"native",@"")&&badOwner.exception&&calls.load()==prior+2);
        reset();mode.store(Mode::Uncertain);
        JSContext *uncertain=[JSContext new];
        assert(run(uncertain,bundle,@"rootfull",@"native",@"sdk-app-open-uncertain")&&!uncertain.exception);
        failure([uncertain[@"result"] toDictionary],@"outcome_uncertain",@"maybe_launched");
        assert(calls.load()==prior+3);
    }@finally{[fm removeItemAtPath:root error:nullptr];}
    puts("SDK v2 Apple Foundation/JSCore app.open component: strict binding/manifest, Root owner, unsupported platforms, exact accepted/uncertain response and no replay; device unqualified.");
}return 0;}
