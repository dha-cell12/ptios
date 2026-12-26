// S3f typed SDK pixel read; include after native stores and snapshot helpers.
#include "../shared/jsruntime/TLinkJSFramePixels.h"
#include "../shared/TLinkNativeFrameCapture.h"
static TLinkJSSDK::Frame::Code zx_sdkOwnedFrame(const TLinkNativeFrameCaptureRequest &owner,
    const TLinkJSSDK::Frame::NativeValue &expected,ZXFrameRef &snapshot,const TLinkJSSDK::Frame::Stop &stop){
    using namespace TLinkJSSDK::Frame;
    if(!stop)return Code::Cancelled;
    Code code=stop();if(code!=Code::OK)return code;
    if(owner.sessionId.empty()||owner.runId.empty()||owner.runtime!="sdk-v2-rootnative"||!valid(expected)||expected.format!=Format::BGRA)return Code::OwnerMismatch;
    auto frame=zx_snapshotFrame(expected.id);
    code=stop();if(code!=Code::OK)return code;
    if(!frame)return Code::Expired;
    if(frame->frameId!=expected.id||frame->ownerSessionId!=owner.sessionId||
        frame->ownerRunId!=owner.runId||frame->ownerRuntime!=owner.runtime)return Code::OwnerMismatch;
    if(frame->width!=expected.width||frame->height!=expected.height)return Code::ContextChanged;
    const uint64_t now=zx_nowMs();if(now<frame->createdAtMs||now>=frame->expiresAtMs)return Code::Expired;
    if(!frame->hasBGRA||!colorGeometry(expected,frame->bytesPerRow,frame->bgra.size()))return Code::BackendUnavailable;
    snapshot=std::move(frame);return Code::OK;
}
static TLinkJSSDK::Frame::Code zx_sdkOwnedFrameFinal(const TLinkJSSDK::Frame::NativeValue &expected,const ZXFrameRef &snapshot){
    using namespace TLinkJSSDK::Frame;
    // Last admission is the live map, not a callback on an owning historical snapshot.
    const auto current=zx_snapshotFrame(expected.id);const auto code=nativeBudgetStop();if(code!=Code::OK)return code;
    if(!current)return Code::Expired;
    if(current!=snapshot)return Code::ContextChanged;
    const uint64_t now=zx_nowMs();return now<current->createdAtMs||now>=current->expiresAtMs?Code::Expired:Code::OK;
}
TLinkJSSDK::Frame::Code validateSDKOwnedRootFrame(const TLinkNativeFrameCaptureRequest &owner,
    const TLinkJSSDK::Frame::NativeValue &expected,const TLinkJSSDK::Frame::Stop &stop){
    using namespace TLinkJSSDK::Frame;
    ZXFrameRef snapshot;Code code=zx_sdkOwnedFrame(owner,expected,snapshot,stop);if(code!=Code::OK)return code;
    code=stop();return code==Code::OK?zx_sdkOwnedFrameFinal(expected,snapshot):code;
}
TLinkJSSDK::Frame::Code readSDKOwnedRootFramePixels(const TLinkNativeFrameCaptureRequest &owner,
    const TLinkJSSDK::Frame::NativeValue &expected,const std::vector<TLinkJSSDK::Frame::Point> &points,
    std::vector<TLinkJSSDK::Frame::Color> &colors,const TLinkJSSDK::Frame::Stop &stop){
    using namespace TLinkJSSDK::Frame;
    if(!validPoints(expected,points))return Code::InvalidArgument;
    TLinkColorRequest work(TLinkCurrentNativeBudget());if(!work.admitted())return Code::Busy;
    TLinkImageWork imageWork(gImageCompute);if(!imageWork)return Code::Busy;
    ZXFrameRef snapshot;Code code=zx_sdkOwnedFrame(owner,expected,snapshot,stop);if(code!=Code::OK)return code;
    std::vector<Color> pending;code=readPixels(expected,snapshot->bgra.data(),snapshot->bytesPerRow,snapshot->bgra.size(),points,pending,stop,&work);
    if(code!=Code::OK)return code;
    ZXFrameRef current;code=zx_sdkOwnedFrame(owner,expected,current,stop);if(code!=Code::OK)return code;
    if(snapshot!=current)return Code::ContextChanged; // Do not publish a retired/replaced snapshot's pixels.
    code=zx_sdkOwnedFrameFinal(expected,snapshot);if(code!=Code::OK)return code;
    colors.swap(pending);return Code::OK;
}
