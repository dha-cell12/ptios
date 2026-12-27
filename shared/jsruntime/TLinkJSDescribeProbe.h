#pragma once
#include "TLinkJSFrameCore.h"
#include "../TLinkScreenDescribe.h"

namespace TLinkJSSDK { namespace Frame {
constexpr size_t MaxDescribeBytes=64*1024,MinDescribeBytes=8192;
struct DescribePlan {
    uint32_t timeoutMs=3000,ocrTimeoutMs=1500;
    size_t outputBytes=MaxDescribeBytes;
    bool ocr=false;OCRPlan text;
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
struct DescribeResult {
    Code code=Code::BackendUnavailable;NativeValue frame;
    TLinkScreenGeometry::Snapshot geometry;
    Code ocrCode=Code::Unsupported;OCRValue ocr;
    uint64_t startedMs=0, completedMs=0;
};
inline DescribeResult describeFailure(Code code){DescribeResult result;result.code=code;return result;}
inline bool describeOptionalFailure(Code code){
    return code==Code::Busy||code==Code::Timeout||code==Code::BackendUnavailable||code==Code::OutputLimit;
}
// Bounded observation of one private frame. AX/context are not queried at all
// until there is an owner-aware typed v2 provider. D1 shares process admission.
template<class Capture,class ReadOCR>
inline DescribeResult describeObservation(Run &run,const DescribePlan &plan,const Stop &stop,Capture capture,ReadOCR readOCR,const TLinkScreenDescribe::Admission &admission,const Clock &clock=App::nowMs){
    try{
        if(!stop)return describeFailure(Code::Cancelled);
        if(!clock||!validDescribePlan(plan))return describeFailure(Code::InvalidArgument);
        const auto started=clock();if(started>MaxToken)return describeFailure(Code::BackendUnavailable);
        if(!admission)return describeFailure(Code::Busy);
        Code code=run.admitDescribe(stop);if(code!=Code::OK)return describeFailure(code);
        if(plan.ocr){code=run.admitOCRProbe(plan.text,stop);if(code!=Code::OK)return describeFailure(code);}
        const auto frame=capture();if(frame.code!=Code::OK)return describeFailure(frame.code);
        if(!frame.token)return describeFailure(Code::BackendUnavailable);
        struct Guard{
            Run &run;uint64_t token;bool cleaned=false;
            ~Guard(){if(!cleaned)run.close(token);}
            CloseResult close(){const auto result=run.close(token);cleaned=result.code==Code::OK;return result;}
        } guard{run,frame.token,false};
        DescribeResult result;result.frame=frame.value;
        code=run.storedGeometry(frame.token,result.geometry,stop,clock);
        if(code!=Code::OK)return describeFailure(code);
        if(!validStoredGeometry(result.frame,result.geometry))return describeFailure(Code::BackendUnavailable);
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
        }
        // Fresh native owner/store validation after potentially opaque OCR work.
        TLinkScreenGeometry::Snapshot fresh;
        code=run.storedGeometry(frame.token,fresh,stop,clock);if(code!=Code::OK)return describeFailure(code);
        if(!validStoredGeometry(result.frame,fresh)||!sameStoredGeometry(result.geometry,fresh))return describeFailure(Code::ContextChanged);
        const auto closed=guard.close();if(closed.code!=Code::OK)return describeFailure(closed.code);
        if(closed.already)return describeFailure(Code::Expired);
        code=run.admitDescribe(stop);if(code!=Code::OK)return describeFailure(code);
        if(plan.ocr){code=run.admitOCRProbe(plan.text,stop);if(code!=Code::OK)return describeFailure(code);}
        const auto completed=clock();if(completed<started||completed>MaxToken)return describeFailure(Code::BackendUnavailable);
        if(completed-started>=plan.timeoutMs)return describeFailure(Code::Timeout);
        result.startedMs=started;result.completedMs=completed;result.code=Code::OK;return result;
    }catch(...){return describeFailure(Code::BackendUnavailable);}
}
}}
