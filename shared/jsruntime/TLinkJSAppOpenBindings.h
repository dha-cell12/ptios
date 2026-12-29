#pragma once
#include "TLinkJSAppOpenCore.h"
#include "../TLinkNativeBudget.h"

namespace TLinkJSSDK { namespace AppOpen {
inline NSDictionary *failure(Code code){
    return @{@"ok":@NO,@"code":[NSString stringWithUTF8String:Touch::name(code)],@"error":@"App launch unavailable",
        @"retryable":@NO,@"effect":code==Code::OutcomeUncertain?@"maybe_launched":@"none"};
}
inline Code stopped(NSString *code){
    if(!code)return Code::OK;
    for(Code value:{Code::Cancelled,Code::Timeout,Code::OutputLimit,Code::LicenseRequired,Code::PermissionDenied,
        Code::OwnerMismatch,Code::ContextChanged,Code::BackendUnavailable}){
        if([code isEqual:[NSString stringWithUTF8String:Touch::name(value)]])return value;
    }
    return Code::Cancelled;
}
inline bool readPlan(id input,Plan &out){
    if(![input isKindOfClass:NSDictionary.class]||[input count]!=1)return false;
    id value=((NSDictionary *)input)[@"bundleId"];
    if(![value isKindOfClass:NSString.class]||[value length]==0||[value length]>TLinkAppQueries::MaxBundle)return false;
    NSData *bytes=[value dataUsingEncoding:NSUTF8StringEncoding allowLossyConversion:NO];
    if(!bytes||!bytes.length||bytes.length>TLinkAppQueries::MaxBundle)return false;
    Plan plan;plan.bundleId.assign(static_cast<const char *>(bytes.bytes),bytes.length);
    if(!valid(plan))return false;
    out=std::move(plan);return true;
}
inline Code availability(const ProviderPtr &provider){
    @try{try{return provider?provider->availability():Code::Unsupported;}catch(...){return Code::BackendUnavailable;}}
    @catch(__unused NSException *exception){return Code::BackendUnavailable;}
}
inline Code availability(NSString *platform,NSString *execution){
    @try{try{return AppOpen::availability(std::string(platform.UTF8String?:""),std::string(execution.UTF8String?:""));}catch(...){return Code::BackendUnavailable;}}
    @catch(__unused NSException *exception){return Code::BackendUnavailable;}
}
inline NSDictionary *invoke(id input,const ProviderPtr &provider,const Stop &stop){
    bool mayHaveAttempted=false;
    @try{try{
        Plan plan;if(!readPlan(input,plan))return AppOpen::failure(Code::InvalidArgument);
        if(!stop)return AppOpen::failure(Code::Cancelled);
        if(!provider)return AppOpen::failure(Code::Unsupported);
        const auto parent=TLinkCurrentNativeBudget();
        const uint64_t deadline=TLinkNativeDeadline(double(DispatchCeilingMs)/1000.0);
        constexpr size_t ReplyLimit=512;
        const auto budget=parent?std::make_shared<TLinkNativeBudget>(deadline,parent):
            std::make_shared<TLinkNativeBudget>(nullptr,deadline,ReplyLimit);
        TLinkNativeBudgetScope scope(budget);
        const Stop check=[budget,stop]{
            @autoreleasepool{
                @try{
                    const Code caller=stop();if(caller!=Code::OK)return caller;
                    switch(budget->reason()){
                        case TLinkNativeStop::Cancelled:return Code::Cancelled;
                        case TLinkNativeStop::Deadline:return Code::Timeout;
                        case TLinkNativeStop::OutputLimit:return Code::OutputLimit;
                        case TLinkNativeStop::None:return Code::OK;
                    }
                }@catch(__unused NSException *exception){return Code::BackendUnavailable;}
                return Code::Cancelled;
            }
        };
        const Code ready=check();if(ready!=Code::OK)return AppOpen::failure(ready);
        if(!budget->outputAllowed(ReplyLimit))return AppOpen::failure(Code::OutputLimit);
        // The fixed reply can be built and measured before effect. After the
        // native worker's final full live authority check, only the bounded
        // output/stop/owner publication rejoin remains on the caller; never
        // enter a cold license discovery wait after the caller deadline.
        NSDictionary *reply=@{@"ok":@YES,@"code":@"ok",@"value":@{
            @"schema":@"app_open_v2",@"effect":@"accepted",@"foregroundVerified":@NO,@"deviceQualified":@NO}};
        NSData *encoded=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];
        if(!encoded||encoded.length>ReplyLimit||!budget->outputAllowed(encoded.length))return AppOpen::failure(Code::OutputLimit);
        const Code prepared=check();if(prepared!=Code::OK)return AppOpen::failure(prepared);
        mayHaveAttempted=true;
        const Result result=provider->invoke(plan,check);
        mayHaveAttempted=result.attempted;
        if(result.code!=Code::OK)return AppOpen::failure(result.code);
        if(!result.attempted)return AppOpen::failure(Code::OutcomeUncertain);
        if(!budget->outputAllowed(encoded.length)||check()!=Code::OK||provider->publication()!=Code::OK||
            check()!=Code::OK)return AppOpen::failure(Code::OutcomeUncertain);
        return reply;
    }catch(...){return AppOpen::failure(mayHaveAttempted?Code::OutcomeUncertain:Code::BackendUnavailable);}}
    @catch(__unused NSException *exception){return AppOpen::failure(mayHaveAttempted?Code::OutcomeUncertain:Code::BackendUnavailable);}
}
}}
