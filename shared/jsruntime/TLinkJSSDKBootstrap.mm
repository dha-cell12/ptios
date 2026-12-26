#import "TLinkJSSDKBootstrap.h"
#import "TLinkJSSources.h"
#include "TLinkJSContract.h"
#import "../TLinkJSConsolePrelude.h"
#include <chrono>
#include <cmath>
#include <algorithm>

static BOOL SDKReject(NSError **error, NSString *code, NSString *message) {
    if(error)*error=[NSError errorWithDomain:@"com.tlinkauto.js-sdk-v2" code:2
        userInfo:@{NSLocalizedDescriptionKey:message,@"code":code}];
    return NO;
}
BOOL TLinkJSSDKRequested(NSDictionary *manifest){
    id version=manifest[@"apiVersion"];
    return (version && ![version isEqual:@1]) || manifest[@"profile"] ||
        manifest[@"requiredCapabilities"] || manifest[@"optionalCapabilities"];
}
NSDictionary *TLinkJSSDKCapabilities(NSString *platform, NSString *execution) {
    NSSet *supported=[NSSet setWithArray:@[@"runtime.info",@"runtime.capabilities",@"runtime.require",@"runtime.shouldStop",@"sleep",@"module.require"]];
    NSMutableDictionary *features=[NSMutableDictionary dictionary];
    size_t count=0;const auto contracts=TLinkJSSDK::Contracts(count);
    for(size_t i=0;i<count;++i){
        NSString *name=[NSString stringWithUTF8String:contracts[i].capability];
        BOOL available=[supported containsObject:name];
        features[name]=@{@"apiAvailable":@(available),@"backendAvailable":@(available),@"authorized":@(available),
            @"qualification":@"not_run",@"reason":available?@"shared_runtime_component":@"provider_not_migrated"};
    }
    features[@"module.require"]=@{@"apiAvailable":@YES,@"backendAvailable":@YES,@"authorized":@YES,
        @"qualification":@"not_run",@"reason":@"descriptor_bundle_loader"};
    features[@"runtime.stop.hard"]=@{@"apiAvailable":@NO,@"backendAvailable":@NO,@"authorized":@NO,
        @"qualification":@"not_run",@"reason":@"actual_runner_watchdog_not_qualified"};
    return @{@"contractVersion":@2,@"runtime":platform,@"execution":execution,@"features":[features copy]};
}
BOOL TLinkJSSDKPreflight(NSDictionary *manifest,NSString *platform,NSString *execution,NSError **error){
    if(!TLinkJSValidateManifestV2(manifest,error))return NO;
    NSString *requested=manifest[@"execution"];
    if((![requested isEqual:@"auto"] && ![requested isEqual:execution]) ||
        ([platform isEqual:@"trollstore"] && [requested isEqual:@"helper"]))
        return SDKReject(error,@"unsupported",@"Requested execution is unavailable in this runner");
    NSDictionary *features=TLinkJSSDKCapabilities(platform,execution)[@"features"];
    for(NSString *name in manifest[@"requiredCapabilities"]){
        NSDictionary *feature=features[name];
        if(![feature[@"apiAvailable"] boolValue] || ![feature[@"backendAvailable"] boolValue])
            return SDKReject(error,@"unsupported",[NSString stringWithFormat:@"Required capability unavailable: %@",name]);
        if(![feature[@"authorized"] boolValue])return SDKReject(error,@"permission_denied",@"Required capability is not authorized");
    }
    return YES;
}
BOOL TLinkJSSDKMatchesEntry(TLinkJSManifest *bundle,NSString *scriptPath,NSDictionary *manifest,NSError **error){
    if(!bundle)return SDKReject(error,@"context_changed",@"Bundle admission is missing");
    NSString *expected=[bundle.bundlePath stringByAppendingPathComponent:bundle.manifest[@"entry"]];
    if(![bundle.manifest isEqual:manifest] || ![expected isEqual:scriptPath])
        return SDKReject(error,@"context_changed",@"Bundle manifest or entry disagrees with admission");
    return YES;
}
TLinkJSManifest *TLinkJSSDKAdmitBundle(NSString *bundlePath,NSString *scriptPath,NSDictionary *manifest,
    NSString *platform,NSString *execution,NSError **error){
    NSString *root=@"/var/mobile/Library/TLinkauto/scripts";
    NSArray *roots=[platform isEqual:@"rootfull"]?@[@"/var/mobile/Library/TLinkauto/scripts",
        @"/private/var/mobile/Library/TLinkauto/scripts",@"/rootfs/var/mobile/Library/TLinkauto/scripts",
        @"/rootfs/private/var/mobile/Library/TLinkauto/scripts"]:
        @[@"/var/mobile/Library/TLinkauto/scripts",@"/private/var/mobile/Library/TLinkauto/scripts"];
    for(NSString *candidate in roots)if([bundlePath hasPrefix:[candidate stringByAppendingString:@"/"]]){root=candidate;break;}
    TLinkJSManifest *bundle=[TLinkJSManifest openBundle:bundlePath underRoot:root error:error];
    if(!bundle || !TLinkJSSDKMatchesEntry(bundle,scriptPath,manifest,error) ||
        !TLinkJSSDKPreflight(bundle.manifest,platform,execution,error))return nil;
    return bundle;
}
static uint64_t SDKNowMs(){return (uint64_t)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();}
static NSDictionary *SDKFailure(NSString *code){return @{@"ok":@NO,@"code":code,@"error":@"Run is stopped",@"retryable":@NO};}
BOOL TLinkJSSDKRun(JSContext *context,TLinkJSManifest *bundle,NSString *platform,NSString *execution,NSString *runId,
    NSString *(^stopCode)(void),void (^log)(NSString *,NSString *),BOOL (^mayLog)(void)){
    if(context.exception)return NO;
    if(!context || !bundle || !stopCode || !log || !mayLog){
        if(context)context.exception=[JSValue valueWithNewErrorFromMessage:@"SDK v2 host callbacks and admission are required" inContext:context];
        return NO;
    }
    NSError *error=nil;
    if(!TLinkJSSDKPreflight(bundle.manifest,platform,execution,&error)){
        context.exception=[JSValue valueWithNewErrorFromMessage:error.localizedDescription inContext:context];return NO;
    }
    NSString *(^stop)(void)=[stopCode copy];
    NSDictionary *info=@{@"engine":@"JavaScriptCore",@"apiVersion":@2,@"runtime":platform,
        @"execution":execution,@"runId":runId?:@"",@"manifest":bundle.manifest};
    JSValue *host=[JSValue valueWithNewObjectInContext:context];
    host[@"info"]=info;host[@"capabilities"]=TLinkJSSDKCapabilities(platform,execution);
    host[@"stopCode"]=^NSString *{return stop?stop():@"cancelled";};
    host[@"readModule"]=^NSDictionary *(NSString *path){
        NSString *code=stop?stop():@"cancelled";
        return code?SDKFailure(code):[bundle moduleAtRelativePath:path];
    };
    host[@"sleep"]=^NSDictionary *(JSValue *value){
        double ms=[value isNumber]?[value toDouble]:-1;
        if(!std::isfinite(ms)||ms<0||ms>TLinkJSSDK::MaxWaitDurationMs||std::floor(ms)!=ms)
            return @{@"ok":@NO,@"code":@"invalid_argument",@"error":@"Invalid milliseconds",@"retryable":@NO};
        uint64_t start=SDKNowMs();
        for(;;){
            NSString *code=stop?stop():@"cancelled";if(code)return SDKFailure(code);
            uint64_t elapsed=SDKNowMs()-start;
            if(elapsed>=(uint64_t)ms)return @{@"ok":@YES,@"code":@"ok",@"value":@{@"requestedMs":@(ms),@"elapsedMs":@(elapsed)}};
            [NSThread sleepForTimeInterval:(double)std::min<uint64_t>(50,(uint64_t)ms-elapsed)/1000.0];
        }
    };
    // Capture native sinks as lexical parameters; never publish legacy bridge
    // callbacks, manifest, include, global sleep or TLinkauto into the v2 context.
    JSValue *consoleFactory=[context evaluateScript:[NSString stringWithFormat:
        @"(function(_tlinkautoLog,_tlinkautoLogCanAccept){%@;return this.console;})",TLinkJSConsolePrelude()]];
    JSValue *consoleObject=[consoleFactory callWithArguments:@[[log copy],[mayLog copy]]];
    JSValue *arguments=[context evaluateScript:[NSString stringWithFormat:
        @"(function(){var module={exports:{}};%@;return module.exports;})()",TLinkJSArgumentsSource()]];
    JSValue *moduleFactory=[context evaluateScript:TLinkJSModuleLoaderSource()];
    JSValue *bootstrap=[context evaluateScript:TLinkJSSDKBootstrapSource()];
    if(context.exception)return NO;
    JSValue *loader=[bootstrap callWithArguments:@[context.globalObject,host,arguments,moduleFactory,consoleObject]];
    if(context.exception)return NO;
    [loader invokeMethod:@"run" withArguments:@[]];
    return !context.exception && !(stop?stop():@"cancelled");
}
