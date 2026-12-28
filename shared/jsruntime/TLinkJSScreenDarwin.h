#pragma once
#include "TLinkJSDeviceCore.h"
#include "../TLinkScreenGeometryNative.h"

namespace TLinkJSSDK { namespace Device { namespace Darwin {
inline Code screenSupportWithClass(Class factory){
    return [factory respondsToSelector:@selector(mainScreen)]&&
        [factory instancesRespondToSelector:@selector(bounds)]&&[factory instancesRespondToSelector:@selector(fixedCoordinateSpace)]&&
        [factory instancesRespondToSelector:@selector(nativeBounds)]&&[factory instancesRespondToSelector:@selector(scale)]&&
        [factory instancesRespondToSelector:@selector(nativeScale)]?Code::OK:Code::Unsupported;
}
inline Code screenSupport(){return screenSupportWithClass(NSClassFromString(@"UIScreen"));}
// Reuse the actual G1 sampler. Its UIKit reads are synchronous on the main queue.
// Endpoint agreement detects observed changes, not rotation or capture mapping.
inline Code readScreen(Screen &out,const std::function<bool()> &stop){
    out={};if(!stop||stop())return Code::Cancelled;
    if(screenSupport()!=Code::OK)return Code::Unsupported;
    const auto before=TLinkGeometryObserve();if(stop())return Code::Cancelled;
    const auto after=TLinkGeometryObserve();if(stop())return Code::Cancelled;
    if(!validScreen(before.sample)||!validScreen(after.sample))return Code::BackendUnavailable;
    if(before.generation!=after.generation||!TLinkScreenGeometry::equal(before.sample,after.sample))return Code::ContextChanged;
    static_cast<TLinkScreenGeometry::Sample &>(out)=after.sample;out.geometryGeneration=after.generation;return Code::OK;
}
}}}
