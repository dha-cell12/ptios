#pragma once
#include "TLinkJSDeviceCore.h"
#include "../TLinkDeviceSettingsNative.h"

namespace TLinkJSSDK { namespace Device { namespace Darwin {
inline Code settingsSupport(){return [NSProcessInfo respondsToSelector:@selector(processInfo)]?Code::OK:Code::Unsupported;}
inline Code readSettings(Settings &out,const std::function<bool()> &stop){
    out={};if(!stop||stop())return Code::Cancelled;
    // Direct S2a getter sampling; no legacy wire or setter invocation.
    const auto sample=TLinkSettingsRead(nullptr);if(stop())return Code::Cancelled;
    out=sample;return Code::OK;
}
}}}
