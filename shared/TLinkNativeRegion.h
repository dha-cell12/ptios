#ifndef TLINK_NATIVE_REGION_H
#define TLINK_NATIVE_REGION_H
#include "TLinkNativeNumber.h"
#include "TLinkColorPolicy.h"

// Strict live-color coordinates retain the previous integer field on failure.
// Region byte accounting is optional; formatted but out-of-range values still
// contribute their complete text length for the multi-point request contract.
inline bool TLinkNativeIntegerRegion(double px,double py,double w,double h,
                                     int &x,int &y,int &width,int &height,size_t *units=nullptr) {
    const double values[]={px,py,w,h};int *dest[]={&x,&y,&width,&height};
    bool valid=true;if(units)*units=0;
    char text[384];
    for(unsigned i=0;i<4;++i){
        const bool formatted=std::isfinite(values[i])&&TLinkNativeDecimal(text,sizeof(text),0,values[i]);
        const bool accepted=formatted&&TLinkColorInt(text,*dest[i]);valid=valid&&accepted;
        if(units&&formatted)*units+=std::strlen(text);
    }
    return valid;
}
// Frame requests use rounded doubles and rejected NaNs, then validate/scale at
// their existing task boundary. Do not narrow these fields through integer ROI.
inline size_t TLinkNativeDoubleRegion(double px,double py,double w,double h,
                                      double &x,double &y,double &width,double &height) {
    const double values[]={px,py,w,h};double *dest[]={&x,&y,&width,&height};size_t total=0;
    for(unsigned i=0;i<4;++i){
        size_t units=0;*dest[i]=TLinkNativeDecimalRoundTrip(values[i],0,false,&units);total+=units;
    }
    return total;
}
#endif
