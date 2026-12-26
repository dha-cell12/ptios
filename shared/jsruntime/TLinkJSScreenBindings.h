#pragma once
#include "TLinkJSDeviceBindings.h"

namespace TLinkJSSDK { namespace Device {
inline NSDictionary *invokeScreen(id arguments,const ProviderPtr &provider,const Stop &stop){
    @try{try{
        if(![arguments isKindOfClass:NSArray.class]||[arguments count]!=0)return failure(Code::InvalidArgument);
        if(!stop)return failure(Code::Cancelled);
        Code code=stop();if(code!=Code::OK)return failure(code);if(!provider)return failure(Code::Unsupported);
        auto parent=TLinkCurrentNativeBudget();
        auto budget=parent?std::make_shared<TLinkNativeBudget>(TLinkNativeDeadline(2),parent):
            std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(2),2048);
        TLinkNativeBudgetScope scope(budget);
        const Stop check=[&]{
            const Code caller=stop();if(caller!=Code::OK)return caller;
            switch(budget->reason()){
                case TLinkNativeStop::Cancelled:return Code::Cancelled;case TLinkNativeStop::Deadline:return Code::Timeout;
                case TLinkNativeStop::OutputLimit:return Code::OutputLimit;case TLinkNativeStop::None:return Code::OK;
            }return Code::Cancelled;
        };
        TLinkSystemStatus::Admission admission;if(!admission)return failure(Code::Busy);
        const ScreenResult result=provider->screenUnderAdmission(check,App::nowMs,admission);
        if(result.code!=Code::OK)return failure(result.code);
        const auto &s=result.screen;
        NSDictionary *reply=@{@"ok":@YES,@"code":@"ok",@"value":@{
            @"schema":@"screen_size_v2",@"status":@"partial",@"source":@"UIScreen.nativeBounds",@"coordinateSpace":@"native-pixels",
            @"reference":@"native-display",@"width":@(s.nativePixels.width),@"height":@(s.nativePixels.height),
            @"scale":@(s.scale),@"nativeScale":@(s.nativeScale),@"orientation":@"unknown",@"rotationTracked":@NO,
            @"capturePixels":NSNull.null,@"uiMapping":@"unsupported",@"verified":@NO,@"deviceQualified":@NO,
            @"atomic":@NO,@"cache":@"none",@"consistency":@"endpoint_samples_equal",
            @"startedMonoMs":@(result.startedMs),@"completedMonoMs":@(result.completedMs)}};
        code=check();if(code!=Code::OK)return failure(code);
        code=availability(provider,Operation::ScreenSize);if(code!=Code::OK)return failure(code);
        NSData *encoded=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];
        if(!encoded||encoded.length>2048||!budget->outputAllowed(encoded.length))return failure(Code::OutputLimit);
        code=availability(provider,Operation::ScreenSize);if(code!=Code::OK)return failure(code);
        code=check();return code==Code::OK?reply:failure(code);
    }catch(...){return failure(Code::BackendUnavailable);}}
    @catch(__unused NSException *exception){return failure(Code::BackendUnavailable);}
}
}}
