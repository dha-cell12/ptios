#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
namespace TLinkToastPresentation {
struct Rect {double x=0,y=0,width=0,height=0;};
inline double inset(double value){return std::isfinite(value)&&value>0?value:0;}
inline bool layout(double width,double height,double top,double bottom,double left,double right,
                   double textWidth,double textHeight,int position,Rect &out){
    if(!std::isfinite(width)||!std::isfinite(height)||width<=0||height<=0||width>16384||height>16384||
       !std::isfinite(textWidth)||!std::isfinite(textHeight)||textWidth<0||textHeight<0)return false;
    top=inset(top);bottom=inset(bottom);left=inset(left);right=inset(right);
    const double availableWidth=width-left-right-24,availableHeight=height-top-bottom-24;
    if(availableWidth<=0||availableHeight<=0)return false;
    Rect next;next.width=std::min(availableWidth,std::max(40.0,textWidth+32));
    next.height=std::min(availableHeight,std::max(32.0,textHeight+20));
    next.x=left+12+(availableWidth-next.width)/2;
    next.y=position==1?height-bottom-12-next.height:top+12;
    out=next;return true;
}
inline int64_t delayNanos(double seconds){
    if(!std::isfinite(seconds)||seconds<=0)return 0;
    const double maximum=(double)std::numeric_limits<int64_t>::max();
    const double nanos=seconds*1000000000.0;
    return nanos>=maximum?std::numeric_limits<int64_t>::max():(int64_t)nanos;
}
// Main-thread owned. Timers retain only a token, never an obsolete UIWindow.
class Generation {
    uint64_t value_;
public:
    explicit Generation(uint64_t initial=0):value_(initial){}
    uint64_t advance(){if(++value_==0)++value_;return value_;}
    bool current(uint64_t token)const{return token!=0&&token==value_;}
};
}
