#pragma once
#include "TLinkJSDeviceCore.h"
#include "../TLinkNativeDispatch.h"
#include "TLinkJSScreenDarwin.h"
#include "TLinkJSTouchNative.h"
#import <Foundation/Foundation.h>

@protocol TLinkSDKBatteryDevice <NSObject>
+ (id)currentDevice;
- (BOOL)isBatteryMonitoringEnabled;
- (float)batteryLevel;
- (NSInteger)batteryState;
@end
namespace TLinkJSSDK { namespace Device { namespace Darwin {
inline bool supported(Class factory){
    return [factory respondsToSelector:@selector(currentDevice)]&&
        [factory instancesRespondToSelector:@selector(isBatteryMonitoringEnabled)]&&
        [factory instancesRespondToSelector:@selector(batteryLevel)]&&[factory instancesRespondToSelector:@selector(batteryState)];
}
inline Code support(){return supported(NSClassFromString(@"UIDevice"))?Code::OK:Code::Unsupported;}
// Delivery is synchronous (or skips the operation); the block must not escape.
using Deliver=std::function<void(dispatch_block_t)>;
inline void deliverOnMain(dispatch_block_t read){
    if([NSThread isMainThread])read();else TLinkNativeDispatchSync(dispatch_get_main_queue(),read);
}
inline Code readBatteryWithClass(Class factory,Battery &out,const std::function<bool()> &stop,const Deliver &deliver=deliverOnMain){
    out={};if(!stop||stop())return Code::Cancelled;
    if(!supported(factory))return Code::Unsupported;
    if(!deliver)return Code::BackendUnavailable;
    __block Battery sample;__block Code code=Code::BackendUnavailable;
    deliver(^{
        @autoreleasepool { @try { try {
        if(stop()){code=Code::Cancelled;return;}
        id<TLinkSDKBatteryDevice> device=[factory currentDevice];if(!device)return;
        if(stop()){code=Code::Cancelled;return;}
        sample.support=TLinkSystemStatus::State::Available;sample.monitoring=[device isBatteryMonitoringEnabled];
        if(sample.monitoring){
            if(stop()){code=Code::Cancelled;return;}sample.level=[device batteryLevel];
            if(stop()){code=Code::Cancelled;return;}const NSInteger state=[device batteryState];
            sample.state=state>=0&&state<=3?int(state):-1;
            if(stop()){code=Code::Cancelled;return;}
            if(![device isBatteryMonitoringEnabled]){sample.monitoring=false;sample.level=-1;sample.state=0;}
        }
        code=stop()?Code::Cancelled:Code::OK;
        }catch(...){code=Code::BackendUnavailable;}}
        @catch(__unused NSException *exception){code=Code::BackendUnavailable;}}
    });
    if(code==Code::OK)out=sample;return code;
}
inline Code readBattery(Battery &out,const std::function<bool()> &stop){
    return readBatteryWithClass(NSClassFromString(@"UIDevice"),out,stop);
}
}}}
#include "TLinkJSStatusDarwin.h"
#include "TLinkJSSettingsDarwin.h"
namespace TLinkJSSDK { namespace Device {
inline void registerDarwinEndpoint(Platform platform,Stop authorize){
    Endpoint endpoint;endpoint.platform=platform;endpoint.authorize=std::move(authorize);
    endpoint.support=Darwin::support;endpoint.battery=Darwin::readBattery;
    endpoint.screenSupport=Darwin::screenSupport;endpoint.screen=Darwin::readScreen;
    endpoint.touchExtent=[platform](double &w,double &h,uint64_t &generation){
        const auto touch=Touch::nativeEndpointSnapshot();
        if(!((platform==Platform::Rootfull&&touch.platform==Touch::NativePlatform::Rootfull)||
             (platform==Platform::TrollStore&&touch.platform==Touch::NativePlatform::TrollStore))||!touch.geometry)return false;
        // Already under the screen observation gate. This only reads the broker's
        // configured dimensions; no input, touch authorization or mapping probe.
        if(!touch.generation||touch.generation!=Touch::nativeEndpointGeneration().load(std::memory_order_acquire))return false;
        if(!touch.geometry(w,h)||touch.generation!=Touch::nativeEndpointGeneration().load(std::memory_order_acquire))return false;
        generation=touch.generation;return true;
    };
    endpoint.statusSupport=Darwin::statusSupport;
    endpoint.status=[](Status &out,const std::function<bool()> &stop){return Darwin::readStatus(out,stop,Darwin::readBattery);};
    endpoint.settingsSupport=Darwin::settingsSupport;endpoint.settings=Darwin::readSettings;
    installEndpoint(std::move(endpoint));
}
}}
