#import <Foundation/Foundation.h>
#import <JavaScriptCore/JavaScriptCore.h>
#include "../shared/jsruntime/TLinkJSAppBindings.h"
#include "../shared/jsruntime/TLinkJSSDKBootstrap.h"
#include <cassert>
namespace A=TLinkJSSDK::App;
static TLinkJSManifest *project(NSString *root,NSString *source,NSArray *required,NSArray *optional=@[]){
    NSString *path=[root stringByAppendingPathComponent:NSUUID.UUID.UUIDString];
    assert([[NSFileManager defaultManager] createDirectoryAtPath:path withIntermediateDirectories:YES attributes:nil error:nil]);
    NSDictionary *manifest=@{@"name":@"Wait foreground fixture",@"runtime":@"javascriptcore",@"apiVersion":@2,@"entry":@"main.js",
        @"coordinateSpace":@"native-pixels",@"execution":@"auto",@"profile":@"core",@"requiredCapabilities":required,@"optionalCapabilities":optional};
    assert([[NSJSONSerialization dataWithJSONObject:manifest options:0 error:nil] writeToFile:[path stringByAppendingPathComponent:@"manifest.json"] atomically:YES]);
    assert([source writeToFile:[path stringByAppendingPathComponent:@"main.js"] atomically:YES encoding:NSUTF8StringEncoding error:nil]);
    TLinkJSManifest *bundle=[TLinkJSManifest openBundle:path error:nil];assert(bundle);return bundle;
}
static BOOL execute(JSContext *ctx,TLinkJSManifest *bundle,NSString *platform,NSString *execution=@"native",bool *cancelled=nullptr){
    return TLinkJSSDKRun(ctx,bundle,platform,execution,@"wait-foreground-fixture",^NSString *{return cancelled&&*cancelled?@"cancelled":nil;},
        ^(NSString *level,NSString *message){(void)level;(void)message;},^BOOL{return YES;});
}
static void summary(JSValue *reply,BOOL matched,bool allowZeroAttempts=false){
    assert([reply[@"ok"] toBool]==matched&&[[reply[@"code"] toString] isEqual:(matched?@"ok":@"timeout")]);
    JSValue *value=reply[@"value"];
    assert([[value[@"schema"] toString] isEqual:@"wait_v2"]&&[[value[@"kind"] toString] isEqual:@"app"]&&[value[@"matched"] toBool]==matched&&
        [value[@"attempts"] toInt32]>=(allowZeroAttempts?0:1)&&[value[@"elapsedMs"] toDouble]>=0);
    for(NSString *key in @[@"bundleId",@"target",@"state",@"source",@"mode",@"raw",@"pid",@"path",@"foreground"])
        assert([value[key] isUndefined]);
}
int main(){@autoreleasepool{
    NSString *root=[NSTemporaryDirectory() stringByAppendingPathComponent:NSUUID.UUID.UUIDString];
    assert([[NSFileManager defaultManager] createDirectoryAtPath:root withIntermediateDirectories:YES attributes:nil error:nil]);
    unsigned foregroundReads=0,runningReads=0,phase=0,mode=0;
    bool stateSupported=false,stateObserved=true,cancelled=false;
    A::Code gate=A::Code::OK;
    bool nestedProbe=false;
    @try{
        for(NSString *platform in @[@"rootfull",@"trollstore"]){
            const bool rootfull=[platform isEqual:@"rootfull"];
            const auto providerSource=rootfull?A::FrontmostSource::RootSpringBoard:A::FrontmostSource::TrollSBSCopy;
            A::Endpoint endpoint;endpoint.platform=rootfull?A::Platform::Rootfull:A::Platform::TrollStore;
            endpoint.authorizeFrontmost=[&]{return gate;};endpoint.frontmostSupport=[] {return A::Code::OK;};
            endpoint.authorizeState=[&]{return gate;};endpoint.support=[&](TLinkJSSDK::Operation op){
                return op==TLinkJSSDK::Operation::AppState&&stateSupported?A::Code::OK:A::Code::Unsupported;
            };
            endpoint.state=[&](const std::string &id,A::State &out,const std::function<bool()> &stop){
                assert(id=="com.apple.Preferences"&&TLinkCurrentNativeBudget()&&!stop());++runningReads;
                out.bundleId=id;out.runningObserved=stateObserved;out.pid=stateObserved?123:0;return A::Code::OK;
            };
            endpoint.frontmost=[&,providerSource](A::FrontmostSample &out,const std::function<bool()> &stop){
                assert(TLinkCurrentNativeBudget()&&!stop());++foregroundReads;++phase;out={};out.source=providerSource;
                const uint64_t deadline=TLinkCurrentNativeBudget()->deadline();assert(deadline&&deadline<=TLinkNativeDeadline(0.5));
                if(nestedProbe)assert(deadline<=TLinkNativeDeadline(0.1));
                if(mode==1)return A::Code::OK; // completed, unobserved
                if(mode==4){(void)TLinkNativeWaitNs(100000000);return stop()?A::Code::Cancelled:A::Code::BackendUnavailable;}
                if(mode==5){cancelled=true;return A::Code::OK;}
                if(mode==6){gate=A::Code::LicenseRequired;return A::Code::OK;}
                out.observed=true;out.bundleId=mode==2|| (mode==3&&phase==2)?"com.apple.Other":"com.apple.Preferences";
                return A::Code::OK;
            };
            A::installEndpoint(std::move(endpoint));mode=0;stateSupported=false;gate=A::Code::OK;
            const unsigned before=foregroundReads,beforeRunning=runningReads;
            NSArray *required=@[@"wait.app",@"app.frontmost"];
            NSString *body=@"this.executed=true;this.reply=device.wait.app('com.apple.Preferences',{state:'foreground',timeoutMs:0});"
                @"this.invalid=device.wait.app('com.apple.Preferences',{state:'stopped'});";
            TLinkJSManifest *bundle=project(root,body,required);
            JSContext *hit=[JSContext new];assert(execute(hit,bundle,platform)&&!hit.exception);summary(hit[@"reply"],YES);
            assert([hit[@"reply"][@"value"][@"attempts"] toInt32]==1&&[[hit[@"invalid"][@"code"] toString] isEqual:@"invalid_argument"]);
            assert(foregroundReads==before+2&&runningReads==beforeRunning);
            JSValue *late=[hit[@"device"][@"wait"] invokeMethod:@"app" withArguments:@[@"com.apple.Preferences",@{@"state":@"foreground",@"timeoutMs":@0}]];
            assert([[late[@"code"] toString] isEqual:@"cancelled"]&&foregroundReads==before+2);
            for(unsigned missing:{1u,2u}){
                mode=missing;phase=0;JSContext *miss=[JSContext new];assert(execute(miss,bundle,platform)&&!miss.exception);
                summary(miss[@"reply"],NO);assert(phase==2&&runningReads==beforeRunning);
            }
            mode=3;phase=0;JSContext *changed=[JSContext new];assert(execute(changed,bundle,platform)&&!changed.exception);
            assert([[changed[@"reply"][@"code"] toString] isEqual:@"context_changed"]&&[changed[@"reply"][@"value"] isUndefined]&&phase==2);
            mode=0;phase=0;NSString *nestedBody=@"this.reply=device.wait.until(function(){return device.wait.app('com.apple.Preferences',{state:'foreground',timeoutMs:0}).ok;},{timeoutMs:100});";
            nestedProbe=true;JSContext *nested=[JSContext new];
            assert(execute(nested,project(root,nestedBody,@[@"wait.until",@"wait.app",@"app.frontmost"]),platform)&&!nested.exception);
            nestedProbe=false;assert([nested[@"reply"][@"ok"] toBool]&&phase==2);
            // The native child timeout reaches the actual JS wait deadline and
            // is normalized to the same wait_v2 timeout summary, not retried.
            mode=4;phase=0;NSString *timed=@"this.reply=device.wait.app('com.apple.Preferences',{state:'foreground',timeoutMs:25,intervalMs:1});";
            JSContext *timeout=[JSContext new];assert(execute(timeout,project(root,timed,required),platform)&&!timeout.exception);
            summary(timeout[@"reply"],NO,true);assert(phase<=1);
            mode=5;phase=0;cancelled=false;JSContext *stopped=[JSContext new];
            (void)execute(stopped,bundle,platform,@"native",&cancelled);
            assert(cancelled&&phase==1&&[[stopped[@"reply"][@"code"] toString] isEqual:@"cancelled"]);cancelled=false;
            mode=6;phase=0;JSContext *revoked=[JSContext new];assert(execute(revoked,bundle,platform)&&!revoked.exception);
            assert([[revoked[@"reply"][@"code"] toString] isEqual:@"license_required"]&&phase==1);gate=A::Code::OK;
            mode=0;const unsigned noQuery=foregroundReads;stateSupported=true;
            JSContext *noWait=[JSContext new];assert(execute(noWait,project(root,body,@[@"app.frontmost"]),platform)&&!noWait.exception);
            assert([[noWait[@"reply"][@"code"] toString] isEqual:@"permission_denied"]&&foregroundReads==noQuery);
            JSContext *noForeground=[JSContext new];assert(execute(noForeground,project(root,body,@[@"wait.app"]),platform)&&!noForeground.exception);
            assert([[noForeground[@"reply"][@"code"] toString] isEqual:@"permission_denied"]&&foregroundReads==noQuery);
            const unsigned beforeRunningWait=runningReads;
            NSString *runningBody=@"this.reply=device.wait.app('com.apple.Preferences',{timeoutMs:0});"
                @"this.explicit=device.wait.app('com.apple.Preferences',{state:'running',timeoutMs:0});";
            JSContext *running=[JSContext new];assert(execute(running,project(root,runningBody,@[@"wait.app"]),platform)&&!running.exception);
            summary(running[@"reply"],YES);summary(running[@"explicit"],YES);assert(runningReads==beforeRunningWait+2&&foregroundReads==noQuery);
            stateObserved=false;JSContext *unobserved=[JSContext new];assert(execute(unobserved,project(root,runningBody,@[@"wait.app"]),platform)&&!unobserved.exception);
            summary(unobserved[@"reply"],NO);summary(unobserved[@"explicit"],NO);stateObserved=true;
            assert(runningReads==beforeRunningWait+4&&foregroundReads==noQuery);
            stateSupported=false;JSContext *runningUnavailable=[JSContext new];
            assert(!execute(runningUnavailable,project(root,body,@[@"wait.app"]),platform)&&runningUnavailable.exception&&[runningUnavailable[@"executed"] isUndefined]);
            gate=A::Code::LicenseRequired;JSContext *denied=[JSContext new];assert(!execute(denied,bundle,platform)&&denied.exception&&[denied[@"executed"] isUndefined]);
            gate=A::Code::OK;assert(foregroundReads==noQuery);
            if(rootfull){JSContext *helper=[JSContext new];assert(!execute(helper,bundle,platform,@"helper")&&helper.exception&&[helper[@"executed"] isUndefined]);}
            assert(foregroundReads==noQuery);
        }
    }@finally{
        A::installEndpoint(A::Endpoint{});
        [[NSFileManager defaultManager] removeItemAtPath:root error:nil];
    }
    return 0;
}}
