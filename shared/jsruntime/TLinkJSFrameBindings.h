#pragma once
#include "TLinkJSFrameCore.h"
#include "TLinkJSStorageFileBindings.h"
#include "../TLinkNativeBudget.h"
#import <Foundation/Foundation.h>

namespace TLinkJSSDK { namespace Frame {
inline NSDictionary *failure(Code code){return @{@"ok":@NO,@"code":[NSString stringWithUTF8String:App::name(code)],
    @"error":@"Owned frame unavailable",@"retryable":@NO};}
inline Code budgetCode(const Stop &stop,const TLinkNativeBudgetPtr &budget){
    if(!stop)return Code::Cancelled;
    const Code code=stop();if(code!=Code::OK)return code;
    switch(budget->reason()){
        case TLinkNativeStop::Cancelled:return Code::Cancelled;case TLinkNativeStop::Deadline:return Code::Timeout;
        case TLinkNativeStop::OutputLimit:return Code::OutputLimit;case TLinkNativeStop::None:return Code::OK;
    }return Code::Cancelled;
}
inline NSDictionary *invokeCapture(const std::shared_ptr<Run> &run,id options,const Stop &stop){
    @try{try{
        if(!run||![options isKindOfClass:NSDictionary.class]||[options count]!=2||![options[@"format"] isEqual:@"native"])return failure(Code::InvalidArgument);
        double ttl=0;if(!Storage::integerNumber(options[@"ttlMs"],1,MaxTTL,ttl))return failure(Code::InvalidArgument);
        auto parent=TLinkCurrentNativeBudget();
        auto budget=parent?std::make_shared<TLinkNativeBudget>(TLinkNativeDeadline(5),parent):
            std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(5),1024);
        TLinkNativeBudgetScope scope(budget);
        const Stop check=[&]{return budgetCode(stop,budget);};
        Code code=check();if(code!=Code::OK)return failure(code);
        if(!budget->outputAllowed(512))return failure(Code::OutputLimit);
        const Result captured=run->capture(uint32_t(ttl),check);
        if(captured.code!=Code::OK)return failure(captured.code);
        struct Guard{Run &run;uint64_t token;bool keep=false;~Guard(){if(!keep)run.close(token);}} guard{*run,captured.token,false};
        NSDictionary *reply=@{@"ok":@YES,@"code":@"ok",@"value":@{@"token":@(captured.token),
            @"width":@(captured.value.width),@"height":@(captured.value.height),
            @"pixelFormat":captured.value.format==Format::BGRA?@"BGRA":@"RGBA",
            @"coordinateSpace":@"frame-pixels",@"ttlMs":@(captured.ttl),@"deviceQualified":@NO}};
        NSData *encoded=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];
        if(!encoded||encoded.length>512||!budget->outputAllowed(encoded.length))return failure(Code::OutputLimit);
        code=run->admitPublication(captured.token,check);if(code!=Code::OK)return failure(code);
        guard.keep=true;return reply;
    }catch(...){return failure(Code::BackendUnavailable);}}
    @catch(__unused NSException *exception){return failure(Code::BackendUnavailable);}
}
inline NSDictionary *invokeClose(const std::shared_ptr<Run> &run,id value){
    @try{try{
        double token=0;if(!run||!Storage::integerNumber(value,1,double(MaxToken),token))return failure(Code::InvalidArgument);
        const auto result=run->close(uint64_t(token));if(result.code!=Code::OK)return failure(result.code);
        return @{@"ok":@YES,@"code":@"ok",@"value":@{@"closed":@YES,@"alreadyClosed":@(result.already)}};
    }catch(...){return failure(Code::BackendUnavailable);}}
    @catch(__unused NSException *exception){return failure(Code::BackendUnavailable);}
}
}}
