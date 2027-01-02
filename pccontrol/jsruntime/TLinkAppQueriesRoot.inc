// A2b2 typed local-script entry. This does not register a raw task route.
#include "../../shared/jsruntime/TLinkJSAppDarwin.h"
#include "../../shared/jsruntime/TLinkJSAppCachedAuthority.h"
#if TARGET_OS_IPHONE
#include "../../shared/jsruntime/TLinkJSAppCachedAuthority.inc"
#include "../../shared/jsruntime/TLinkJSAppRootCachedAuthority.inc"
#endif
#include "../../shared/jsruntime/TLinkJSDeviceDarwin.h"
// BEGIN SDK v2 Root app observation registration.
// S2f registers callbacks only; construction performs no app/provider query.
__attribute__((constructor)) static void TLinkRegisterSDKAppRunningRoot(){
    using namespace TLinkJSSDK::App;
    registerDarwinEndpoint(Platform::Rootfull,[]{
        NSString *denial=nil;return TLinkRootfullLicenseTaskAllowed(25,&denial)?Code::OK:Code::LicenseRequired;
    },[]{
        NSString *denial=nil;return TLinkRootfullLicenseTaskAllowed(33,&denial)?Code::OK:Code::LicenseRequired;
    },[]{
        NSString *denial=nil;return TLinkRootfullLicenseTaskAllowed(32,&denial)?Code::OK:Code::LicenseRequired;
    },[]{
        NSString *denial=nil;return TLinkRootfullLicenseTaskAllowed(53,&denial)?Code::OK:Code::LicenseRequired;
    },[]{
        NSString *denial=nil;return TLinkRootfullLicenseTaskAllowed(34,&denial)?Code::OK:Code::LicenseRequired;
    },[](TLinkJSSDK::Operation operation){
        using Op=TLinkJSSDK::Operation;
        // Exact current task policy at every boundary; no generic privilege
        // or cold wait inside a 500/2000ms direct observation.
        const NSInteger task=operation==Op::AppRunning?25:operation==Op::AppInfo?33:
            operation==Op::AppState?32:operation==Op::AppList?53:0;
        return task&&TLinkRootfullLicenseCachedAutomationTaskAllowed(task)?Code::OK:Code::LicenseRequired;
    });
    TLinkJSSDK::Device::registerDarwinEndpoint(Platform::Rootfull,[]{
        NSString *denial=nil;return TLinkRootfullLicenseTaskAllowed(25,&denial)?Code::OK:Code::LicenseRequired;
    });
}
// END SDK v2 Root app observation registration.
#if TARGET_OS_IPHONE
#include "../../shared/jsruntime/TLinkJSUIForegroundDarwin.h"
__attribute__((constructor)) static void TLinkRegisterSDKUIRoot(){
    using namespace TLinkJSSDK;
    UIBatch::Foreground::install("rootfull",[](Operation op){
        // Candidate effect authority is the intersection of caller script,
        // AX selector/hit and existing touch task policy. The foreground
        // registration still denies UITap until independently qualified.
        if(op==Operation::UITap){
            for(NSInteger task:{19,79,80,62}){
                if(TLinkRootfullLicenseCachedAutomationTaskAllowed(task))continue;
                NSString *denial=nil;
                if(!TLinkRootfullLicenseTaskAllowed(task,&denial))return UIReady::Code::PermissionDenied;
            }
            return UIReady::Code::OK;
        }
        NSInteger task=op==Operation::UISnapshot?78:op==Operation::UIAt?80:
            op==Operation::UIFind||op==Operation::WaitElement||op==Operation::WaitElementGone?79:0;
        if(!task)return UIReady::Code::Unsupported;
        if(TLinkRootfullLicenseCachedAutomationTaskAllowed(task))return UIReady::Code::OK;
        NSString *denial=nil;
        return TLinkRootfullLicenseTaskAllowed(task,&denial)?UIReady::Code::OK:UIReady::Code::PermissionDenied;
    });
}

#include "TLinkSDKFrameRoot.inc"
#include "TLinkSDKToastRoot.inc"
#include "TLinkSDKModalRoot.inc"
#include "TLinkSDKAppOpenRoot.inc"
#include "TLinkSDKAppURLRoot.inc"
#endif
static NSDictionary *TLinkRootAppQuery(id<TLinkAppQueryActor> actor,NSString *boundRun,TLinkTaskExecutionContext *context,NSDictionary *request){
    @try{try{
        if(!actor||![actor respondsToSelector:@selector(running)]||![actor respondsToSelector:@selector(runId)]||
            ![actor respondsToSelector:@selector(isAborted)]||![boundRun isKindOfClass:NSString.class]||!boundRun.length||boundRun.length>96||
            !context||!context.cancellationToken)return TLinkAppQueryFailure(@"app_query_context_missing");
        NSString *run=[boundRun copy];__weak id<TLinkAppQueryActor> weakActor=actor;TLinkCancellationToken *token=context.cancellationToken;
        const std::function<bool()> stopped=[weakActor,run,token]{id<TLinkAppQueryActor> owner=weakActor;
            return !owner||![owner running]||[owner isAborted]||[token isCancelled]||![[owner runId] isEqual:run];};
        return TLinkInvokeAppQuery(request,TLinkTaskBudget(context),stopped,[]{
            NSString *denial=nil;return TLinkRootfullLicenseTaskAllowed(25,&denial)!=NO;
        });
    }catch(...){return TLinkAppQueryFailure(@"app_query_failed");}}@catch(NSException *exception){(void)exception;return TLinkAppQueryFailure(@"app_query_failed");}
}
