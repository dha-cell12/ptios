#ifndef TLINK_NATIVE_COLOR_TABLE_H
#define TLINK_NATIVE_COLOR_TABLE_H
#include "TLinkNativeNumber.h"
#include "TLinkNativePointTable.h"
#include "TLinkColorPolicy.h"

// Live/frame color tables share preparation but keep distinct byte limits.
// Continue validating late points even after the retained prefix is full.
template<size_t TableLimit,class Allocator>
inline void TLinkNativeAppendColorPoint(std::vector<TLinkColorPoint,Allocator> &points,
                                 size_t &pointCount,size_t &tableUnits,bool &tableValid,
                                 double x,double y,int red,int green,int blue) {
    char xs[384],ys[384];TLinkColorPoint point={0,0,red,green,blue};
    const bool xf=TLinkNativeDecimal(xs,sizeof(xs),0,x),yf=TLinkNativeDecimal(ys,sizeof(ys),0,y);
    const bool xv=xf&&TLinkColorInt(xs,point.dx),yv=yf&&TLinkColorInt(ys,point.dy);
    tableValid=tableValid&&xv&&yv&&TLinkColorRGB(red)&&TLinkColorRGB(green)&&TLinkColorRGB(blue);
    const size_t extra=(xf?std::strlen(xs):0)+(yf?std::strlen(ys):0)+8+
        TLinkNativeIntegerBytes(red)+TLinkNativeIntegerBytes(green)+TLinkNativeIntegerBytes(blue)+(pointCount?1:0);
    TLinkNativeAppendPoint<TableLimit>(points,pointCount,tableUnits,point,extra);
}
#endif
