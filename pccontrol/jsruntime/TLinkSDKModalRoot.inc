// SDK v2 owned native modal; intentionally separate from legacy task12/42/43.
#include "../../shared/jsruntime/TLinkJSModalCore.h"
extern TLinkJSSDK::Modal::Response TLinkPresentSDKRootModal(
    const TLinkJSSDK::Modal::Owner &,const TLinkJSSDK::Modal::Plan &,const TLinkJSSDK::Modal::Stop &);
static TLinkJSSDK::Modal::Code TLinkSDKRootModalAuthority(TLinkJSSDK::Modal::Kind kind){
    namespace ModalSDK=TLinkJSSDK::Modal;
    @try{
        NSString *denial=nil;const int task=kind==ModalSDK::Kind::Alert?12:42;
        return TLinkRootfullLicenseTaskAllowed(19,&denial)&&TLinkRootfullLicenseTaskAllowed(task,&denial)?ModalSDK::Code::OK:ModalSDK::Code::LicenseRequired;
    }@catch(__unused NSException *exception){return ModalSDK::Code::BackendUnavailable;}
}
__attribute__((constructor)) static void TLinkRegisterSDKModalRoot(){
    namespace ModalSDK=TLinkJSSDK::Modal;
    for(const ModalSDK::Kind kind:{ModalSDK::Kind::Alert,ModalSDK::Kind::Dialog}){
        ModalSDK::Endpoint endpoint;endpoint.platform=ModalSDK::Platform::Rootfull;
        endpoint.support=[]{return ModalSDK::Code::OK;};endpoint.authorize=[kind]{return TLinkSDKRootModalAuthority(kind);};
        endpoint.present=[kind](const ModalSDK::Owner &owner,const ModalSDK::Plan &plan,const ModalSDK::Stop &stop)->ModalSDK::Response{
            if(!stop||plan.kind!=kind)return {ModalSDK::Code::InvalidArgument,false,ModalSDK::Decision::None,0,false};
            return TLinkPresentSDKRootModal(owner,plan,[stop,kind]{
                const ModalSDK::Code status=stop();return status==ModalSDK::Code::OK?TLinkSDKRootModalAuthority(kind):status;
            });
        };
        ModalSDK::installEndpoint(kind,std::move(endpoint));
    }
}
