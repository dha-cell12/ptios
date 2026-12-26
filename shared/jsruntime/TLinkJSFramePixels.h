#pragma once
#include "TLinkJSFrameCore.h"
#include "../TLinkModernImagePolicy.h"
#include "../TLinkColorPolicy.h"

namespace TLinkJSSDK { namespace Frame {
inline Code nativeBudgetStop(){
    const auto budget=TLinkCurrentNativeBudget();if(!budget)return Code::OK;
    switch(budget->reason()){
        case TLinkNativeStop::Cancelled:return Code::Cancelled;case TLinkNativeStop::Deadline:return Code::Timeout;
        case TLinkNativeStop::OutputLimit:return Code::OutputLimit;case TLinkNativeStop::None:return Code::OK;
    }return Code::Cancelled;
}
// Direct bounded read from an owning adapter's immutable native snapshot.
// The existing Root color geometry ceiling is 8M pixels; both flavors retain it.
inline bool colorGeometry(const NativeValue &frame,int stride,size_t bytes){
    return valid(frame)&&TLinkFrameColorGeometry(frame.width,frame.height,stride,bytes);
}
inline Code readPixels(const NativeValue &frame,const uint8_t *data,int stride,size_t length,
    const std::vector<Point> &points,std::vector<Color> &out,const Stop &stop,TLinkColorRequest *work=nullptr){
    if(!stop)return Code::Cancelled;
    Code code=stop();if(code!=Code::OK)return code;
    if(!validPoints(frame,points))return Code::InvalidArgument;
    if(!data||!colorGeometry(frame,stride,length))return Code::BackendUnavailable;
    if(work&&!work->admitted())return Code::Busy;
    const TLinkColorPixelView view(data,size_t(stride));
    const unsigned red=frame.format==Format::BGRA?2U:0U,blue=frame.format==Format::BGRA?0U:2U;
    std::vector<Color> pending;pending.reserve(points.size());
    for(const auto &p:points){
        code=stop();if(code!=Code::OK)return code;
        if(work&&!work->consume()){code=stop();return code==Code::OK?Code::Timeout:code;}
        const uint8_t *pixel=view.at(p.x,p.y);
        pending.push_back(Color{p.x,p.y,pixel[red],pixel[1],pixel[blue]});
    }
    code=stop();if(code!=Code::OK)return code;
    if(work&&work->stopped())return Code::Timeout;
    out.swap(pending);return Code::OK;
}
// Shared legacy scan kernels, with an SDK-owned stop/TTL and bounded comparison window.
class ScanWork {
    const Stop &stop_;TLinkColorRequest *native_;uint64_t remaining_;unsigned interval_,since_=0;Code code_=Code::OK;
public:
    ScanWork(const Stop &stop,TLinkColorRequest *native,uint64_t maximum,unsigned interval):stop_(stop),native_(native),remaining_(maximum),interval_(interval){}
    bool stopped(){
        if(code_!=Code::OK)return true;
        code_=stop_?stop_():Code::Cancelled;
        if(code_==Code::OK&&native_&&native_->stopped()){
            code_=nativeBudgetStop();if(code_==Code::OK)code_=Code::Timeout;
        }
        return code_!=Code::OK;
    }
    bool consume(){
        if(code_!=Code::OK)return false;
        if(!remaining_){code_=Code::Timeout;return false;}
        --remaining_;
        if(native_&&!native_->consume()){
            code_=nativeBudgetStop();if(code_==Code::OK)code_=Code::Timeout;return false;
        }
        if(++since_>=interval_){since_=0;return !stopped();}
        return true;
    }
    Code finish(){stopped();return code_;}
};
inline Code findPixels(const NativeValue &frame,const uint8_t *data,int stride,size_t length,const FindPlan &plan,
    Match &out,const Stop &stop,TLinkColorRequest *native=nullptr){
    if(!stop)return Code::Cancelled;
    const auto initial=stop();if(initial!=Code::OK)return initial;
    if(!validFindPlan(frame,plan))return Code::InvalidArgument;
    if(!data||!colorGeometry(frame,stride,length))return Code::BackendUnavailable;
    if(native&&!native->admitted())return Code::Busy;
    const auto &r=plan.region;const auto &c=plan.color;const int t=plan.tolerance;
    TLinkColorRect region;region.x=r.x;region.y=r.y;region.width=r.width;region.height=r.height;
    const TLinkColorPoint low={0,0,std::max(0,c.red-t),std::max(0,c.green-t),std::max(0,c.blue-t)};
    const TLinkColorPoint high={0,0,std::min(255,c.red+t),std::min(255,c.green+t),std::min(255,c.blue+t)};
    ScanWork request(stop,native,findSamples(plan),1024);TLinkColorResult found;
    const TLinkColorPixelView view(data,size_t(stride));
    const auto state=frame.format==Format::BGRA?TLinkColorRangePixels<2,0,true>(view,region,plan.step-1,low,high,request,found):
        TLinkColorRangePixels<0,2,true>(view,region,plan.step-1,low,high,request,found);
    const auto status=request.finish();if(status!=Code::OK)return status;
    if(state==TLinkColorScan::Stopped)return Code::Timeout;
    Match value;if(state==TLinkColorScan::Match){value.matched=true;value.point=Color{found.x,found.y,found.r,found.g,found.b};}
    out=value;return Code::OK;
}
inline Code multiPixels(const NativeValue &frame,const uint8_t *data,int stride,size_t length,const MultiPlan &plan,
    MultiMatch &out,const Stop &stop,TLinkColorRequest *native=nullptr){
    if(!stop)return Code::Cancelled;
    const auto initial=stop();if(initial!=Code::OK)return initial;
    if(!validMultiPlan(frame,plan))return Code::InvalidArgument;
    if(!data||!colorGeometry(frame,stride,length))return Code::BackendUnavailable;
    if(native&&!native->admitted())return Code::Busy;
    std::vector<TLinkColorPoint> points;points.reserve(plan.points.size());
    for(const auto &p:plan.points)points.push_back({p.dx,p.dy,p.red,p.green,p.blue});
    const auto &r=plan.region;TLinkColorRect anchors;anchors.x=r.x;anchors.y=r.y;anchors.width=r.width;anchors.height=r.height;
    const TLinkColorPixelView view(data,size_t(stride));ScanWork request(stop,native,multiSamples(plan),1024);TLinkColorResult found;
    const auto state=frame.format==Format::BGRA?TLinkColorMultiPixels<2,0,true>(view,anchors,points,1,plan.tolerance,plan.step-1,request,found):
        TLinkColorMultiPixels<0,2,true>(view,anchors,points,1,plan.tolerance,plan.step-1,request,found);
    const auto status=request.finish();if(status!=Code::OK)return status;
    if(state==TLinkColorScan::Stopped)return Code::Timeout;
    MultiMatch value;if(state==TLinkColorScan::Match){value.matched=true;value.point={found.x,found.y};}
    out=value;return Code::OK;
}
inline Code testPixels(const NativeValue &frame,const uint8_t *data,int stride,size_t length,const ColorsPlan &plan,
    bool &out,const Stop &stop,TLinkColorRequest *native=nullptr){
    if(!stop)return Code::Cancelled;
    const auto initial=stop();if(initial!=Code::OK)return initial;
    if(!validColorsPlan(frame,plan))return Code::InvalidArgument;
    if(!data||!colorGeometry(frame,stride,length))return Code::BackendUnavailable;
    if(native&&!native->admitted())return Code::Busy;
    std::vector<TLinkColorPoint> points;points.reserve(plan.points.size());
    for(const auto &p:plan.points)points.push_back({p.x,p.y,p.red,p.green,p.blue});
    const TLinkColorPixelView view(data,size_t(stride));ScanWork request(stop,native,points.size(),1);
    const auto coordinate=[](const TLinkColorPoint &p,int &x,int &y){x=p.dx;y=p.dy;return true;};
    bool matched=false;
    const bool completed=frame.format==Format::BGRA?TLinkColorPointsPixels<2,0>(view,points,1,plan.tolerance,request,matched,coordinate):
        TLinkColorPointsPixels<0,2>(view,points,1,plan.tolerance,request,matched,coordinate);
    const auto status=request.finish();if(status!=Code::OK)return status;
    if(!completed)return Code::Timeout;
    out=matched;return Code::OK;
}
}}
