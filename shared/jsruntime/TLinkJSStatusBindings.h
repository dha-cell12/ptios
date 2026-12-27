#pragma once
#include "TLinkJSDeviceBindings.h"
#include "../TLinkSystemStatusNative.h"

namespace TLinkJSSDK { namespace Device {
inline NSDictionary *invokeStatus(id arguments,const ProviderPtr &provider,const Stop &stop){
    @autoreleasepool { @try{try{
        if(![arguments isKindOfClass:NSArray.class]||[arguments count]!=0)return Device::failure(Code::InvalidArgument);
        if(!stop)return Device::failure(Code::Cancelled);
        Code code=stop();if(code!=Code::OK)return Device::failure(code);if(!provider)return Device::failure(Code::Unsupported);
        auto parent=TLinkCurrentNativeBudget();auto budget=parent?std::make_shared<TLinkNativeBudget>(TLinkNativeDeadline(2),parent):
            std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(2),16384);
        TLinkNativeBudgetScope scope(budget);
        const Stop check=[&]{
            const Code caller=stop();if(caller!=Code::OK)return caller;
            switch(budget->reason()){
                case TLinkNativeStop::Cancelled:return Code::Cancelled;case TLinkNativeStop::Deadline:return Code::Timeout;
                case TLinkNativeStop::OutputLimit:return Code::OutputLimit;case TLinkNativeStop::None:return Code::OK;
            }return Code::Cancelled;
        };
        TLinkSystemStatus::Admission admission;if(!admission)return Device::failure(Code::Busy);
        const auto result=provider->statusUnderAdmission(check,App::nowMs,admission);if(result.code!=Code::OK)return Device::failure(result.code);
        // Runtime::Unknown intentionally leaves every service unobserved. A
        // registered SDK target is not proof that a named peer/daemon is running.
        NSMutableDictionary *value=[TLinkStatusResult(result.status,TLinkSystemStatus::Runtime::Unknown,result.startedMs,result.completedMs) mutableCopy];
        value[@"schema"]=@"system_status_v2";value[@"version"]=@2;value[@"deviceQualified"]=@NO;
        value[@"runtime"]=@{@"platform":result.platform==Platform::Rootfull?@"rootfull":@"trollstore",@"execution":@"native",
            @"source":@"registered_sdk_endpoint",@"deviceQualified":@NO};
        NSDictionary *reply=@{@"ok":@YES,@"code":@"ok",@"value":[value copy]};
        code=check();if(code!=Code::OK)return Device::failure(code);
        code=availability(provider,Operation::SystemStatus);if(code!=Code::OK)return Device::failure(code);
        NSData *encoded=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];
        if(!encoded||encoded.length>16384||!budget->outputAllowed(encoded.length))return Device::failure(Code::OutputLimit);
        code=availability(provider,Operation::SystemStatus);if(code!=Code::OK)return Device::failure(code);
        code=check();return code==Code::OK?reply:Device::failure(code);
    }catch(...){return Device::failure(Code::BackendUnavailable);}}
    @catch(__unused NSException *exception){return Device::failure(Code::BackendUnavailable);}}
}
}}
