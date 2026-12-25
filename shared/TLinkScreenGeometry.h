#ifndef TLINK_SCREEN_GEOMETRY_H
#define TLINK_SCREEN_GEOMETRY_H
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <mutex>
#include "TLinkScopedSlot.h"

// G1: continuous edge coordinates. Right/bottom edges are NOT pixel indices.
// No UIKit dependency, cache, session inference, or public geometry override.
namespace TLinkScreenGeometry {
enum class Orientation { Unknown=0, Portrait=1, UpsideDown=2, LandscapeLeft=3, LandscapeRight=4 };
enum class Space { Pixels, CapturePoints, Normalized, UIPoints };
struct Size { double width=0,height=0; };
struct Point { double x=0,y=0; };
struct Rect { double x=0,y=0,width=0,height=0; };
inline bool finite(double x){return std::isfinite(x);}
inline bool validSize(Size s){return finite(s.width)&&finite(s.height)&&s.width>0&&s.height>0&&s.width<=32768&&s.height<=32768;}
inline bool validScale(double s){return finite(s)&&s>=1&&s<=8;}
inline bool validPixels(Size s){return validSize(s)&&std::floor(s.width)==s.width&&std::floor(s.height)==s.height&&s.width*s.height<=16*1024*1024;}
inline bool equal(Size a,Size b){return a.width==b.width&&a.height==b.height;}
inline Orientation orientation(int value){return value>=1&&value<=4?static_cast<Orientation>(value):Orientation::Unknown;}
inline const char *name(Orientation value){
    switch(value){case Orientation::Portrait:return "portrait";case Orientation::UpsideDown:return "portrait_upside_down";
        case Orientation::LandscapeLeft:return "landscape_left";case Orientation::LandscapeRight:return "landscape_right";default:return "unknown";}
}
struct Sample {
    Size ui,fixed,nativePixels;
    double scale=0,nativeScale=0;
    Orientation interfaceOrientation=Orientation::Unknown;
    bool valid=false;
};
inline bool equal(const Sample &a,const Sample &b){
    return a.valid==b.valid&&equal(a.ui,b.ui)&&equal(a.fixed,b.fixed)&&equal(a.nativePixels,b.nativePixels)&&
        a.scale==b.scale&&a.nativeScale==b.nativeScale&&a.interfaceOrientation==b.interfaceOrientation;
}
struct Snapshot {
    Sample sample;
    Size pixels;
    uint64_t generation=0,observedMs=0;
    bool captured=false,contextStable=false,uiMappingVerified=false;
    Orientation captureOrientation=Orientation::Unknown;
};
class Tracker {
    std::mutex mutex_;
    Sample last_;
    uint64_t generation_=0;
public:
    Snapshot observe(const Sample &sample,uint64_t now){
        std::lock_guard<std::mutex> lock(mutex_);
        if(!generation_||!equal(sample,last_)){if(generation_!=UINT64_MAX)++generation_;last_=sample;}
        Snapshot value;value.sample=sample;value.generation=generation_;value.observedMs=now;return value;
    }
};
// A frame retains an immutable copy, independent of all subsequent observations.
inline Snapshot captured(const Snapshot &before,const Snapshot &after,Size pixels,bool freshCapture=true){
    Snapshot value=before;value.pixels=validPixels(pixels)?pixels:Size{};value.captured=validPixels(pixels);
    value.contextStable=freshCapture&&before.sample.valid&&after.sample.valid&&before.generation==after.generation&&
        equal(before.sample,after.sample)&&before.observedMs!=UINT64_MAX&&after.observedMs>=before.observedMs;
    // Neither existing capture backend supplies a verified pixel orientation.
    // Size/aspect agreement alone must never enable a UI-to-capture transform.
    value.uiMappingVerified=false;value.captureOrientation=Orientation::Unknown;return value;
}
inline bool age(const Snapshot &s,uint64_t now,uint64_t &out){
    if(s.observedMs==UINT64_MAX||now==UINT64_MAX||now<s.observedMs)return false;
    out=now-s.observedMs;return true;
}
inline bool extent(const Snapshot &s,Space space,Size &out){
    if(space==Space::UIPoints){
        if(!s.uiMappingVerified||s.captureOrientation==Orientation::Unknown||!s.contextStable)return false;
        out=s.sample.ui;return validSize(out);
    }
    if(!s.captured||!validPixels(s.pixels))return false;
    if(space==Space::Normalized){out=Size{1,1};return true;}
    out=s.pixels;
    if(space==Space::CapturePoints){
        if(!s.contextStable||!validScale(s.sample.scale))return false;
        out.width/=s.sample.scale;out.height/=s.sample.scale;
    }
    return validSize(out);
}
inline Point toCapture(Point p,Orientation o){
    switch(o){case Orientation::UpsideDown:return Point{1-p.x,1-p.y};
        case Orientation::LandscapeLeft:return Point{1-p.y,p.x};case Orientation::LandscapeRight:return Point{p.y,1-p.x};default:return p;}
}
inline Point fromCapture(Point p,Orientation o){
    switch(o){case Orientation::UpsideDown:return Point{1-p.x,1-p.y};
        case Orientation::LandscapeLeft:return Point{p.y,1-p.x};case Orientation::LandscapeRight:return Point{1-p.y,p.x};default:return p;}
}
inline bool bounded(Point &p,Size s,bool clamp){
    if(!finite(p.x)||!finite(p.y))return false;
    if(clamp){p.x=std::max(0.0,std::min(p.x,s.width));p.y=std::max(0.0,std::min(p.y,s.height));return true;}
    return p.x>=0&&p.y>=0&&p.x<=s.width&&p.y<=s.height;
}
inline const char *convert(const Snapshot &s,Space from,Space to,Point input,Point &output,bool clamp=false,bool nearest=false){
    Size a,b;if(!extent(s,from,a)||!extent(s,to,b))return "geometry_transform_unsupported";
    if(!bounded(input,a,clamp))return "geometry_out_of_bounds";
    Point n{input.x/a.width,input.y/a.height};
    if(from==Space::UIPoints)n=toCapture(n,s.captureOrientation);
    if(to==Space::UIPoints)n=fromCapture(n,s.captureOrientation);
    Point p{n.x*b.width,n.y*b.height};
    // Never round normalized coordinates or silently turn the far edge into an index.
    if(nearest){if(to==Space::Normalized)return "geometry_invalid_rounding";p.x=std::round(p.x);p.y=std::round(p.y);}
    if(!bounded(p,b,clamp))return "geometry_out_of_bounds";
    output=p;return nullptr;
}
inline const char *convertRect(const Snapshot &s,Space from,Space to,Rect r,Rect &output,bool clamp=false,bool outward=false){
    if(!finite(r.x)||!finite(r.y)||!finite(r.width)||!finite(r.height)||r.width<=0||r.height<=0||
       !finite(r.x+r.width)||!finite(r.y+r.height))return "geometry_invalid_rect";
    if(outward&&to==Space::Normalized)return "geometry_invalid_rounding";
    Point corners[4]={{r.x,r.y},{r.x+r.width,r.y},{r.x,r.y+r.height},{r.x+r.width,r.y+r.height}};
    double left=0,top=0,right=0,bottom=0;
    for(int i=0;i<4;++i){Point p;const char *error=convert(s,from,to,corners[i],p,clamp);if(error)return error;
        if(!i){left=right=p.x;top=bottom=p.y;}else{left=std::min(left,p.x);right=std::max(right,p.x);top=std::min(top,p.y);bottom=std::max(bottom,p.y);}}
    if(outward){left=std::floor(left);top=std::floor(top);right=std::ceil(right);bottom=std::ceil(bottom);}
    Size size;if(!extent(s,to,size))return "geometry_transform_unsupported";
    if(clamp){right=std::min(right,size.width);bottom=std::min(bottom,size.height);}
    if(right>size.width||bottom>size.height||right<=left||bottom<=top)return "geometry_out_of_bounds";
    output=Rect{left,top,right-left,bottom-top};return nullptr;
}
// Internal conversion context only. Sampling real pixels NEVER consults this slot.
inline const Snapshot *&context(){static thread_local const Snapshot *value=nullptr;return value;}
using Scope=TLinkScopedSlot<const Snapshot *,context>;
}
#endif
