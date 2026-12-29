#pragma once
#include "TLinkJSFeedbackCore.h"
#include "../TLinkNativeBudget.h"

namespace TLinkJSSDK { namespace Feedback {
inline NSDictionary *failure(Code code){
    return @{@"ok":@NO,@"code":[NSString stringWithUTF8String:Touch::name(code)],@"error":@"Toast unavailable",
        @"retryable":@NO,@"effect":code==Code::OutcomeUncertain?@"maybe_queued":@"none"};
}
inline Code stopped(NSString *code){
    if(!code)return Code::OK;
    for(Code value:{Code::Cancelled,Code::Timeout,Code::OutputLimit,Code::LicenseRequired,Code::PermissionDenied,
        Code::OwnerMismatch,Code::ContextChanged,Code::BackendUnavailable})if([code isEqual:[NSString stringWithUTF8String:Touch::name(value)]])return value;
    return Code::Cancelled;
}
inline bool integer(id value,uint32_t &out){
    if(![value isKindOfClass:NSNumber.class]||CFGetTypeID((__bridge CFTypeRef)value)==CFBooleanGetTypeID())return false;
    const double n=[value doubleValue];
    if(!std::isfinite(n)||n<0||n>MaxDurationMs||std::floor(n)!=n)return false;
    if([value isKindOfClass:NSDecimalNumber.class]){
        NSDecimal a=[(NSDecimalNumber *)value decimalValue];
        NSDecimal b=[[NSDecimalNumber decimalNumberWithMantissa:uint64_t(n) exponent:0 isNegative:NO] decimalValue];
        if(NSDecimalIsNotANumber(&a)||NSDecimalCompare(&a,&b)!=NSOrderedSame)return false;
    }
    out=uint32_t(n);return true;
}
inline bool readPlan(id input,Plan &out){
    if(![input isKindOfClass:NSDictionary.class]||[input count]!=5)return false;
    NSDictionary *d=input;
    for(NSString *key in @[@"text",@"style",@"placement",@"durationMs",@"fontSize"])if(!d[key])return false;
    id text=d[@"text"],style=d[@"style"],placement=d[@"placement"];
    if(![text isKindOfClass:NSString.class]||![style isKindOfClass:NSString.class]||
        ![placement isKindOfClass:NSString.class]||[text length]>MaxTextScalars*2)return false;
    NSData *bytes=[text dataUsingEncoding:NSUTF8StringEncoding allowLossyConversion:NO];
    if(!bytes||!bytes.length||bytes.length>MaxTextBytes)return false;
    Plan plan;plan.text.assign(static_cast<const char *>(bytes.bytes),bytes.length);
    if([style isEqual:@"message"])plan.style=Style::Message;
    else if([style isEqual:@"success"])plan.style=Style::Success;
    else if([style isEqual:@"warning"])plan.style=Style::Warning;
    else if([style isEqual:@"error"])plan.style=Style::Error;else return false;
    if([placement isEqual:@"top"])plan.placement=Placement::Top;
    else if([placement isEqual:@"bottom"])plan.placement=Placement::Bottom;else return false;
    if(!integer(d[@"durationMs"],plan.durationMs)||!integer(d[@"fontSize"],plan.fontSize)||!valid(plan))return false;
    out=std::move(plan);return true;
}
inline Code availability(const ProviderPtr &provider){
    @try{try{return provider?provider->availability():Code::Unsupported;}catch(...){return Code::BackendUnavailable;}}
    @catch(__unused NSException *exception){return Code::BackendUnavailable;}
}
inline Code availability(NSString *platform,NSString *execution){
    @try{try{return Feedback::availability(std::string(platform.UTF8String?:""),std::string(execution.UTF8String?:""));}catch(...){return Code::BackendUnavailable;}}
    @catch(__unused NSException *exception){return Code::BackendUnavailable;}
}
inline NSDictionary *invoke(id input,const ProviderPtr &provider,const Stop &stop){
    bool mayHaveAccepted=false;
    @try{try{
        Plan plan;if(!readPlan(input,plan))return Feedback::failure(Code::InvalidArgument);
        if(!stop)return Feedback::failure(Code::Cancelled);
        Code code=stop();if(code!=Code::OK)return Feedback::failure(code);
        if(!provider)return Feedback::failure(Code::Unsupported);
        const auto parent=TLinkCurrentNativeBudget();
        const uint64_t deadline=TLinkNativeDeadline(double(DispatchCeilingMs)/1000.0);
        constexpr size_t ReplyLimit=512;
        const auto budget=parent?std::make_shared<TLinkNativeBudget>(deadline,parent):
            std::make_shared<TLinkNativeBudget>(nullptr,deadline,ReplyLimit);
        TLinkNativeBudgetScope scope(budget);
        const Stop check=[budget,stop]{
            const Code caller=stop();if(caller!=Code::OK)return caller;
            switch(budget->reason()){
                case TLinkNativeStop::Cancelled:return Code::Cancelled;
                case TLinkNativeStop::Deadline:return Code::Timeout;
                case TLinkNativeStop::OutputLimit:return Code::OutputLimit;
                case TLinkNativeStop::None:return Code::OK;
            }return Code::Cancelled;
        };
        code=check();if(code!=Code::OK)return Feedback::failure(code);
        if(!budget->outputAllowed(ReplyLimit))return Feedback::failure(Code::OutputLimit);
        // No JS values, Foundation objects or stack references enter the native
        // queue. The provider/adapter retain only a bounded plan and safe stop.
        mayHaveAccepted=true;
        const DispatchResult result=provider->invoke(plan,check);
        mayHaveAccepted=result.accepted;
        if(result.code!=Code::OK)return Feedback::failure(result.code);
        if(!result.accepted)return Feedback::failure(Code::OutcomeUncertain);
        NSDictionary *reply=@{@"ok":@YES,@"code":@"ok",@"value":@{
            @"schema":@"feedback_toast_v2",@"status":@"queued",@"effect":@"queued",
            @"renderedVerified":@NO,@"deviceQualified":@NO,@"durationMs":@(plan.durationMs)}};
        NSData *encoded=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];
        if(!encoded||encoded.length>ReplyLimit||!budget->outputAllowed(encoded.length)||check()!=Code::OK||
            availability(provider)!=Code::OK||check()!=Code::OK)return Feedback::failure(Code::OutcomeUncertain);
        return reply;
    }catch(...){return Feedback::failure(mayHaveAccepted?Code::OutcomeUncertain:Code::BackendUnavailable);}}
    @catch(__unused NSException *exception){return Feedback::failure(mayHaveAccepted?Code::OutcomeUncertain:Code::BackendUnavailable);}
}
}}

