#include "../shared/jsruntime/TLinkJSModalCore.h"
bool otherModalEndpointIs(TLinkJSSDK::Modal::Kind kind,const TLinkJSSDK::Modal::EndpointPtr &endpoint){
    return TLinkJSSDK::Modal::endpointSnapshot(kind)==endpoint;
}
