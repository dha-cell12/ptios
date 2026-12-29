#include "../shared/jsruntime/TLinkJSFeedbackCore.h"
bool otherFeedbackEndpointIs(const TLinkJSSDK::Feedback::EndpointPtr &endpoint){
    return TLinkJSSDK::Feedback::endpointSnapshot()==endpoint;
}

