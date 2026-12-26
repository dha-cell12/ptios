#include "../shared/TLinkTouchInputBroker.h"
TLinkJSSDK::Touch::InputBroker *TLinkTouchBrokerFromOtherTranslationUnit(){
    return &TLinkJSSDK::Touch::processInputBroker();
}
TLinkJSSDK::Touch::InputClaim TLinkTouchClaimFromOtherTranslationUnit(){
    return TLinkJSSDK::Touch::inputClaim();
}
