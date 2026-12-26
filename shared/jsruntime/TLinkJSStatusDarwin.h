#pragma once
#include "TLinkJSDeviceCore.h"
#include "../TLinkSystemStatusNative.h"

namespace TLinkJSSDK { namespace Device { namespace Darwin {
// Metadata-only: battery and individual S1 fields can remain unsupported.
inline Code statusSupport(){return [NSProcessInfo respondsToSelector:@selector(processInfo)]?Code::OK:Code::Unsupported;}
using BatteryReader=std::function<Code(Battery &,const std::function<bool()> &)>;
inline Code readStatus(Status &out,const std::function<bool()> &stop,const BatteryReader &batteryRead){
    out={};if(!stop||stop())return Code::Cancelled;
    if(!batteryRead)return Code::BackendUnavailable;
    // Reuse the existing S1 sampler; it neither enables monitoring nor probes peers.
    Status sample=TLinkReadSystemStatus(nullptr);if(stop())return Code::Cancelled;
    // Preserve the SDK's checked NSInteger battery-state conversion at its own
    // final battery observation; the overall status snapshot remains non-atomic.
    Battery battery;const Code batteryCode=batteryRead(battery,stop);
    if(batteryCode==Code::OK)sample.battery=battery;
    else if(batteryCode==Code::Unsupported)sample.battery={};
    else if(batteryCode==Code::BackendUnavailable){sample.battery={};sample.battery.support=TLinkSystemStatus::State::Unavailable;}
    else return batteryCode;
    if(stop())return Code::Cancelled;
    out=sample;return Code::OK;
}
}}}
