#pragma once
#include "TLinkJSAppURLCore.h"
#include "../TLinkNativeBudget.h"
#import <Foundation/Foundation.h>

namespace TLinkJSSDK { namespace AppURL {
inline NSDictionary *failure(Code code){
    return @{@"ok":@NO,@"code":[NSString stringWithUTF8String:App::name(code)],
        @"error":@"URL scheme observation unavailable",@"retryable":@NO,@"effect":@"none"};
}
inline Code readPlan(id input,Plan &out){
    if(![input isKindOfClass:NSDictionary.class]||[input count]!=1)return Code::InvalidArgument;
    id value=((NSDictionary *)input)[@"reference"];
    if(![value isKindOfClass:NSString.class]||[value length]<2||[value length]>MaxReferenceBytes)
        return Code::InvalidArgument;
    NSData *ascii=[value dataUsingEncoding:NSASCIIStringEncoding allowLossyConversion:NO];
    if(!ascii||!ascii.length||ascii.length!=[value length]||ascii.length>MaxReferenceBytes)
        return Code::InvalidArgument;
    return parse(std::string(static_cast<const char *>(ascii.bytes),ascii.length),out);
}
inline NSDictionary *invoke(id input,const ProviderPtr &provider,const Stop &stop){
    @autoreleasepool{@try{try{
        Plan plan;Code code=readPlan(input,plan);if(code!=Code::OK)return AppURL::failure(code);
        if(!provider)return AppURL::failure(Code::Unsupported);
        if(!stop)return AppURL::failure(Code::Cancelled);
        auto parent=TLinkCurrentNativeBudget();
        const uint64_t deadline=TLinkNativeDeadline(double(ObservationCeilingMs)/1000);
        auto budget=parent?std::make_shared<TLinkNativeBudget>(deadline,parent):
            std::make_shared<TLinkNativeBudget>(nullptr,deadline,MaxReplyBytes);
        TLinkNativeBudgetScope scope(budget);
        const Stop check=[budget,stop]{
            @try{
                const Code state=stop();if(state!=Code::OK)return state;
                switch(budget->reason()){
                    case TLinkNativeStop::Cancelled:return Code::Cancelled;
                    case TLinkNativeStop::Deadline:return Code::Timeout;
                    case TLinkNativeStop::OutputLimit:return Code::OutputLimit;
                    case TLinkNativeStop::None:return Code::OK;
                }
            }@catch(__unused NSException *exception){return Code::BackendUnavailable;}
            return Code::BackendUnavailable;
        };
        code=check();if(code!=Code::OK)return AppURL::failure(code);
        if(!budget->outputAllowed(MaxReplyBytes))return AppURL::failure(Code::OutputLimit);
        const auto result=provider->invoke(plan,check);
        if(result.code!=Code::OK)return AppURL::failure(result.code);
        NSDictionary *reply=@{@"ok":@YES,@"code":@"ok",@"value":@{
            @"schema":@"app_url_support_v2",@"source":@"uiapplication_can_open_url",
            @"status":result.observedPositive?@"observed":@"unknown",
            @"canHandle":result.observedPositive?(id)@YES:NSNull.null,
            @"launchability":@"unknown",@"effect":@"none",@"deviceQualified":@NO}};
        NSData *encoded=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];
        if(!encoded)return AppURL::failure(Code::BackendUnavailable);
        if(encoded.length>MaxReplyBytes||!budget->outputAllowed(encoded.length))return AppURL::failure(Code::OutputLimit);
        // Publication rechecks current caller and full native authority after
        // boxing. It never makes a second canOpenURL call.
        code=provider->publication(check);
        return code==Code::OK?reply:AppURL::failure(code);
    }catch(...){return AppURL::failure(Code::BackendUnavailable);}}
    @catch(__unused NSException *exception){return AppURL::failure(Code::BackendUnavailable);}}
}
}}
