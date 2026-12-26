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
}}
