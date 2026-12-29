#pragma once
#include "TLinkJSModalCore.h"
#include "TLinkJSFeedbackBindings.h"

namespace TLinkJSSDK { namespace Modal {
inline NSDictionary *failure(Code code,bool accepted=false){
    return @{@"ok":@NO,@"code":[NSString stringWithUTF8String:Touch::name(code)],@"error":@"Modal feedback unavailable",
        @"retryable":@NO,@"effect":(accepted||code==Code::OutcomeUncertain)?@"maybe_shown":@"none"};
}
// Additive only on a native failure. No public status query, text, run IDs,
// choices, native references or response dictionary; bounded fixed fields.
constexpr size_t ModalReplyLimit=512;
inline NSDictionary *transportRecord(const Response &reply){
    if(!transportConsistent(reply))return nil;
    const auto &t=reply.transport;
    NSString *retirement=nil;
    switch(t.retirement){
        case Retirement::NoEffect:retirement=@"no_effect";break;
        case Retirement::Receipt:retirement=@"receipt";break;
        case Retirement::Pending:retirement=@"pending";break;
        case Retirement::Quarantined:retirement=@"quarantined";break;
        case Retirement::Unreported:return nil;
    }
    if(!retirement)return nil;
    id create=t.createReturned?(id)@(t.createStatus):(id)NSNull.null;
    id receive=t.receiveReturned?(id)@(t.receiveStatus):(id)NSNull.null;
    id cancel=t.cancelReturned?(id)@(t.cancelStatus):(id)NSNull.null;
    id fault=t.receiveFault?(id)@(t.receiveFaultStatus):(id)NSNull.null;
    return @{@"schema":@"feedback_modal_transport_v1",@"retirement":retirement,@"closed":@(reply.closed),
        @"serviceTTLSeconds":@(t.serviceTTLSeconds),@"receivePolls":@(t.receivePolls),@"elapsedMs":@(t.elapsedMs),
        @"createStatus":create,@"receiveStatus":receive,@"receiveFaultStatus":fault,@"responseFlagClass":@(t.responseFlagClass),
        @"cancelAttempted":@(t.cancelAttempted),@"cancelStatus":cancel,
        @"stopCode":[NSString stringWithUTF8String:Touch::name(t.stop)]};
}
inline NSDictionary *transportFailure(const Response &reply,const std::shared_ptr<TLinkNativeBudget> &budget){
    NSDictionary *base=Modal::failure(reply.code,reply.accepted);
    @try{try{
        NSDictionary *record=transportRecord(reply);if(!record)return base;
        NSMutableDictionary *answer=[base mutableCopy];answer[@"transport"]=record;
        NSData *encoded=[NSJSONSerialization dataWithJSONObject:answer options:0 error:nil];
        if(encoded.length&&encoded.length<=ModalReplyLimit&&budget&&budget->outputAllowed(encoded.length))return [answer copy];
    }catch(...){}}
    @catch(__unused NSException *exception){}
    return base;
}
// Emit at most one own-run record per admitted operation using the existing
// bounded log sink and its live policy. Never let telemetry change a result.
inline void logTransport(Kind kind,const Response &reply,BOOL (^mayLog)(void),void (^log)(NSString *,NSString *))noexcept{
    @try{try{
        if(!mayLog||!log||!mayLog())return;
        NSDictionary *record=transportRecord(reply);if(!record)return;
        NSMutableDictionary *summary=[record mutableCopy];
        summary[@"operation"]=kind==Kind::Alert?@"feedback.alert":@"feedback.dialog";
        summary[@"code"]=[NSString stringWithUTF8String:Touch::name(reply.code)];
        NSData *encoded=[NSJSONSerialization dataWithJSONObject:summary options:0 error:nil];
        if(!encoded.length||encoded.length>ModalReplyLimit)return;
        NSString *json=[[NSString alloc]initWithData:encoded encoding:NSUTF8StringEncoding];
        if(json.length&&mayLog())log(@"info",[@"[PTIOS_MODAL_TRANSPORT_V1] " stringByAppendingString:json]);
    }catch(...){}}
    @catch(__unused NSException *exception){}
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
inline NSDictionary *invoke(Kind kind,id input,const ProviderPtr &provider,const Stop &stop,
    BOOL (^mayLog)(void)=nullptr,void (^log)(NSString *,NSString *)=nullptr){
    bool mayHaveAccepted=false;
    @try{try{
        Plan plan;if(!readPlan(kind,input,plan))return Modal::failure(Code::InvalidArgument);
        if(!stop)return Modal::failure(Code::Cancelled);
        Code code=stop();if(code!=Code::OK)return Modal::failure(code);
        if(!provider)return Modal::failure(Code::Unsupported);
        const auto parent=TLinkCurrentNativeBudget();
        const uint64_t deadline=TLinkNativeDeadline(double(plan.timeoutMs)/1000.0);
        const auto budget=parent?std::make_shared<TLinkNativeBudget>(deadline,parent):
            std::make_shared<TLinkNativeBudget>(nullptr,deadline,ModalReplyLimit);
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
        if(!budget->outputAllowed(ModalReplyLimit))return Modal::failure(Code::OutputLimit);
        mayHaveAccepted=true;
        const Response result=provider->invoke(plan,check);
        mayHaveAccepted=result.accepted;
        if(result.code!=Code::OK){
            logTransport(kind,result,mayLog,log);
            return transportFailure(result,budget);
        }
        if(!result.accepted||!result.closed||!validDecision(plan,result)){
            const Response uncertainResult=Modal::uncertain(result);
            logTransport(kind,uncertainResult,mayLog,log);
            return transportFailure(uncertainResult,budget);
        }
        NSString *decision=result.decision==Decision::Confirmed?@"confirmed":result.decision==Decision::Cancelled?@"cancelled":@"selected";
        id choiceIndex=result.decision==Decision::Selected?(id)@(result.choiceIndex):(id)NSNull.null;
        NSDictionary *reply=@{@"ok":@YES,@"code":@"ok",@"value":@{
            @"schema":kind==Kind::Alert?@"feedback_alert_v2":@"feedback_dialog_v2",
            @"status":@"closed",@"effect":@"user_response",@"response":decision,@"choiceIndex":choiceIndex,
            @"renderedVerified":@NO,@"deviceQualified":@NO}};
        NSData *encoded=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];
        if(!encoded||encoded.length>ModalReplyLimit||!budget->outputAllowed(encoded.length)||check()!=Code::OK||
            Modal::availability(kind,provider)!=Code::OK||check()!=Code::OK){
            const Response uncertainResult=Modal::uncertain(result);
            logTransport(kind,uncertainResult,mayLog,log);
            return transportFailure(uncertainResult,budget);
        }
        return reply;
    }catch(...){return Modal::failure(mayHaveAccepted?Code::OutcomeUncertain:Code::BackendUnavailable,mayHaveAccepted);}}
    @catch(__unused NSException *exception){return Modal::failure(mayHaveAccepted?Code::OutcomeUncertain:Code::BackendUnavailable,mayHaveAccepted);}
}
}}
