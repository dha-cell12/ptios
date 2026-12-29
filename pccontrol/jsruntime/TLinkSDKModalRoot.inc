// SDK v2 owned native modal; intentionally separate from legacy task12/42/43.
#include "../../shared/jsruntime/TLinkJSModalCore.h"
extern TLinkJSSDK::Modal::Response TLinkPresentSDKRootModal(
    const TLinkJSSDK::Modal::Owner &,const TLinkJSSDK::Modal::Plan &,const TLinkJSSDK::Modal::Stop &);
static TLinkJSSDK::Modal::Code TLinkSDKRootModalAuthority(TLinkJSSDK::Modal::Kind kind){
    using namespace TLinkJSSDK::Modal;
    @try{
        NSString *denial=nil;const int task=kind==Kind::Alert?12:42;
        return TLinkRootfullLicenseTaskAllowed(19,&denial)&&TLinkRootfullLicenseTaskAllowed(task,&denial)?Code::OK:Code::LicenseRequired;
    }@catch(__unused NSException *exception){return Code::BackendUnavailable;}
}
__attribute__((constructor)) static void TLinkRegisterSDKModalRoot(){
    using namespace TLinkJSSDK::Modal;
    for(const Kind kind:{Kind::Alert,Kind::Dialog}){
        Endpoint endpoint;endpoint.platform=Platform::Rootfull;
        endpoint.support=[]{return Code::OK;};endpoint.authorize=[kind]{return TLinkSDKRootModalAuthority(kind);};
        endpoint.present=[kind](const Owner &owner,const Plan &plan,const Stop &stop)->Response{
            if(!stop||plan.kind!=kind)return {Code::InvalidArgument,false,Decision::None,0,false};
            return TLinkPresentSDKRootModal(owner,plan,[stop,kind]{
                const Code status=stop();return status==Code::OK?TLinkSDKRootModalAuthority(kind):status;
            });
        };
        installEndpoint(kind,std::move(endpoint));
    }
}
