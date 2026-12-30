#pragma once
#include "TLinkJSAppURLCore.h"
#include "../TLinkNativeDispatch.h"
#import <Foundation/Foundation.h>
#import <objc/runtime.h>
#include <atomic>
#include <chrono>
#include <condition_variable>

@protocol TLinkSDKURLApplication <NSObject>
+ (id)sharedApplication;
- (BOOL)canOpenURL:(NSURL *)url;
@end

namespace TLinkJSSDK { namespace AppURL { namespace Darwin {
inline Code rootSupportForClass(NSString *processBundle,Class factory){
    @try{
        // Selector metadata only: capability discovery never queries a scheme.
        if(![processBundle isEqualToString:@"com.apple.springboard"]||!factory||
            !class_getClassMethod(factory,@selector(sharedApplication))||
            !class_getInstanceMethod(factory,@selector(canOpenURL:)))return Code::Unsupported;
        return Code::OK;
    }@catch(__unused NSException *exception){return Code::BackendUnavailable;}
}
inline Code rootSupport(){
    @try{return rootSupportForClass(NSBundle.mainBundle.bundleIdentifier,NSClassFromString(@"UIApplication"));}
    @catch(__unused NSException *exception){return Code::BackendUnavailable;}
}
inline Code nativeStop(const TLinkNativeBudgetPtr &budget){
    switch(budget?budget->reason():TLinkNativeStop::None){
        case TLinkNativeStop::Cancelled:return Code::Cancelled;
        case TLinkNativeStop::Deadline:return Code::Timeout;
        case TLinkNativeStop::OutputLimit:return Code::OutputLimit;
        case TLinkNativeStop::None:return Code::OK;
    }return Code::BackendUnavailable;
}
inline std::atomic<bool> &dispatchPending(){static std::atomic<bool> value{false};return value;}
inline Result readRootWithClass(NSString *processBundle,Class factory,const Owner &owner,const Plan &plan,
    const Stop &current,const Stop &mainAuthorize){
    @autoreleasepool{@try{try{
        if(!owner.valid())return {Code::OwnerMismatch,false};
        if(!referenceSyntax(plan.reference))return {Code::InvalidArgument,false};
        const char *reference=canonical(plan);if(!reference)return {Code::Unsupported,false};
        if(!current||!mainAuthorize)return {Code::Cancelled,false};
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::milliseconds(ObservationCeilingMs);
        const auto budget=TLinkCurrentNativeBudget();
        Code code=current();if(code!=Code::OK)return {code,false};
        code=nativeStop(budget);if(code!=Code::OK)return {code,false};
        code=rootSupportForClass(processBundle,factory);if(code!=Code::OK)return {code,false};
        struct Delivery {
            std::mutex mutex;
            std::condition_variable changed;
            std::atomic<bool> abandoned{false};
            bool done=false;
            Result result;
        };
        const auto delivery=std::make_shared<Delivery>();
        const Owner owned=owner;const Stop cached=mainAuthorize;
        // No caller/JS callback is retained by this main-queue block. It has
        // immutable scheme constant, exact owner, budget and pure cached policy.
        // The waiting caller separately polls its live admission and abandons
        // expired work; no retry or alternate UI/native route is possible.
        void (^read)(void)=^{
            Result result;
            @autoreleasepool{
                @try{try{
                    TLinkNativeBudgetScope scope(budget);
                    const auto safe=[&]{
                        if(delivery->abandoned.load(std::memory_order_acquire))return Code::Cancelled;
                        if(std::chrono::steady_clock::now()>=deadline)return Code::Timeout;
                        Code status=nativeStop(budget);if(status!=Code::OK)return status;
                        status=cached();if(status!=Code::OK)return status;
                        if(delivery->abandoned.load(std::memory_order_acquire))return Code::Cancelled;
                        if(std::chrono::steady_clock::now()>=deadline)return Code::Timeout;
                        return nativeStop(budget);
                    };
                    const auto observe=[&]()->Result{
                        if(![NSThread isMainThread]||!owned.valid())return {Code::OwnerMismatch,false};
                        Code state=safe();if(state!=Code::OK)return {state,false};
                        Class<TLinkSDKURLApplication> applicationClass=(Class<TLinkSDKURLApplication>)factory;
                        id<TLinkSDKURLApplication> application=[applicationClass sharedApplication];
                        if(!application||!class_getInstanceMethod(object_getClass(application),@selector(canOpenURL:)))
                            return {Code::BackendUnavailable,false};
                        // Only the independently allowlisted immutable constant
                        // reaches NSURL. No caller path, host, query or payload.
                        NSString *schemeReference=[NSString stringWithUTF8String:reference];
                        NSURL *url=[NSURL URLWithString:schemeReference];
                        if(!url||![[url absoluteString] isEqualToString:schemeReference])
                            return {Code::BackendUnavailable,false};
                        state=safe();if(state!=Code::OK)return {state,false};
                        const BOOL positive=[application canOpenURL:url];
                        state=safe();
                        return state==Code::OK?Result{Code::OK,positive!=NO}:Result{state,false};
                    };
                    result=observe();
                }catch(...){result={Code::BackendUnavailable,false};}}
                @catch(__unused NSException *exception){result={Code::BackendUnavailable,false};}
            }
            {
                std::lock_guard<std::mutex> lock(delivery->mutex);
                if(!delivery->abandoned.load(std::memory_order_acquire))delivery->result=result;
                // The slot is reusable only when the exact old callback has
                // returned; queued work never permits a new overlapping read.
                dispatchPending().store(false,std::memory_order_release);
                delivery->done=true;
            }
            delivery->changed.notify_all();
        };
        bool free=false;
        if(!dispatchPending().compare_exchange_strong(free,true,std::memory_order_acq_rel))return {Code::Busy,false};
        if([NSThread isMainThread])read();else dispatch_async(dispatch_get_main_queue(),read);
        Result result;
        for(;;){
            code=current();
            if(code==Code::OK)code=nativeStop(budget);
            if(code==Code::OK&&std::chrono::steady_clock::now()>=deadline)code=Code::Timeout;
            if(code!=Code::OK){delivery->abandoned.store(true,std::memory_order_release);return {code,false};}
            std::unique_lock<std::mutex> lock(delivery->mutex);
            if(delivery->done){result=delivery->result;break;}
            delivery->changed.wait_for(lock,std::chrono::milliseconds(5));
        }
        code=current();if(code==Code::OK)code=nativeStop(budget);
        if(code==Code::OK&&std::chrono::steady_clock::now()>=deadline)code=Code::Timeout;
        return code==Code::OK?result:Result{code,false};
    }catch(...){return {Code::BackendUnavailable,false};}}
    @catch(__unused NSException *exception){return {Code::BackendUnavailable,false};}}
}
inline Result readRoot(const Owner &owner,const Plan &plan,const Stop &current,const Stop &mainAuthorize){
    @try{return readRootWithClass(NSBundle.mainBundle.bundleIdentifier,NSClassFromString(@"UIApplication"),owner,plan,current,mainAuthorize);}
    @catch(__unused NSException *exception){return {Code::BackendUnavailable,false};}
}
}}}
