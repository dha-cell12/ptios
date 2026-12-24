#ifndef TLINK_NATIVE_COLOR_MULTI_H
#define TLINK_NATIVE_COLOR_MULTI_H
#include "TLinkNativeColorPoints.h"
#include "TLinkNativeRegion.h"
#include "TLinkNativeIngress.h"
struct TLinkNativeColorMultiRequest {
    TLinkNativeColorPointsRequest colors;
    int x=0,y=0,width=0,height=0,skip=0;
    size_t regionUnits=4;
    bool coordinatesValid=true;
    void setRegion(double px,double py,double w,double h){
        coordinatesValid=TLinkNativeIntegerRegion(px,py,w,h,x,y,width,height,&regionUnits);
    }
};
inline bool TLinkNativeColorMultiParameters(const TLinkNativeColorMultiRequest &r){
    return r.coordinatesValid&&r.skip>=0&&TLinkNativeColorPointsParameters(r.colors);
}
inline bool TLinkNativeColorMultiInputFits(const TLinkNativeColorMultiRequest &r){
    // Task 28 + action 3 + eight ;; separators, ROI, table, mode, tolerance, skip; all ASCII.
    size_t used=19+TLinkNativeIntegerBytes(r.colors.mode)+TLinkNativeIntegerBytes(r.skip);
    return TLinkNativeInputFits(used,{r.regionUnits,r.colors.tableUnits,r.colors.toleranceUnits});
}
#endif
