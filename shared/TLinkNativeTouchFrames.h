#ifndef TLINK_NATIVE_TOUCH_FRAMES_H
#define TLINK_NATIVE_TOUCH_FRAMES_H
#include "TLinkTouchPayload.h"
#include <cmath>

namespace TLinkNativeTouchFrames {
// Preserve fixed-point rounding followed by legacy integer-pixel truncation.
// -10 is a rejected pixel after division by ten; never cast NaN/infinity to int.
inline int fixedCoordinate(double value){
    if(!std::isfinite(value))return -10;
    if(value<0)value=0;
    if(value>=9999.9)return 99999;
    int fixed=int(value*10.0f+0.5f);
    return fixed>99999?99999:fixed;
}
inline bool single(int type,int finger,double x,double y,TLinkTouchPoint &out){
    // Only the old TrollStore single-touch adapter clamps a negative finger.
    // Values above 19 remain invalid even after its historical 0..99 clamp.
    if(finger<0)finger=0;
    if(finger>99)finger=99;
    const TLinkTouchPoint point={type,finger,fixedCoordinate(x)/10,fixedCoordinate(y)/10};
    if(!TLinkValidateTouchFrame(&point,1))return false;
    out=point;return true;
}
template<class Point> bool frame(int type,int baseFinger,const Point *points,int count,
                                 TLinkTouchPoint (&out)[kTLinkTouchMaxCount]){
    if(!points||count<1||count>kTLinkTouchMaxCount||baseFinger<0||
       baseFinger>=kTLinkTouchMaxFingerCount||count>kTLinkTouchMaxFingerCount-baseFinger)return false;
    for(int n=0;n<count;++n)
        out[n]={type,baseFinger+n,fixedCoordinate(points[n].x)/10,fixedCoordinate(points[n].y)/10};
    return TLinkValidateTouchFrame(out,count);
}
}
#endif
