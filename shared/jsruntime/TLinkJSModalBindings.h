#pragma once
#include "TLinkJSModalCore.h"
#include "TLinkJSFeedbackBindings.h"

namespace TLinkJSSDK { namespace Modal {
inline NSDictionary *failure(Code code,bool accepted=false){
    return @{@"ok":@NO,@"code":[NSString stringWithUTF8String:Touch::name(code)],@"error":@"Modal feedback unavailable",
        @"retryable":@NO,@"effect":(accepted||code==Code::OutcomeUncertain)?@"maybe_shown":@"none"};
}
inline bool integer(id value,uint32_t &out){
    if(![value isKindOfClass:NSNumber.class]||CFGetTypeID((__bridge CFTypeRef)value)==CFBooleanGetTypeID())return false;
    const double n=[value doubleValue];
    if(!std::isfinite(n)||n<MinTimeoutMs||n>MaxTimeoutMs||std::floor(n)!=n)return false;
    if([value isKindOfClass:NSDecimalNumber.class]){
        NSDecimal a=[(NSDecimalNumber *)value decimalValue];
        NSDecimal b=[[NSDecimalNumber decimalNumberWithMantissa:uint64_t(n) exponent:0 isNegative:NO] decimalValue];
        if(NSDecimalIsNotANumber(&a)||NSDecimalCompare(&a,&b)!=NSOrderedSame)return false;
    }
    out=uint32_t(n);return true;
}
inline bool readText(id value,std::string &out,size_t scalarLimit,size_t byteLimit){
    if(![value isKindOfClass:NSString.class]||[value length]>2*scalarLimit)return false;
    NSData *bytes=[value dataUsingEncoding:NSUTF8StringEncoding allowLossyConversion:NO];
    if(!bytes||!bytes.length||bytes.length>byteLimit)return false;
    std::string text(static_cast<const char *>(bytes.bytes),bytes.length);
    if(!Modal::validText(text,scalarLimit,byteLimit))return false;
    out=std::move(text);return true;
}
inline bool readPlan(Kind kind,id input,Plan &out){
    if(!validKind(kind)||![input isKindOfClass:NSDictionary.class])return false;
    NSDictionary *d=input;
    if([d count]!=(kind==Kind::Alert?2u:3u)||!d[@"text"]||!d[@"timeoutMs"])return false;
    Plan plan;plan.kind=kind;
    if(!readText(d[@"text"],plan.text,Feedback::MaxTextScalars,Feedback::MaxTextBytes)||
        !Modal::integer(d[@"timeoutMs"],plan.timeoutMs))return false;
    if(kind==Kind::Dialog){
        id choices=d[@"choices"];
        if(![choices isKindOfClass:NSArray.class]||![choices count]||[choices count]>MaxChoices)return false;
        for(id item in (NSArray *)choices){
            std::string choice;if(!readText(item,choice,MaxChoiceScalars,MaxChoiceBytes))return false;
            plan.choices.push_back(std::move(choice));
        }
    }
    if(!Modal::valid(plan))return false;
    out=std::move(plan);return true;
}
inline Code availability(Kind kind,const ProviderPtr &provider){
    @try{try{return provider?provider->availability(kind):Code::Unsupported;}catch(...){return Code::BackendUnavailable;}}
    @catch(__unused NSException *exception){return Code::BackendUnavailable;}
}
inline Code availability(Kind kind,NSString *platform,NSString *execution){
    @try{try{return Modal::availability(kind,std::string(platform.UTF8String?:""),std::string(execution.UTF8String?:""));}catch(...){return Code::BackendUnavailable;}}
    @catch(__unused NSException *exception){return Code::BackendUnavailable;}
}
inline NSDictionary *invoke(Kind kind,id input,const ProviderPtr &provider,const Stop &stop){
    bool mayHaveAccepted=false;
    @try{try{
        Plan plan;if(!readPlan(kind,input,plan))return Modal::failure(Code::InvalidArgument);
        if(!stop)return Modal::failure(Code::Cancelled);
        Code code=stop();if(code!=Code::OK)return Modal::failure(code);
        if(!provider)return Modal::failure(Code::Unsupported);
        const auto parent=TLinkCurrentNativeBudget();
        const uint64_t deadline=TLinkNativeDeadline(double(plan.timeoutMs)/1000.0);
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
            }
            return Code::Cancelled;
        };
        code=check();if(code!=Code::OK)return Modal::failure(code);
        if(!budget->outputAllowed(ReplyLimit))return Modal::failure(Code::OutputLimit);
        mayHaveAccepted=true;
        const Response result=provider->invoke(plan,check);
        mayHaveAccepted=result.accepted;
        if(result.code!=Code::OK)return Modal::failure(result.code,result.accepted);
        if(!result.accepted||!result.closed||!validDecision(plan,result))return Modal::failure(Code::OutcomeUncertain,true);
        NSString *decision=result.decision==Decision::Confirmed?@"confirmed":result.decision==Decision::Cancelled?@"cancelled":@"selected";
        id choiceIndex=result.decision==Decision::Selected?(id)@(result.choiceIndex):(id)NSNull.null;
        NSDictionary *reply=@{@"ok":@YES,@"code":@"ok",@"value":@{
            @"schema":kind==Kind::Alert?@"feedback_alert_v2":@"feedback_dialog_v2",
            @"status":@"closed",@"effect":@"user_response",@"response":decision,@"choiceIndex":choiceIndex,
            @"renderedVerified":@NO,@"deviceQualified":@NO}};
        NSData *encoded=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];
        if(!encoded||encoded.length>ReplyLimit||!budget->outputAllowed(encoded.length)||check()!=Code::OK||
            Modal::availability(kind,provider)!=Code::OK||check()!=Code::OK)return Modal::failure(Code::OutcomeUncertain,true);
        return reply;
    }catch(...){return Modal::failure(mayHaveAccepted?Code::OutcomeUncertain:Code::BackendUnavailable,mayHaveAccepted);}}
    @catch(__unused NSException *exception){return Modal::failure(mayHaveAccepted?Code::OutcomeUncertain:Code::BackendUnavailable,mayHaveAccepted);}
}
}}
