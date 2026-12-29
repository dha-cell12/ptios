// P5a typed SDK native toast endpoint; no raw task or helper bridge.
#include "../../shared/jsruntime/TLinkJSFeedbackCore.h"
extern TLinkJSSDK::Feedback::DispatchResult TLinkPresentSDKRootToast(
    const TLinkJSSDK::Feedback::Owner &,const TLinkJSSDK::Feedback::Plan &,const TLinkJSSDK::Feedback::Stop &);
static TLinkJSSDK::Feedback::Code TLinkSDKRootToastAuthority(){
    using namespace TLinkJSSDK::Feedback;
    @try{
        NSString *denial=nil;
        return TLinkRootfullLicenseTaskAllowed(19,&denial)&&TLinkRootfullLicenseTaskAllowed(22,&denial)?Code::OK:Code::LicenseRequired;
    }@catch(__unused NSException *exception){return Code::BackendUnavailable;}
}
__attribute__((constructor)) static void TLinkRegisterSDKToastRoot(){
    using namespace TLinkJSSDK::Feedback;
    Endpoint endpoint;endpoint.platform=Platform::Rootfull;
    endpoint.support=[]{return Code::OK;};endpoint.authorize=TLinkSDKRootToastAuthority;
    endpoint.enqueue=[](const Owner &owner,const Plan &plan,const Stop &stop)->DispatchResult{
        if(!stop)return {Code::Cancelled,false};
        return TLinkPresentSDKRootToast(owner,plan,[stop]{
            const Code status=stop();return status==Code::OK?TLinkSDKRootToastAuthority():status;
        });
    };
    installEndpoint(std::move(endpoint));
}
