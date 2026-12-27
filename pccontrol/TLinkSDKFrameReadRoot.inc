// S3f typed SDK pixel read; include after native stores and snapshot helpers.
#include "../shared/jsruntime/TLinkJSFramePixels.h"
#include "../shared/jsruntime/TLinkJSFrameMatch.h"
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
// S3g: one bounded scan of the same native snapshot and same two compute gates.
template<class Read>static TLinkJSSDK::Frame::Code zx_sdkOwnedFrameScan(const TLinkNativeFrameCaptureRequest &owner,
    const TLinkJSSDK::Frame::NativeValue &expected,const TLinkJSSDK::Frame::Stop &stop,Read action){
    using namespace TLinkJSSDK::Frame;
    if(!stop)return Code::Cancelled;
    Code code=stop();if(code!=Code::OK)return code;
    TLinkColorRequest work(TLinkCurrentNativeBudget(),TLinkNativeNowNs(),MaxFindSamples);if(!work.admitted())return Code::Busy;
    TLinkImageWork imageWork(gImageCompute);if(!imageWork)return Code::Busy;
    ZXFrameRef snapshot;code=zx_sdkOwnedFrame(owner,expected,snapshot,stop);if(code!=Code::OK)return code;
    code=action(snapshot,work);if(code!=Code::OK)return code;
    ZXFrameRef current;code=zx_sdkOwnedFrame(owner,expected,current,stop);if(code!=Code::OK)return code;
    if(snapshot!=current)return Code::ContextChanged;
    return zx_sdkOwnedFrameFinal(expected,snapshot);
}
TLinkJSSDK::Frame::Code findSDKOwnedRootFrameColor(const TLinkNativeFrameCaptureRequest &owner,
    const TLinkJSSDK::Frame::NativeValue &expected,const TLinkJSSDK::Frame::FindPlan &plan,
    TLinkJSSDK::Frame::Match &result,const TLinkJSSDK::Frame::Stop &stop){
    using namespace TLinkJSSDK::Frame;
    if(!validFindPlan(expected,plan))return Code::InvalidArgument;
    Match pending;const auto code=zx_sdkOwnedFrameScan(owner,expected,stop,[&](const ZXFrameRef &frame,TLinkColorRequest &work){
        return findPixels(expected,frame->bgra.data(),frame->bytesPerRow,frame->bgra.size(),plan,pending,stop,&work);
    });
    if(code==Code::OK){result=pending;}
    return code;
}
TLinkJSSDK::Frame::Code testSDKOwnedRootFrameColors(const TLinkNativeFrameCaptureRequest &owner,
    const TLinkJSSDK::Frame::NativeValue &expected,const TLinkJSSDK::Frame::ColorsPlan &plan,bool &result,const TLinkJSSDK::Frame::Stop &stop){
    using namespace TLinkJSSDK::Frame;
    if(!validColorsPlan(expected,plan))return Code::InvalidArgument;
    bool pending=false;const auto code=zx_sdkOwnedFrameScan(owner,expected,stop,[&](const ZXFrameRef &frame,TLinkColorRequest &work){
        return testPixels(expected,frame->bgra.data(),frame->bytesPerRow,frame->bgra.size(),plan,pending,stop,&work);
    });
    if(code==Code::OK){result=pending;}
    return code;
}
TLinkJSSDK::Frame::Code findSDKOwnedRootFrameMultiColor(const TLinkNativeFrameCaptureRequest &owner,
    const TLinkJSSDK::Frame::NativeValue &expected,const TLinkJSSDK::Frame::MultiPlan &plan,
    TLinkJSSDK::Frame::MultiMatch &result,const TLinkJSSDK::Frame::Stop &stop){
    using namespace TLinkJSSDK::Frame;
    if(!validMultiPlan(expected,plan))return Code::InvalidArgument;
    MultiMatch pending;const auto code=zx_sdkOwnedFrameScan(owner,expected,stop,[&](const ZXFrameRef &frame,TLinkColorRequest &work){
        return multiPixels(expected,frame->bgra.data(),frame->bytesPerRow,frame->bgra.size(),plan,pending,stop,&work);
    });
    if(code==Code::OK){result=pending;}
    return code;
}

// S3k: direct RGB match of the exact stored frame and already-decoded image.
TLinkJSSDK::Frame::Code matchSDKOwnedRootFrameImage(const TLinkNativeFrameCaptureRequest &owner,
    const TLinkJSSDK::Frame::NativeValue &expected,const TLinkJSSDK::Image::Payload &image,
    const TLinkJSSDK::Frame::ImagePlan &plan,TLinkJSSDK::Frame::ImageMatch &out,const TLinkJSSDK::Frame::Stop &stop){
    using namespace TLinkJSSDK::Frame;
    if(!validImagePlan(expected,image,plan))return Code::InvalidArgument;
    if(!stop)return Code::Cancelled;
    Code code=stop();if(code!=Code::OK)return code;
    TLinkImageWork work(gImageCompute);if(!work)return Code::Busy;
    ZXFrameRef frame;code=zx_sdkOwnedFrame(owner,expected,frame,stop);if(code!=Code::OK)return code;
    ImageMatch pending;code=matchPixels(expected,frame->bgra.data(),frame->bytesPerRow,frame->bgra.size(),image,plan,pending,stop);
    if(code!=Code::OK)return code;
    ZXFrameRef current;code=zx_sdkOwnedFrame(owner,expected,current,stop);if(code!=Code::OK)return code;
    if(current!=frame)return Code::ContextChanged;
    code=zx_sdkOwnedFrameFinal(expected,frame);if(code==Code::OK)out=pending;
    return code;
}
