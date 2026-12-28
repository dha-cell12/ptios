#pragma once
#include "TLinkJSFrameCore.h"
#include "../TLinkScreenDescribe.h"

namespace TLinkJSSDK { namespace Frame {
constexpr size_t MaxDescribeBytes=64*1024,MinDescribeBytes=8192;
struct DescribePlan {
    uint32_t timeoutMs=3000,ocrTimeoutMs=1500;
    size_t outputBytes=MaxDescribeBytes;
    bool ocr=false;OCRPlan text;
    bool foreground=false;
};
inline bool validDescribePlan(const DescribePlan &plan){
    return plan.timeoutMs>=50&&plan.timeoutMs<=4000&&plan.ocrTimeoutMs>=25&&plan.ocrTimeoutMs<=3000&&
        plan.outputBytes>=MinDescribeBytes&&plan.outputBytes<=MaxDescribeBytes&&
        (plan.ocr?validOCRProbePlan(plan.text):plan.ocrTimeoutMs==1500);
}
inline bool validStoredGeometry(const NativeValue &frame,const TLinkScreenGeometry::Snapshot &value){
    using namespace TLinkScreenGeometry;
    if(!valid(frame)||!value.captured||!validPixels(value.pixels)||value.pixels.width!=frame.width||
        value.pixels.height!=frame.height||value.uiMappingVerified||value.captureOrientation!=Orientation::Unknown||
        (value.contextStable&&!value.sample.valid))return false;
    const auto &sample=value.sample;
    return !sample.valid||(validPixels(sample.nativePixels)&&validSize(sample.ui)&&validSize(sample.fixed)&&
        validScale(sample.scale)&&validScale(sample.nativeScale)&&sample.interfaceOrientation==Orientation::Unknown);
}
inline bool sameStoredGeometry(const TLinkScreenGeometry::Snapshot &a,const TLinkScreenGeometry::Snapshot &b){
    using namespace TLinkScreenGeometry;
    return a.captured==b.captured&&equal(a.pixels,b.pixels)&&a.generation==b.generation&&a.observedMs==b.observedMs&&
        a.contextStable==b.contextStable&&a.uiMappingVerified==b.uiMappingVerified&&a.captureOrientation==b.captureOrientation&&
        a.sample.valid==b.sample.valid&&(!a.sample.valid||equal(a.sample,b.sample));
}
struct DescribeForegroundEndpoint {
    Code code=Code::Unsupported;App::FrontmostSample sample;
    uint64_t startedMs=0,firstObservedMs=0,observedMs=0,completedMs=0;
};
enum class DescribeContextConsistency {Unknown,EndpointsEqual,Changed};
struct DescribeContext {
    DescribeForegroundEndpoint before,after;
    uint64_t captureStartedMs=0,captureCompletedMs=0;
    DescribeContextConsistency consistency=DescribeContextConsistency::Unknown;
};
inline DescribeForegroundEndpoint describeForegroundFailure(Code code){DescribeForegroundEndpoint out;out.code=code;return out;}
inline bool validDescribeForegroundEndpoint(const DescribeForegroundEndpoint &value){
    const auto &sample=value.sample;
    const bool direct=sample.source==App::FrontmostSource::RootSpringBoard||sample.source==App::FrontmostSource::TrollSBSCopy||
        sample.source==App::FrontmostSource::TrollSBSMainDisplay;
    return value.code==Code::OK&&direct&&(sample.observed?TLinkAppQueries::bundle(sample.bundleId):sample.bundleId.empty())&&
        value.startedMs<=value.firstObservedMs&&value.firstObservedMs<=value.observedMs&&value.observedMs<=value.completedMs&&value.completedMs<=MaxToken;
}
inline DescribeForegroundEndpoint describeForegroundFromResult(const App::Result &result){
    if(result.code!=Code::OK)return describeForegroundFailure(result.code);
    DescribeForegroundEndpoint value;value.code=Code::OK;value.sample=result.foreground.sample;
    value.startedMs=result.startedMs;value.firstObservedMs=result.foreground.firstMs;
    value.observedMs=result.foreground.lastMs;value.completedMs=result.completedMs;
    return validDescribeForegroundEndpoint(value)?value:describeForegroundFailure(Code::BackendUnavailable);
}
inline bool describeForegroundOptionalFailure(Code code){
    return code==Code::Busy||code==Code::Timeout||code==Code::BackendUnavailable||code==Code::OutputLimit||code==Code::Unsupported;
}
inline DescribeContextConsistency describeContextConsistency(const DescribeForegroundEndpoint &before,const DescribeForegroundEndpoint &after){
    if(!validDescribeForegroundEndpoint(before)||!validDescribeForegroundEndpoint(after)||!before.sample.observed||!after.sample.observed||
        before.sample.source!=after.sample.source)return DescribeContextConsistency::Unknown;
    return before.sample.bundleId==after.sample.bundleId?DescribeContextConsistency::EndpointsEqual:DescribeContextConsistency::Changed;
}
using DescribeForegroundRead=std::function<DescribeForegroundEndpoint(uint64_t token)>;
struct DescribeResult {
    Code code=Code::BackendUnavailable;NativeValue frame;
    TLinkScreenGeometry::Snapshot geometry;
    Code ocrCode=Code::Unsupported;OCRValue ocr;
    DescribeContext context;
    uint64_t startedMs=0, completedMs=0;
};
inline DescribeResult describeFailure(Code code){DescribeResult result;result.code=code;return result;}
inline bool describeOptionalFailure(Code code){
    return code==Code::Busy||code==Code::Timeout||code==Code::BackendUnavailable||code==Code::OutputLimit||
        code==Code::OCRModelMissing||code==Code::OCRModelCorrupt||code==Code::OCRLanguageUnsupported||code==Code::OCREngineInitFailed;
}
// Bounded observation of one private frame. Foreground context is opt-in and
// brackets exactly that capture through the typed app provider, never AX. D1 shares process admission.
template<class Capture,class ReadOCR>
inline DescribeResult describeObservation(Run &run,const DescribePlan &plan,const Stop &stop,Capture capture,ReadOCR readOCR,const TLinkScreenDescribe::Admission &admission,const Clock &clock=App::nowMs,
    const DescribeForegroundRead &readForeground={},const Stop &admitForeground={}){
    try{
        if(!stop)return describeFailure(Code::Cancelled);
        if(!clock||!validDescribePlan(plan))return describeFailure(Code::InvalidArgument);
        const auto started=clock();if(started>MaxToken)return describeFailure(Code::BackendUnavailable);
        if(!admission)return describeFailure(Code::Busy);
        if(plan.foreground&&(!readForeground||!admitForeground))return describeFailure(Code::Unsupported);
        const auto contextAuthority=[&]{
            if(!plan.foreground)return Code::OK;
            Code state=stop();if(state!=Code::OK)return state;
            state=admitForeground();return state==Code::OK?stop():state;
        };
        Code code=run.admitDescribe(stop);if(code!=Code::OK)return describeFailure(code);
        if(plan.ocr){code=run.admitOCRProbe(plan.text,stop);if(code!=Code::OK)return describeFailure(code);}
        DescribeResult result;uint64_t contextCheckpoint=started;
        if(plan.foreground){
            code=contextAuthority();if(code!=Code::OK)return describeFailure(code);
            auto before=readForeground(0);
            code=run.admitDescribe(stop);if(code!=Code::OK)return describeFailure(code);
            code=contextAuthority();if(code!=Code::OK)return describeFailure(code);
            if(plan.ocr){code=run.admitOCRProbe(plan.text,stop);if(code!=Code::OK)return describeFailure(code);}
            if(before.code==Code::OK){
                if(!validDescribeForegroundEndpoint(before)||before.startedMs<started)return describeFailure(Code::BackendUnavailable);
            }else{
                if(!describeForegroundOptionalFailure(before.code))return describeFailure(before.code);
                before=describeForegroundFailure(before.code);
            }
            result.context.before=std::move(before);
            result.context.captureStartedMs=clock();
            if(result.context.captureStartedMs<started||result.context.captureStartedMs>MaxToken||
                (result.context.before.code==Code::OK&&result.context.before.completedMs>result.context.captureStartedMs))return describeFailure(Code::BackendUnavailable);
            if(result.context.captureStartedMs-started>=plan.timeoutMs)return describeFailure(Code::Timeout);
        }
        const auto frame=capture();if(frame.code!=Code::OK)return describeFailure(frame.code);
        if(!frame.token)return describeFailure(Code::BackendUnavailable);
        struct Guard{
            Run &run;uint64_t token;bool cleaned=false;
            ~Guard(){if(!cleaned)run.close(token);}
            CloseResult close(){const auto result=run.close(token);cleaned=result.code==Code::OK;return result;}
        } guard{run,frame.token,false};
        if(plan.foreground){
            // The exact frame guard exists before a possibly throwing clock/callback.
            result.context.captureCompletedMs=clock();
            if(result.context.captureCompletedMs<result.context.captureStartedMs||result.context.captureCompletedMs>MaxToken)return describeFailure(Code::BackendUnavailable);
            if(result.context.captureCompletedMs-started>=plan.timeoutMs)return describeFailure(Code::Timeout);
        }
        result.frame=frame.value;
        code=run.storedGeometry(frame.token,result.geometry,stop,clock);
        if(code!=Code::OK)return describeFailure(code);
        if(!validStoredGeometry(result.frame,result.geometry))return describeFailure(Code::BackendUnavailable);
        if(plan.foreground){
            code=run.admitDescribe(stop);if(code!=Code::OK)return describeFailure(code);
            code=contextAuthority();if(code!=Code::OK)return describeFailure(code);
            auto after=readForeground(frame.token);
            code=run.admitDescribe(stop);if(code!=Code::OK)return describeFailure(code);
            code=contextAuthority();if(code!=Code::OK)return describeFailure(code);
            if(after.code==Code::OK){
                if(!validDescribeForegroundEndpoint(after)||after.startedMs<result.context.captureCompletedMs)return describeFailure(Code::BackendUnavailable);
            }else{
                if(!describeForegroundOptionalFailure(after.code))return describeFailure(after.code);
                after=describeForegroundFailure(after.code);
            }
            result.context.after=std::move(after);
            const auto afterReturned=clock();
            if(afterReturned<result.context.captureCompletedMs||afterReturned>MaxToken||
                (result.context.after.code==Code::OK&&result.context.after.completedMs>afterReturned))return describeFailure(Code::BackendUnavailable);
            if(afterReturned-started>=plan.timeoutMs)return describeFailure(Code::Timeout);
            contextCheckpoint=afterReturned;
            result.context.consistency=describeContextConsistency(result.context.before,result.context.after);
        }
        if(plan.ocr){
            if(!validOCRPlan(frame.value,plan.text))return describeFailure(Code::InvalidArgument);
            auto ocr=readOCR(frame.token);
            code=run.admitDescribe(stop);if(code!=Code::OK)return describeFailure(code);
            code=run.admitOCRProbe(plan.text,stop);if(code!=Code::OK)return describeFailure(code);
            result.ocrCode=ocr.code;
            if(ocr.code==Code::OK){
                if(!validOCRValue(ocr.value))return describeFailure(Code::BackendUnavailable);
                result.ocr=std::move(ocr.value);
                code=run.admitOCRPublication(frame.token,stop,clock);if(code!=Code::OK)return describeFailure(code);
            }else if(!describeOptionalFailure(ocr.code))return describeFailure(ocr.code);
            code=contextAuthority();if(code!=Code::OK)return describeFailure(code);
        }
        // Fresh native owner/store validation after potentially opaque OCR work.
        TLinkScreenGeometry::Snapshot fresh;
        code=run.storedGeometry(frame.token,fresh,stop,clock);if(code!=Code::OK)return describeFailure(code);
        if(!validStoredGeometry(result.frame,fresh)||!sameStoredGeometry(result.geometry,fresh))return describeFailure(Code::ContextChanged);
        const auto closed=guard.close();if(closed.code!=Code::OK)return describeFailure(closed.code);
        if(closed.already)return describeFailure(Code::Expired);
        code=run.admitDescribe(stop);if(code!=Code::OK)return describeFailure(code);
        if(plan.ocr){code=run.admitOCRProbe(plan.text,stop);if(code!=Code::OK)return describeFailure(code);}
        code=contextAuthority();if(code!=Code::OK)return describeFailure(code);
        const auto completed=clock();if(completed<started||completed>MaxToken)return describeFailure(Code::BackendUnavailable);
        if(plan.foreground&&(contextCheckpoint>completed||result.context.captureCompletedMs>completed||
            (result.context.before.code==Code::OK&&result.context.before.completedMs>completed)||
            (result.context.after.code==Code::OK&&result.context.after.completedMs>completed)))return describeFailure(Code::BackendUnavailable);
        if(completed-started>=plan.timeoutMs)return describeFailure(Code::Timeout);
        result.startedMs=started;result.completedMs=completed;result.code=Code::OK;return result;
    }catch(...){return describeFailure(Code::BackendUnavailable);}
}
}}
