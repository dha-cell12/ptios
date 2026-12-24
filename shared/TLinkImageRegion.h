#ifndef TLINK_IMAGE_REGION_H
#define TLINK_IMAGE_REGION_H
#include <cmath>
#include <climits>

struct TLinkImagePixelRegion {int x=0,y=0,width=0,height=0;};
// Geometry/pixel-budget policy stays in the caller. Publish only after bounds
// are valid, so failed non-clamping admission preserves the caller's output.
template<class Rect>
inline bool TLinkImageClipRegion(int sw,int sh,int x,int y,int width,int height,bool clamp,Rect &out) {
    if(sw<=0||sh<=0)return false;
    if(clamp){x=x<0?0:(x>=sw?sw-1:x);y=y<0?0:(y>=sh?sh-1:y);}
    if(x<0||y<0||x>=sw||y>=sh)return false;
    const int remainingWidth=sw-x,remainingHeight=sh-y;
    out.x=x;out.y=y;
    out.width=width<=0||width>remainingWidth?remainingWidth:width;
    out.height=height<=0||height>remainingHeight?remainingHeight:height;
    return true;
}
// CGRect adapters historically truncate before clipping. Check the truncated
// value: INT_MAX+fraction and INT_MIN-fraction can still have valid int results.
inline bool TLinkImageRegionInteger(double value,int &out) {
    if(!std::isfinite(value))return false;
    const double truncated=std::trunc(value);
    if(truncated<double(INT_MIN)||truncated>double(INT_MAX))return false;
    out=static_cast<int>(truncated);return true;
}
#endif
