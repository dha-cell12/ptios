// S3f typed SDK pixel read; include after native stores and snapshot helpers.
#include "../shared/jsruntime/TLinkJSFramePixels.h"
#include "../shared/jsruntime/TLinkJSFrameMatch.h"
#include "../shared/jsruntime/TLinkJSFrameScreenshotDarwin.h"
#include "../shared/TLinkNativeFrameCapture.h"
#include "../shared/TLinkScreenGeometry.h"
#include "TesseractOCRTask.h"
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

// SDK frame OCR: caller-owned frame identity, one existing grayscale ROI copy,
// existing serialized engine. Never carry a caller-thread SDK Stop into OCR queue.
TLinkJSSDK::Frame::Code ocrSDKOwnedRootFrame(const TLinkNativeFrameCaptureRequest &owner,
    const TLinkJSSDK::Frame::NativeValue &expected,const TLinkJSSDK::Frame::OCRPlan &plan,
    TLinkJSSDK::Frame::OCRValue &out,const TLinkJSSDK::Frame::Stop &stop){
    using namespace TLinkJSSDK::Frame;
    if(!validOCRPlan(expected,plan))return Code::InvalidArgument;
    if(!stop)return Code::Cancelled;
    Code code=stop();if(code!=Code::OK)return code;
    if(!TLinkSDKFrameOCRAvailable())return Code::Unsupported;
    ZXFrameRef frame;code=zx_sdkOwnedFrame(owner,expected,frame,stop);if(code!=Code::OK)return code;
    static_assert(MaxOCRTextBytes==kTLinkSDKFrameOCRMaxTextBytes,"SDK OCR output cap mismatch");
    TLinkOCRImagePlan memoryPlan;
    if(!TLinkOCRPlanImage(uint64_t(plan.region.width),uint64_t(plan.region.height),plan.scaleUp,true,memoryPlan))return Code::InvalidArgument;
    // Visible ROI/scaled/provider grayscale allocations are charged for the entire native call.
    // The existing bounded engine admission still accounts opaque traineddata/engine work.
    auto charge=zx_reservePayload(TLinkImageKind::Image,size_t(memoryPlan.visibleBytes));if(!charge)return Code::Busy;
    TLinkNativeFrameOCRRequest request;request.frameId=expected.id;request.x=plan.region.x;request.y=plan.region.y;
    request.width=plan.region.width;request.height=plan.region.height;request.coord=@"pixel";request.maxAgeMs=5000;
    request.psm=plan.psm;request.oem=1;request.scaleUp=plan.scaleUp;request.thresholdMode=plan.thresholdMode;
    request.lang=[[NSString alloc] initWithBytes:plan.language.data() length:plan.language.size() encoding:NSUTF8StringEncoding];
    request.whitelist=[[NSString alloc] initWithBytes:plan.whitelist.data() length:plan.whitelist.size() encoding:NSUTF8StringEncoding];
    if(!request.lang||!request.whitelist)return Code::InvalidArgument;
    Code copyCode=Code::OK;
    const TLinkSDKFrameOCRCopy copy=[&](cv::Mat &gray,uint64_t *age,NSError **error){
        // Same steady budget is propagated by TLinkNativeDispatchSync. Owner tuple
        // and native frame maps are safe to rejoin on that worker; script Run is not.
        const Stop workerStop=[] {return nativeBudgetStop();};
        ZXFrameRef current;copyCode=zx_sdkOwnedFrame(owner,expected,current,workerStop);
        if(copyCode!=Code::OK)return false;
        if(current!=frame){copyCode=Code::ContextChanged;return false;}
        const bool copied=zx_copyFrameGrayRegionForOCR(expected.id,request.x,request.y,request.width,request.height,
            request.coord,request.maxAgeMs,gray,age,error,request.scaleUp);
        copyCode=zx_sdkOwnedFrameFinal(expected,frame);
        if(copyCode!=Code::OK)return false;
        if(!copied){
            // Existing copier emits this exact busy failure; no legacy reply parsing.
            copyCode=error&&[(*error).localizedDescription isEqual:@"1;;image_compute_busy\r\n"]?Code::Busy:Code::BackendUnavailable;
            return false;
        }
        if(gray.empty()||gray.cols!=request.width||gray.rows!=request.height){copyCode=Code::BackendUnavailable;return false;}
        return true;
    };
    TLinkNativeFrameOCRValue value;NSError *error=nil;
    const bool ready=recognizeSDKFrameWithTesseract(request,copy,value,&error);
    code=stop();if(code!=Code::OK)return code;
    code=zx_sdkOwnedFrameFinal(expected,frame);if(code!=Code::OK)return code;
    if(copyCode!=Code::OK)return copyCode;
    if(!ready){
        NSString *kind=error.userInfo[@"tlinkOCRErrorCode"];
        if([kind isEqual:@"ocr_busy"])return Code::Busy;
        if([kind isEqual:@"disabled"])return Code::Unsupported;
        if([kind isEqual:@"ocr_output_limit"])return Code::OutputLimit;
        if([kind isEqual:@"ocr_cancelled_or_timed_out"])return Code::Timeout;
        if([kind isEqual:@"ocr_model_missing"])return Code::OCRModelMissing;
        if([kind isEqual:@"ocr_model_corrupt"])return Code::OCRModelCorrupt;
        if([kind isEqual:@"ocr_language_unsupported"])return Code::OCRLanguageUnsupported;
        if([kind isEqual:@"engine_init_failed"])return Code::OCREngineInitFailed;
        return Code::BackendUnavailable;
    }
    NSData *text=[value.text dataUsingEncoding:NSUTF8StringEncoding allowLossyConversion:false];
    if(!text)return Code::BackendUnavailable;
    if(text.length>MaxOCRTextBytes)return Code::OutputLimit;
    OCRValue pending;if(text.length)pending.text.assign(static_cast<const char *>(text.bytes),text.length);
    pending.confidence=value.confidence;
    if(!validOCRValue(pending))return Code::BackendUnavailable;
    code=stop();if(code!=Code::OK)return code;
    code=zx_sdkOwnedFrameFinal(expected,frame);if(code==Code::OK)out=std::move(pending);return code;
}

// S3p: native stored-frame screenshot encoding; no capture, album, path or RAW task.
TLinkJSSDK::Frame::Code encodeSDKOwnedRootFrameScreenshot(const TLinkNativeFrameCaptureRequest &owner,
    const TLinkJSSDK::Frame::NativeValue &expected,const TLinkJSSDK::Frame::ScreenshotPlan &plan,
    TLinkJSSDK::Frame::ScreenshotValue &out,const TLinkJSSDK::Frame::Stop &stop){
    using namespace TLinkJSSDK::Frame;
    if(!stop)return Code::Cancelled;
    Code code=stop();if(code!=Code::OK)return code;
    const size_t workBytes=screenshotWorkBytes(expected,plan);if(!workBytes)return Code::InvalidArgument;
    TLinkImageWork work(gImageCompute);if(!work)return Code::Busy;
    ZXFrameRef snapshot;code=zx_sdkOwnedFrame(owner,expected,snapshot,stop);if(code!=Code::OK)return code;
    auto charge=zx_reservePayload(TLinkImageKind::Image,workBytes);if(!charge)return Code::Busy;
    ScreenshotValue pending;
    code=encodeScreenshotPixels(expected,snapshot->bgra.data(),snapshot->bytesPerRow,snapshot->bgra.size(),plan,
        std::move(charge),pending,stop);if(code!=Code::OK)return code;
    ZXFrameRef current;code=zx_sdkOwnedFrame(owner,expected,current,stop);if(code!=Code::OK)return code;
    if(current!=snapshot)return Code::ContextChanged;
    code=zx_sdkOwnedFrameFinal(expected,snapshot);
    if(code==Code::OK){out=std::move(pending);}
    return code;
}

// S3q: return only the immutable G1 snapshot already carried by the owned frame.
// No live screen observation, pixel copy, image-compute admission or recapture.
TLinkJSSDK::Frame::Code describeSDKOwnedRootFrameGeometry(const TLinkNativeFrameCaptureRequest &owner,
    const TLinkJSSDK::Frame::NativeValue &expected,TLinkScreenGeometry::Snapshot &out,const TLinkJSSDK::Frame::Stop &stop){
    using namespace TLinkJSSDK::Frame;
    if(!stop)return Code::Cancelled;
    Code code=stop();if(code!=Code::OK)return code;
    if(owner.sessionId.empty()||owner.runId.empty()||owner.runtime!="sdk-v2-rootnative"||!valid(expected)||expected.format!=Format::BGRA)return Code::OwnerMismatch;
    auto snapshot=zx_snapshotFrame(expected.id);
    code=stop();if(code!=Code::OK)return code;
    if(!snapshot)return Code::Expired;
    if(snapshot->frameId!=expected.id||snapshot->ownerSessionId!=owner.sessionId||
        snapshot->ownerRunId!=owner.runId||snapshot->ownerRuntime!=owner.runtime)return Code::OwnerMismatch;
    if(snapshot->width!=expected.width||snapshot->height!=expected.height)return Code::ContextChanged;
    const uint64_t now=zx_nowMs();if(now<snapshot->createdAtMs||now>=snapshot->expiresAtMs)return Code::Expired;
    // Metadata is not subject to the separate 8Mi-pixel color scan budget.
    const auto geometry=snapshot->geometry;
    if(!geometry.captured||!TLinkScreenGeometry::validPixels(geometry.pixels)||
        geometry.pixels.width!=double(expected.width)||geometry.pixels.height!=double(expected.height))return Code::BackendUnavailable;
    code=stop();if(code!=Code::OK)return code;
    code=zx_sdkOwnedFrameFinal(expected,snapshot);
    if(code==Code::OK){out=geometry;}
    return code;
}
