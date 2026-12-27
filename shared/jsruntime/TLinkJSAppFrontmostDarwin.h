#pragma once
#include "TLinkJSAppCore.h"
#include "../TLinkNativeDispatch.h"
#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#import <TargetConditionals.h>
#import <objc/runtime.h>
#include <dlfcn.h>

@protocol TLinkSDKFrontmostSpringBoard <NSObject>
+ (id)sharedApplication;
- (id)_accessibilityFrontMostApplication;
@end
@protocol TLinkSDKFrontmostApplication <NSObject>
- (NSString *)bundleIdentifier;
@end

namespace TLinkJSSDK { namespace App { namespace Darwin {
// No scan, AX, task wire, legacy fallback, cache or launch. Each invocation
// performs at most one direct frontmost observation on the selected backend.
inline Code frontmostNativeStop(){
    const auto budget=TLinkCurrentNativeBudget();if(!budget)return Code::OK;
    switch(budget->reason()){
        case TLinkNativeStop::Cancelled:return Code::Cancelled;
        case TLinkNativeStop::Deadline:return Code::Timeout;
        case TLinkNativeStop::OutputLimit:return Code::OutputLimit;
        case TLinkNativeStop::None:return Code::OK;
    }return Code::BackendUnavailable;
}
inline Code frontmostStop(const std::function<bool()> &stop){
    const Code first=frontmostNativeStop();if(first!=Code::OK)return first;
    if(!stop||stop()){
        const Code state=frontmostNativeStop();return state==Code::OK?Code::Cancelled:state;
    }
    return frontmostNativeStop();
}
inline Code frontmostValue(id value,FrontmostSource source,FrontmostSample &out){
    FrontmostSample sample;sample.source=source;
    if(!value){out=std::move(sample);return Code::OK;}
    if(![value isKindOfClass:NSString.class])return Code::BackendUnavailable;
    NSString *identifier=value;
    if(identifier.length==0){out=std::move(sample);return Code::OK;}
    if(identifier.length>TLinkAppQueries::MaxBundle)return Code::BackendUnavailable;
    NSData *ascii=[identifier dataUsingEncoding:NSASCIIStringEncoding allowLossyConversion:false];
    if(!ascii||ascii.length!=identifier.length||ascii.length>TLinkAppQueries::MaxBundle)return Code::BackendUnavailable;
    sample.bundleId.assign(static_cast<const char *>(ascii.bytes),ascii.length);
    if(!TLinkAppQueries::bundle(sample.bundleId))return Code::BackendUnavailable;
    sample.observed=true;out=std::move(sample);return Code::OK;
}
// Metadata only; no sharedApplication, frontmost selector or getters here.
inline Code rootFrontmostSupportForClass(NSString *processBundle,Class factory){
    if(![processBundle isEqualToString:@"com.apple.springboard"]||!factory||
        !class_getClassMethod(factory,@selector(sharedApplication))||
        !class_getInstanceMethod(factory,@selector(_accessibilityFrontMostApplication)))return Code::Unsupported;
    return Code::OK;
}
inline Code rootFrontmostSupport(){
    @try{return rootFrontmostSupportForClass(NSBundle.mainBundle.bundleIdentifier,NSClassFromString(@"SpringBoard"));}
    @catch(__unused NSException *exception){return Code::BackendUnavailable;}
}
inline Code readRootFrontmostWithClass(NSString *processBundle,Class factory,FrontmostSample &out,const std::function<bool()> &stop){
    @try{try{
        Code code=frontmostStop(stop);if(code!=Code::OK)return code;
        code=rootFrontmostSupportForClass(processBundle,factory);if(code!=Code::OK)return code;
        __block Code readCode=Code::BackendUnavailable;__block FrontmostSample pending;
        // Synchronous main queue. The native budget is inherited by the worker
        // delivery, and only native TLS is checked there (not owner-thread callbacks).
        const auto read=^{
            @autoreleasepool{@try{try{
                readCode=frontmostNativeStop();if(readCode!=Code::OK)return;
                if(![NSThread isMainThread]){readCode=Code::BackendUnavailable;return;}
                Class<TLinkSDKFrontmostSpringBoard> boardClass=(Class<TLinkSDKFrontmostSpringBoard>)factory;
                id<TLinkSDKFrontmostSpringBoard> board=[boardClass sharedApplication];
                readCode=frontmostNativeStop();if(readCode!=Code::OK)return;
                if(!board||!class_getInstanceMethod(object_getClass(board),@selector(_accessibilityFrontMostApplication))){
                    readCode=Code::BackendUnavailable;return;
                }
                id app=[board _accessibilityFrontMostApplication];
                readCode=frontmostNativeStop();if(readCode!=Code::OK)return;
                if(!app){readCode=frontmostValue(nil,FrontmostSource::RootSpringBoard,pending);return;}
                if(!class_getInstanceMethod(object_getClass(app),@selector(bundleIdentifier))){
                    readCode=Code::BackendUnavailable;return;
                }
                id identifier=[(id<TLinkSDKFrontmostApplication>)app bundleIdentifier];
                readCode=frontmostNativeStop();if(readCode!=Code::OK)return;
                readCode=frontmostValue(identifier,FrontmostSource::RootSpringBoard,pending);
            }catch(...){readCode=Code::BackendUnavailable;}}
            @catch(__unused NSException *exception){readCode=Code::BackendUnavailable;}}
        };
        if([NSThread isMainThread])read();else TLinkNativeDispatchSync(dispatch_get_main_queue(),read);
        code=frontmostStop(stop);if(code!=Code::OK)return code;
        if(readCode==Code::OK){out=std::move(pending);}
        return readCode;
    }catch(...){return Code::BackendUnavailable;}}
    @catch(__unused NSException *exception){return Code::BackendUnavailable;}
}
inline Code readRootFrontmost(FrontmostSample &out,const std::function<bool()> &stop){
    @try{try{
        const Code code=frontmostStop(stop);if(code!=Code::OK)return code;
        return readRootFrontmostWithClass(NSBundle.mainBundle.bundleIdentifier,NSClassFromString(@"SpringBoard"),out,stop);
    }catch(...){return Code::BackendUnavailable;}}
    @catch(__unused NSException *exception){return Code::BackendUnavailable;}
}

using FrontmostCopy=CFStringRef (*)(void);
using FrontmostResolver=std::function<FrontmostCopy(const char *)>;
struct TrollFrontmostSelection {
    FrontmostSource source=FrontmostSource::Unknown;
    FrontmostCopy reader=nullptr;
};
template<class Resolve> inline TrollFrontmostSelection selectTrollFrontmost(Resolve resolve){
    TrollFrontmostSelection selected;
    selected.source=FrontmostSource::TrollSBSCopy;
    selected.reader=resolve("SBSCopyFrontmostApplicationDisplayIdentifier");
    if(!selected.reader){
        selected.source=FrontmostSource::TrollSBSMainDisplay;
        selected.reader=resolve("SBSCopyFrontmostApplicationDisplayIdentifierForMainDisplay");
    }
    return selected;
}
inline Code readTrollFrontmostSelected(FrontmostSample &out,const std::function<bool()> &stop,const TrollFrontmostSelection &selected){
    @try{try{
        Code code=frontmostStop(stop);if(code!=Code::OK)return code;
        if(!selected.reader)return Code::Unsupported;
        if(selected.source!=FrontmostSource::TrollSBSCopy&&selected.source!=FrontmostSource::TrollSBSMainDisplay)return Code::BackendUnavailable;
        CFStringRef value=selected.reader();
        // Both selected symbols are Copy APIs. Retire on every exit, including stop/invalid value.
        struct Owner{CFStringRef value;~Owner(){if(value)CFRelease(value);}} owner{value};
        code=frontmostStop(stop);if(code!=Code::OK)return code;
        if(value&&CFGetTypeID(value)!=CFStringGetTypeID())return Code::BackendUnavailable;
        FrontmostSample pending;code=frontmostValue((__bridge id)value,selected.source,pending);if(code!=Code::OK)return code;
        code=frontmostStop(stop);if(code==Code::OK){out=std::move(pending);}return code;
    }catch(...){return Code::BackendUnavailable;}}
    @catch(__unused NSException *exception){return Code::BackendUnavailable;}
}
// Known retained-object symbols from the legacy provider, selected by presence
// only. A present primary returning nullptr is a valid absent observation.
inline Code readTrollFrontmostWithResolver(FrontmostSample &out,const std::function<bool()> &stop,const FrontmostResolver &resolve){
    @try{try{
        Code code=frontmostStop(stop);if(code!=Code::OK)return code;
        if(!resolve)return Code::Unsupported;
        const auto selected=selectTrollFrontmost(resolve);
        code=frontmostStop(stop);if(code!=Code::OK)return code;
        return readTrollFrontmostSelected(out,stop,selected);
    }catch(...){return Code::BackendUnavailable;}}
    @catch(__unused NSException *exception){return Code::BackendUnavailable;}
}
inline Code trollFrontmostSupport(){
// Build-local registration only. Do not load SBS or resolve symbols in preflight.
#if TARGET_OS_IPHONE
    return Code::OK;
#else
    return Code::Unsupported;
#endif
}
// Process-lifetime pin for the known trusted system framework and selected
// function only. C++ local-static initialization is thread-safe, reached only
// on the first admitted actual read. No foreground sample is cached here.
struct TrollFrontmostLibrary {
    void *handle=nullptr;
    TrollFrontmostSelection selected;
};
inline const TrollFrontmostLibrary &trollFrontmostSystemLibrary(){
    static const TrollFrontmostLibrary library=[]{
        TrollFrontmostLibrary value;
        value.handle=dlopen("/System/Library/PrivateFrameworks/SpringBoardServices.framework/SpringBoardServices",RTLD_LAZY|RTLD_LOCAL);
        if(!value.handle)return value;
        value.selected=selectTrollFrontmost([&](const char *name){return reinterpret_cast<FrontmostCopy>(dlsym(value.handle,name));});
        // Retain the dlopen reference for process lifetime so the selected
        // symbol remains valid for concurrent admitted reads.
        return value;
    }();
    return library;
}
inline Code readTrollFrontmost(FrontmostSample &out,const std::function<bool()> &stop){
    @try{try{
        Code code=frontmostStop(stop);if(code!=Code::OK)return code;
        if(trollFrontmostSupport()!=Code::OK)return Code::Unsupported;
        const auto &library=trollFrontmostSystemLibrary();
        code=frontmostStop(stop);if(code!=Code::OK)return code;
        if(!library.handle)return Code::Unsupported;
        return readTrollFrontmostSelected(out,stop,library.selected);
    }catch(...){return Code::BackendUnavailable;}}
    @catch(__unused NSException *exception){return Code::BackendUnavailable;}
}
}}}
