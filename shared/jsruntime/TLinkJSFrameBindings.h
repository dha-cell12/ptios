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
inline NSDictionary *invokePick(const std::shared_ptr<Run> &run,Operation op,id tokenValue,id arguments,const Stop &stop){
    @try{try{
        double token=0;if(!run||!pickOperation(op)||!Storage::integerNumber(tokenValue,1,double(MaxToken),token)||
            ![arguments isKindOfClass:NSArray.class])return failure(Code::InvalidArgument);
        const NSUInteger count=[arguments count];if(!count||count>MaxPickPoints||(op==Operation::FramePickColor&&count!=1))return failure(Code::InvalidArgument);
        auto parent=TLinkCurrentNativeBudget();
        // Existing task69 C01 ceiling, bounded output, and caller deadline/cancel.
        auto budget=parent?std::make_shared<TLinkNativeBudget>(TLinkNativeDeadline(3),parent):
            std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(3),MaxColorReplyBytes);
        TLinkNativeBudgetScope scope(budget);const Stop check=[&]{return budgetCode(stop,budget);};
        Code code=check();if(code!=Code::OK)return failure(code);
        std::vector<Point> points;points.reserve(count);
        for(id entry in (NSArray *)arguments){
            double x=0,y=0;if(![entry isKindOfClass:NSDictionary.class]||[entry count]!=2||
                !Storage::integerNumber(entry[@"x"],0,2147483647.0,x)||!Storage::integerNumber(entry[@"y"],0,2147483647.0,y))return failure(Code::InvalidArgument);
            points.push_back(Point{int(x),int(y)});
        }
        if(!budget->outputAllowed(128+64*points.size()))return failure(Code::OutputLimit);
        const auto found=run->pick(uint64_t(token),points,check);if(found.code!=Code::OK)return failure(found.code);
        NSMutableArray *colors=[NSMutableArray arrayWithCapacity:found.colors.size()];
        for(const auto &pixel:found.colors){
            code=check();if(code!=Code::OK)return failure(code);
            [colors addObject:@{@"x":@(pixel.x),@"y":@(pixel.y),@"red":@(pixel.red),@"green":@(pixel.green),@"blue":@(pixel.blue)}];
        }
        NSDictionary *reply=@{@"ok":@YES,@"code":@"ok",@"value":op==Operation::FramePickColor?colors[0]:[colors copy]};
        NSData *encoded=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];
        if(!encoded||encoded.length>MaxColorReplyBytes||!budget->outputAllowed(encoded.length))return failure(Code::OutputLimit);
        code=run->admitPickPublication(uint64_t(token),check);return code==Code::OK?reply:failure(code);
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
