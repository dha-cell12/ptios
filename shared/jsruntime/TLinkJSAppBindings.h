#pragma once
#include "TLinkJSAppCore.h"
#include "../TLinkAppQueriesNative.h"

namespace TLinkJSSDK { namespace App {
inline NSDictionary *failure(Code code){return @{@"ok":@NO,@"code":[NSString stringWithUTF8String:name(code)],
    @"error":@"App observation unavailable",@"retryable":@NO};}
inline Code stopped(NSString *code){
    if(!code)return Code::OK;
    for(Code value:{Code::Cancelled,Code::Timeout,Code::OutputLimit,Code::LicenseRequired,Code::PermissionDenied,
        Code::OwnerMismatch,Code::ContextChanged,Code::BackendUnavailable})if([code isEqual:[NSString stringWithUTF8String:name(value)]])return value;
    return Code::Cancelled;
}
inline Code availability(const ProviderPtr &provider){
    @try{try{return provider?provider->availability():Code::Unsupported;}catch(...){return Code::BackendUnavailable;}}
    @catch(__unused NSException *exception){return Code::BackendUnavailable;}
}
inline NSDictionary *invoke(id input,const ProviderPtr &provider,const Stop &stop){
    @try{try{
        size_t limit=0;
        if(![input isKindOfClass:NSDictionary.class]||[input count]!=1||!TLinkAppQueryLimit(input[@"limit"],limit))return failure(Code::InvalidArgument);
        if(!stop)return failure(Code::Cancelled);
        Code code=stop();if(code!=Code::OK)return failure(code);
        if(!provider)return failure(Code::Unsupported);
        auto parent=TLinkCurrentNativeBudget();
        auto budget=parent?std::make_shared<TLinkNativeBudget>(TLinkNativeDeadline(0.5),parent):
            std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(0.5),32768);
        TLinkNativeBudgetScope scope(budget);
        const Stop check=[&]{
            const Code caller=stop();if(caller!=Code::OK)return caller;
            switch(budget->reason()){
                case TLinkNativeStop::Cancelled:return Code::Cancelled;case TLinkNativeStop::Deadline:return Code::Timeout;
                case TLinkNativeStop::OutputLimit:return Code::OutputLimit;case TLinkNativeStop::None:return Code::OK;
            }return Code::Cancelled;
        };
        TLinkAppQueries::BindingAdmission binding;if(!binding)return failure(Code::Busy);
        const Result result=provider->runningUnderBinding(limit,check,nowMs,binding);if(result.code!=Code::OK)return failure(result.code);
        NSMutableArray *items=[NSMutableArray arrayWithCapacity:result.inventory.apps.size()];
        for(const auto &app:result.inventory.apps)[items addObject:@{
            @"bundleId":[NSString stringWithUTF8String:app.bundleId.c_str()],@"pid":@(app.pid),@"state":@"unknown"}];
        // Rebox only typed public observations, never private paths or old envelopes.
        NSDictionary *reply=@{@"ok":@YES,@"code":@"ok",@"value":@{
            @"schema":@"app_running_v2",@"status":@"partial",@"complete":@NO,@"verified":@NO,@"deviceQualified":@NO,
            @"atomic":@NO,@"cache":@"none",@"source":@"corroborated_registry_process_observation",
            @"startedMonoMs":@(result.startedMs),@"completedMonoMs":@(result.completedMs),@"items":items,
            @"rejectedCount":@(result.inventory.rejected),@"ambiguousCount":@(result.inventory.ambiguous),
            @"truncated":@(result.inventory.truncated),@"warnings":@[@"incomplete_observation_not_absence",@"device_qualification_pending"]}};
        code=check();if(code!=Code::OK)return failure(code);
        code=availability(provider);if(code!=Code::OK)return failure(code);
        NSData *encoded=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];
        if(!encoded||encoded.length>32768||!budget->outputAllowed(encoded.length))return failure(Code::OutputLimit);
        code=availability(provider);if(code!=Code::OK)return failure(code);
        code=check();return code==Code::OK?reply:failure(code);
    }catch(...){return failure(Code::BackendUnavailable);}}
    @catch(__unused NSException *exception){return failure(Code::BackendUnavailable);}
}
}}
