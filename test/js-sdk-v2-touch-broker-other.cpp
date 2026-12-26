#include "../shared/TLinkTouchInputBroker.h"
#include "../shared/jsruntime/TLinkJSTouchNative.h"
TLinkJSSDK::Touch::NativePlatform TLinkNativePlatformFromOtherTranslationUnit(){
    return TLinkJSSDK::Touch::nativeEndpointSnapshot().platform;
}
TLinkJSSDK::Touch::InputBroker *TLinkTouchBrokerFromOtherTranslationUnit(){
    return &TLinkJSSDK::Touch::processInputBroker();
}
TLinkJSSDK::Touch::InputClaim TLinkTouchClaimFromOtherTranslationUnit(){
    return TLinkJSSDK::Touch::inputClaim();
}
