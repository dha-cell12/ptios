#import <Foundation/Foundation.h>
#import <JavaScriptCore/JavaScriptCore.h>
#import "../shared/jsruntime/TLinkJSSDKBootstrap.h"
#include "../shared/jsruntime/TLinkJSAppURLBindings.h"
#include "../shared/jsruntime/TLinkJSAppURLDarwin.h"
#include "../shared/TLinkRootfullLicensePolicy.h"
#import "../shared/TLinkLicenseVerifier.h"
#include "apple-fixture-main-run-loop.h"
#include <atomic>
#include <cassert>
#include <cstdio>
#include <sys/stat.h>

namespace U=TLinkJSSDK::AppURL;
using U::Code;
static std::atomic<bool> scriptAllowed{true},automationAllowed{true};
static std::atomic<unsigned> scriptChecks{0},automationChecks{0};
static NSDictionary *cachedStatus;
BOOL TLinkRootfullLicenseTaskAllowed(NSInteger task,NSString **error){
    (void)error;
    if(task==19){++scriptChecks;return scriptAllowed.load();}
    assert(task==25);++automationChecks;return automationAllowed.load();
}
BOOL TLinkRootfullLicenseTaskIsExempt(NSInteger task){assert(task==19||task==25);return NO;}
NSString *TLinkRootfullLicenseFeatureForTask(NSInteger task){assert(task==19||task==25);return task==19?@"script":@"automation";}
NSDictionary *TLinkLicenseCachedStatusDictionary(void){
    assert([NSThread isMainThread]);return cachedStatus;
}
#include "../pccontrol/jsruntime/TLinkSDKAppURLRoot.inc"

static unsigned sharedCalls=0,queries=0;
static bool positive=true,failQuery=false,revokeQuery=false;
static NSString *lastReference;
@interface TLinkAppURLFixtureApplication:NSObject
+(id)sharedApplication;
-(BOOL)canOpenURL:(NSURL *)url;
@end
@implementation TLinkAppURLFixtureApplication
+(id)sharedApplication{
    assert([NSThread isMainThread]);++sharedCalls;
    static TLinkAppURLFixtureApplication *application;
    if(!application)application=[self new];
    return application;
}
-(BOOL)canOpenURL:(NSURL *)url{
    assert([NSThread isMainThread]&&TLinkCurrentNativeBudget());
    assert(([[NSSet setWithArray:@[@"http:",@"https:",@"mailto:",@"tel:",@"sms:"]] containsObject:url.absoluteString]));
    ++queries;lastReference=url.absoluteString;
    if(failQuery)@throw [NSException exceptionWithName:@"fixture_observation" reason:nil userInfo:nil];
    if(revokeQuery){
        automationAllowed.store(false);
        cachedStatus=@{@"enforcement_enabled":@YES,@"licensed":@NO,@"features":@[]};
    }
    return positive;
}
@end

static void restore(){
    assert([NSThread isMainThread]);
    scriptAllowed.store(true);automationAllowed.store(true);
    cachedStatus=@{@"enforcement_enabled":@YES,@"licensed":@YES,@"features":@[@"script",@"automation"]};
    positive=true;failQuery=false;revokeQuery=false;
}
static U::Endpoint fixtureEndpoint(){
    U::Endpoint endpoint;endpoint.platform=U::Platform::Rootfull;
    endpoint.support=[]{return U::Darwin::rootSupportForClass(@"com.apple.springboard",TLinkAppURLFixtureApplication.class);};
    endpoint.authorize=TLinkSDKRootAppURL::authority;
    endpoint.observe=[](const U::Owner &owner,const U::Plan &plan,const U::Stop &current){
        return U::Darwin::readRootWithClass(@"com.apple.springboard",TLinkAppURLFixtureApplication.class,owner,plan,current,
            TLinkSDKRootAppURL::cachedMainAuthority);
    };
    return endpoint;
}
static NSString *child(NSString *p,NSString *n){return [p stringByAppendingPathComponent:n];}
static void directory(NSString *path){
    assert([[NSFileManager defaultManager] createDirectoryAtPath:path withIntermediateDirectories:YES attributes:nil error:nil]);
    assert(chmod(path.fileSystemRepresentation,0700)==0);
}
static TLinkJSManifest *project(NSString *root,NSArray *required,NSArray *optional,NSString *source){
    NSString *path=child(root,[NSUUID.UUID.UUIDString stringByAppendingString:@".tl"]);directory(path);
    NSDictionary *manifest=@{@"name":@"Scheme fixture",@"runtime":@"javascriptcore",@"apiVersion":@2,
        @"entry":@"main.js",@"coordinateSpace":@"native-pixels",@"execution":@"native",@"profile":@"rich",
        @"requiredCapabilities":required,@"optionalCapabilities":optional};
    assert([[NSJSONSerialization dataWithJSONObject:manifest options:0 error:nil] writeToFile:child(path,@"manifest.json") atomically:YES]);
    assert([source writeToFile:child(path,@"main.js") atomically:YES encoding:NSUTF8StringEncoding error:nil]);
    TLinkJSManifest *value=[TLinkJSManifest openBundle:path underRoot:root error:nil];assert(value);return value;
}
static BOOL execute(JSContext *context,TLinkJSManifest *bundle,NSString *platform){
    return TLinkJSSDKRun(context,bundle,platform,@"native",NSUUID.UUID.UUIDString,^NSString *{return nil;},
        ^(NSString *level,NSString *message){(void)level;(void)message;},^BOOL{return YES;});
}
static void requireFailure(NSDictionary *reply,NSString *code){
    assert(![reply[@"ok"] boolValue]&&[reply[@"code"] isEqual:code]&&reply[@"value"]==nil);
    assert([reply[@"effect"] isEqual:@"none"]&&![reply[@"retryable"] boolValue]);
}
static void requireObservation(NSDictionary *reply,bool expected){
    assert([reply[@"ok"] boolValue]&&[reply[@"code"] isEqual:@"ok"]);
    NSDictionary *value=reply[@"value"];
    assert(value.count==7&&[value[@"schema"] isEqual:@"app_url_support_v2"]&&
        [value[@"source"] isEqual:@"uiapplication_can_open_url"]&&
        [value[@"status"] isEqual:(expected?@"observed":@"unknown")]);
    assert(expected?[value[@"canHandle"] isEqual:@YES]:value[@"canHandle"]==NSNull.null);
    assert([value[@"launchability"] isEqual:@"unknown"]&&[value[@"effect"] isEqual:@"none"]&&![value[@"deviceQualified"] boolValue]);
    assert(!value[@"reference"]&&!value[@"url"]&&!value[@"handler"]);
}
int main(){@autoreleasepool{
    restore();const U::Stop allowed=[] {return Code::OK;};
    assert(TLinkSDKRootAppURL::authority()==Code::OK&&scriptChecks.load()==1&&automationChecks.load()==1);
    scriptAllowed.store(false);assert(TLinkSDKRootAppURL::authority()==Code::LicenseRequired);restore();
    automationAllowed.store(false);assert(TLinkSDKRootAppURL::authority()==Code::LicenseRequired);restore();
    cachedStatus=nil;assert(TLinkSDKRootAppURL::cachedMainAuthority()==Code::LicenseRequired);
    cachedStatus=@{};assert(TLinkSDKRootAppURL::cachedMainAuthority()==Code::LicenseRequired);
    cachedStatus=@{@"enforcement_enabled":@YES,@"licensed":@YES,@"features":@[@"automation"]};
    assert(TLinkSDKRootAppURL::cachedMainAuthority()==Code::LicenseRequired);
    cachedStatus=@{@"enforcement_enabled":@YES,@"licensed":@YES,@"features":@[@"script"]};
    assert(TLinkSDKRootAppURL::cachedMainAuthority()==Code::LicenseRequired);
    cachedStatus=@{@"enforcement_enabled":@NO};assert(TLinkSDKRootAppURL::cachedMainAuthority()==Code::OK);restore();
    assert(U::Darwin::rootSupportForClass(@"other.bundle",TLinkAppURLFixtureApplication.class)==Code::Unsupported);
    assert(U::Darwin::rootSupportForClass(@"com.apple.springboard",NSObject.class)==Code::Unsupported);
    assert(U::Darwin::rootSupportForClass(@"com.apple.springboard",TLinkAppURLFixtureApplication.class)==Code::OK);
    assert(!sharedCalls&&!queries);
    U::installEndpoint(fixtureEndpoint());
    auto provider=U::nativeProvider("rootfull","native","controlled");assert(provider&&U::availability(provider)==Code::OK);
    assert(!U::nativeProvider("trollstore","native","controlled")&&!U::nativeProvider("rootfull","helper","controlled"));
    requireFailure(U::invoke(@{@"reference":@"https://example.test"},provider,allowed),@"invalid_argument");
    requireFailure(U::invoke(@{@"reference":@"HTTP:"},provider,allowed),@"unsupported");
    requireFailure(U::invoke(@{@"reference":@"https:",@"extra":@1},provider,allowed),@"invalid_argument");
    requireFailure(U::invoke(@{@"reference":@"https:"},provider,[]{return Code::Cancelled;}),@"cancelled");
    assert(!sharedCalls&&!queries);
    {
        NSDictionary *reply=nil;
        TLinkAppleFixtureMainLoop::runWorker([&]{reply=U::invoke(@{@"reference":@"https:"},provider,allowed);});
        requireObservation(reply,true);assert(queries==1&&sharedCalls==1&&[lastReference isEqual:@"https:"]);
    }
    positive=false;requireObservation(U::invoke(@{@"reference":@"mailto:"},provider,allowed),false);
    assert(queries==2&&sharedCalls==2&&[lastReference isEqual:@"mailto:"]);
    failQuery=true;requireFailure(U::invoke(@{@"reference":@"tel:"},provider,allowed),@"backend_unavailable");restore();
    revokeQuery=true;requireFailure(U::invoke(@{@"reference":@"sms:"},provider,allowed),@"license_required");restore();
    const unsigned before=queries;
    cachedStatus=@{@"enforcement_enabled":@YES,@"licensed":@NO,@"features":@[]};
    requireFailure(U::invoke(@{@"reference":@"https:"},provider,allowed),@"license_required");
    assert(queries==before);restore();
    provider->close();requireFailure(U::invoke(@{@"reference":@"https:"},provider,allowed),@"cancelled");
    // Deliberately hold the real main queue while an off-main caller abandons.
    // The old slot stays busy and the subsequent queued callback must not query.
    std::atomic<Code> caller{Code::OK};U::Result result;
    const U::Owner owner{"controlled"};
    const U::Plan plan{"https:"};
    std::thread worker([&]{@autoreleasepool{
        auto budget=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(2),512);
        TLinkNativeBudgetScope scope(budget);
        result=U::Darwin::readRootWithClass(@"com.apple.springboard",TLinkAppURLFixtureApplication.class,owner,plan,
            [&]{return caller.load();},TLinkSDKRootAppURL::cachedMainAuthority);
    }});
    const auto wait=std::chrono::steady_clock::now()+std::chrono::seconds(3);
    while(!U::Darwin::dispatchPending().load()&&std::chrono::steady_clock::now()<wait)
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    assert(U::Darwin::dispatchPending().load());caller.store(Code::Cancelled);worker.join();
    assert(result.code==Code::Cancelled&&!result.observedPositive&&U::Darwin::dispatchPending().load());
    result=U::Darwin::readRootWithClass(@"com.apple.springboard",TLinkAppURLFixtureApplication.class,owner,plan,allowed,
        TLinkSDKRootAppURL::cachedMainAuthority);
    assert(result.code==Code::Busy&&!result.observedPositive&&queries==before);
    TLinkAppleFixtureMainLoop::runWorker([&]{
        const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(2);
        while(U::Darwin::dispatchPending().load()&&std::chrono::steady_clock::now()<end)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        assert(!U::Darwin::dispatchPending().load());
    });
    assert(queries==before);

    // Actual shared JavaScriptCore entry, not a rewritten JS facade.
    NSString *root=child(NSTemporaryDirectory(),NSUUID.UUID.UUIDString);directory(root);
    @try{
        NSString *source=@"this.good=device.app.canHandleURL('https:');this.custom=device.app.canHandleURL('foo:');"
            @"this.full=device.app.canHandleURL('https://example.test');this.bad=device.app.canHandleURL({reference:'https:'});";
        JSContext *ctx=[JSContext new];
        assert(execute(ctx,project(root,@[@"runtime.info",@"app.canHandleURL"],@[],source),@"rootfull")&&!ctx.exception);
        requireObservation([ctx[@"good"] toDictionary],true);
        assert([[ctx[@"custom"][@"code"] toString] isEqual:@"unsupported"]&&[[ctx[@"full"][@"code"] toString] isEqual:@"invalid_argument"]&&
            [[ctx[@"bad"][@"code"] toString] isEqual:@"invalid_argument"]&&queries==before+1);
        positive=false;
        JSContext *unknown=[JSContext new];
        assert(execute(unknown,project(root,@[@"runtime.info",@"app.canHandleURL"],@[],source),@"rootfull")&&!unknown.exception);
        requireObservation([unknown[@"good"] toDictionary],false);assert(queries==before+2);
        JSContext *undeclared=[JSContext new];
        assert(execute(undeclared,project(root,@[@"runtime.info"],@[],source),@"rootfull")&&!undeclared.exception);
        assert([[undeclared[@"good"][@"code"] toString] isEqual:@"permission_denied"]&&queries==before+2);
        JSContext *unsupported=[JSContext new];
        assert(execute(unsupported,project(root,@[@"runtime.info"],@[@"app.canHandleURL"],source),@"trollstore")&&!unsupported.exception);
        assert([[unsupported[@"good"][@"code"] toString] isEqual:@"unsupported"]&&queries==before+2);
    }@finally{assert([[NSFileManager defaultManager] removeItemAtPath:root error:nil]);}
    puts("SDK v2 AppURL Apple fixture PASS: real Root registration policy, controlled public main-thread selector, typed positive/null, denied owner/manifest/peer, abandoned queue and actual JSC.");
}}
