// P5a typed SDK native toast endpoint; no raw task or helper bridge.
#include "../../shared/jsruntime/TLinkJSFeedbackCore.h"
extern TLinkJSSDK::Feedback::DispatchResult TLinkPresentSDKRootToast(
    const TLinkJSSDK::Feedback::Owner &,const TLinkJSSDK::Feedback::Plan &,const TLinkJSSDK::Feedback::Stop &);
static TLinkJSSDK::Feedback::Code TLinkSDKRootToastAuthority(){
    namespace ToastSDK=TLinkJSSDK::Feedback;
    @try{
        NSString *denial=nil;
        return TLinkRootfullLicenseTaskAllowed(19,&denial)&&TLinkRootfullLicenseTaskAllowed(22,&denial)?ToastSDK::Code::OK:ToastSDK::Code::LicenseRequired;
    }@catch(__unused NSException *exception){return ToastSDK::Code::BackendUnavailable;}
}
__attribute__((constructor)) static void TLinkRegisterSDKToastRoot(){
    namespace ToastSDK=TLinkJSSDK::Feedback;
    ToastSDK::Endpoint endpoint;endpoint.platform=ToastSDK::Platform::Rootfull;
    endpoint.support=[]{return ToastSDK::Code::OK;};endpoint.authorize=TLinkSDKRootToastAuthority;
    endpoint.enqueue=[](const ToastSDK::Owner &owner,const ToastSDK::Plan &plan,const ToastSDK::Stop &stop)->ToastSDK::DispatchResult{
        if(!stop)return {ToastSDK::Code::Cancelled,false};
        return TLinkPresentSDKRootToast(owner,plan,[stop]{
            const ToastSDK::Code status=stop();return status==ToastSDK::Code::OK?TLinkSDKRootToastAuthority():status;
        });
    };
    ToastSDK::installEndpoint(std::move(endpoint));
}
