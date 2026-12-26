// Root native SDK capture via existing typed storage. No task wire or unscoped release.
#include "../../shared/jsruntime/TLinkJSFrameCore.h"
#include "../../shared/TLinkNativeFrameCapture.h"
#include "../../shared/TLinkNativeFrameRelease.h"
#include "../../shared/TLinkNativeBudget.h"
// Image.h undefines Objective-C YES/NO for OpenCV; keep this seam typed.
extern bool captureStoredFrame(const TLinkNativeFrameCaptureRequest &,uint32_t &,TLinkNativeFrameCaptureValue &,NSError **);
extern size_t releaseStoredFrames(const TLinkNativeFrameReleaseRequest &);
static TLinkJSSDK::Frame::Code TLinkSDKRootFrameAuthority(){
    using TLinkJSSDK::Frame::Code;
    @try{
        NSString *denial=nil;
        return TLinkRootfullLicenseTaskAllowed(19,&denial)&&TLinkRootfullLicenseTaskAllowed(66,&denial)?Code::OK:Code::LicenseRequired;
    }@catch(__unused NSException *exception){return Code::BackendUnavailable;}
}
static TLinkJSSDK::Frame::DriverPtr TLinkSDKRootFrameDriver(const std::string &run){
    using namespace TLinkJSSDK::Frame;
    if(run.empty()||run.size()>96)return {};
    // RuntimeCore's per-run UUID is native-only, not an owner selected by a script.
    TLinkNativeFrameCaptureRequest owner;owner.sessionId=run;owner.runId=run;owner.runtime="sdk-v2-rootnative";
    auto driver=std::make_shared<Driver>();driver->platform=Platform::Rootfull;
    driver->authorize=TLinkSDKRootFrameAuthority;
    driver->capture=[owner](uint32_t ttl,NativeValue &out,const Stop &stop)->Code{
        @try{try{
            Code code=stop();if(code!=Code::OK)return code;
            code=TLinkSDKRootFrameAuthority();if(code!=Code::OK)return code;
            if([Screen isKeeping])return Code::ContextChanged;
            auto request=owner;request.gray=false;request.bgra=true;request.ttlMs=ttl;
            TLinkNativeFrameCaptureValue value;NSError *error=nil;
            const bool ok=captureStoredFrame(request,out.id,value,&error);
            code=stop();if(code!=Code::OK)return code;
            code=TLinkSDKRootFrameAuthority();if(code!=Code::OK)return code;
            if([Screen isKeeping])return Code::ContextChanged;
            if(!ok||out.id!=value.id||!value.hasBGRA)return Code::BackendUnavailable;
            out.width=value.width;out.height=value.height;out.format=Format::BGRA;return Code::OK;
        }catch(...){return Code::BackendUnavailable;}}
        @catch(__unused NSException *exception){return Code::BackendUnavailable;}
    };
    driver->release=[owner](uint32_t frameId)->int{
        if(!frameId)return -1;
        @try{try{
            auto cleanup=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(2),512,true);
            TLinkNativeBudgetScope scope(cleanup);
            TLinkNativeFrameReleaseRequest request;request.frameId=frameId;request.scoped=true;
            request.sessionId=owner.sessionId;request.runId=owner.runId;request.runtime=owner.runtime;
            return releaseStoredFrames(request)?1:0;
        }catch(...){return -1;}}
        @catch(__unused NSException *exception){return -1;}
    };
    return driver;
}
__attribute__((constructor)) static void TLinkRegisterSDKRootFrame(){
    using namespace TLinkJSSDK::Frame;
    Endpoint endpoint;endpoint.platform=Platform::Rootfull;endpoint.authorize=TLinkSDKRootFrameAuthority;
    endpoint.makeRun=TLinkSDKRootFrameDriver;installEndpoint(std::move(endpoint));
}
