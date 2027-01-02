// A2b2: pinned caller/run/generation, independent of globally active sessions.
#include "../../shared/jsruntime/TLinkJSAppDarwin.h"
#include "../../shared/jsruntime/TLinkJSAppCachedAuthority.h"
#if TARGET_OS_IPHONE
#include "../../shared/jsruntime/TLinkJSAppCachedAuthority.inc"
#endif
#include "../../shared/jsruntime/TLinkJSDeviceDarwin.h"
// BEGIN SDK v2 TrollStore app observation registration.
// S2f callback registration is process-local and has no discovery side effects.
__attribute__((constructor)) static void TLinkRegisterSDKAppRunningTroll(){
    using namespace TLinkJSSDK::App;
    registerDarwinEndpoint(Platform::TrollStore,[]{
        NSString *error=nil;return TLinkLicenseFeatureAllowed(@"automation",&error)?Code::OK:Code::LicenseRequired;
    },[]{
        NSString *error=nil;return TLinkLicenseFeatureAllowed(@"automation",&error)?Code::OK:Code::LicenseRequired;
    },[]{
        NSString *error=nil;return TLinkLicenseFeatureAllowed(@"automation",&error)?Code::OK:Code::LicenseRequired;
    },[]{
        NSString *error=nil;return TLinkLicenseFeatureAllowed(@"automation",&error)?Code::OK:Code::LicenseRequired;
    },[]{
        NSString *error=nil;return TLinkLicenseFeatureAllowed(@"automation",&error)?Code::OK:Code::LicenseRequired;
    },[](TLinkJSSDK::Operation operation){
        if(!liveObservation(operation))return Code::Unsupported;
        return TLinkLicenseCachedAutomationAllowed()?Code::OK:Code::LicenseRequired;
    });
    TLinkJSSDK::Device::registerDarwinEndpoint(Platform::TrollStore,[]{
        NSString *error=nil;return TLinkLicenseFeatureAllowed(@"automation",&error)?Code::OK:Code::LicenseRequired;
    });
}
// END SDK v2 TrollStore app observation registration.
#if TARGET_OS_IPHONE
#include "../../shared/jsruntime/TLinkJSUIForegroundDarwin.h"
__attribute__((constructor)) static void TLinkRegisterSDKUITroll(){
    using namespace TLinkJSSDK;
    UIBatch::Foreground::install("trollstore",[](Operation op){
        if(!UIBatch::operation(op)||op==Operation::UITap)return UIReady::Code::Unsupported;
        if(TLinkLicenseCachedAutomationAllowed())return UIReady::Code::OK;
        NSString *denial=nil;
        return TLinkLicenseFeatureAllowed(@"automation",&denial)?UIReady::Code::OK:UIReady::Code::PermissionDenied;
    });
}
#endif

static NSDictionary *TLinkScriptAppQuery(TLinkScriptSession *session,NSString *boundSession,NSInteger boundRun,uint64_t boundGeneration,NSDictionary *request){
    @try{try{
        auto parent=TLinkCurrentNativeBudget();
        if(!parent)parent=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(0.5),32768);
        TLinkNativeBudgetScope scope(parent);
        if(!session||![boundSession isKindOfClass:NSString.class]||!boundSession.length||boundSession.length>96)return TLinkAppQueryFailure(@"app_query_cancelled");
        @synchronized(session){if(![session.sessionId isEqual:boundSession])return TLinkAppQueryFailure(@"app_query_cancelled");}
        TLinkFrameRequestOwner owner(session);
        if(!boundGeneration||owner.run!=boundRun||owner.generation!=boundGeneration)return TLinkAppQueryFailure(@"app_query_cancelled");
        // Keep native deadline/output reasons distinct from actor cancellation.
        return TLinkInvokeAppQuery(request,parent,[&]{
            if(parent->reason()!=TLinkNativeStop::None)return false;
            @synchronized(session){if(![session.sessionId isEqual:boundSession])return true;}
            return owner.stopped();
        },[]{
            NSString *error=nil;return TLinkLicenseFeatureAllowed(@"automation",&error)!=NO;
        });
    }catch(...){return TLinkAppQueryFailure(@"app_query_failed");}}@catch(NSException *exception){(void)exception;return TLinkAppQueryFailure(@"app_query_failed");}
}
