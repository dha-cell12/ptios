#pragma once
#include "TLinkJSDeviceCore.h"
#include "../TLinkNativeBudget.h"
#import <Foundation/Foundation.h>

namespace TLinkJSSDK { namespace Device {
inline NSDictionary *failure(Code code){return @{@"ok":@NO,@"code":[NSString stringWithUTF8String:App::name(code)],
    @"error":@"Device observation unavailable",@"retryable":@NO};}
inline Code availability(const ProviderPtr &provider,Operation operation=Operation::SystemBattery){
    @try{try{return provider?provider->availability(operation):Code::Unsupported;}catch(...){return Code::BackendUnavailable;}}
    @catch(__unused NSException *exception){return Code::BackendUnavailable;}
}
inline NSDictionary *invokeBattery(id arguments,const ProviderPtr &provider,const Stop &stop){
    @try{try{
        if(![arguments isKindOfClass:NSArray.class]||[arguments count]!=0)return Device::failure(Code::InvalidArgument);
        if(!stop)return Device::failure(Code::Cancelled);
        Code code=stop();if(code!=Code::OK)return Device::failure(code);if(!provider)return Device::failure(Code::Unsupported);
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
        TLinkSystemStatus::Admission admission;if(!admission)return Device::failure(Code::Busy);
        const Result result=provider->batteryUnderAdmission(check,App::nowMs,admission);if(result.code!=Code::OK)return Device::failure(result.code);
        const auto &battery=result.battery;
        const auto level=TLinkSystemStatus::levelState(battery),charging=TLinkSystemStatus::chargingState(battery);
        const bool levelKnown=level==TLinkSystemStatus::State::Available,chargingKnown=charging==TLinkSystemStatus::State::Available;
        NSString *state=!chargingKnown?@"unknown":battery.state==1?@"unplugged":battery.state==2?@"charging":@"full";
        NSDictionary *reply=@{@"ok":@YES,@"code":@"ok",@"value":@{
            @"schema":@"battery_v2",@"status":@"partial",@"source":@"UIDevice_read_only",@"atomic":@NO,@"cache":@"none",@"deviceQualified":@NO,
            @"monitoringEnabled":@(battery.monitoring),@"levelPercent":levelKnown?(id)@(battery.level*100):NSNull.null,
            @"levelStatus":[NSString stringWithUTF8String:TLinkSystemStatus::name(level)],
            @"charging":chargingKnown?(id)@(battery.state==2||battery.state==3):NSNull.null,
            @"chargingStatus":[NSString stringWithUTF8String:TLinkSystemStatus::name(charging)],@"batteryState":state,
            @"startedMonoMs":@(result.startedMs),@"completedMonoMs":@(result.completedMs)}};
        code=check();if(code!=Code::OK)return Device::failure(code);
        code=availability(provider);if(code!=Code::OK)return Device::failure(code);
        NSData *encoded=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];
        if(!encoded||encoded.length>2048||!budget->outputAllowed(encoded.length))return Device::failure(Code::OutputLimit);
        code=availability(provider);if(code!=Code::OK)return Device::failure(code);
        code=check();return code==Code::OK?reply:Device::failure(code);
    }catch(...){return Device::failure(Code::BackendUnavailable);}}
    @catch(__unused NSException *exception){return Device::failure(Code::BackendUnavailable);}
}
}}
