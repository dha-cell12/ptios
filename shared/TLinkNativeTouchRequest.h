#ifndef TLINK_NATIVE_TOUCH_REQUEST_H
#define TLINK_NATIVE_TOUCH_REQUEST_H
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <vector>
#include "TLinkNativeNumber.h"
#include "TLinkNativeIngress.h"
// Numeric task boundary; the shared executor performs argument validation.
enum class TLinkNativeTouchKind { Tap, Swipe, Gesture, Zoom };
struct TLinkNativeGesturePoint {double x,y;};
struct TLinkNativeTouchRequest {
    TLinkNativeTouchKind kind=TLinkNativeTouchKind::Tap;
    double x1=0,y1=0,x2=0,y2=0;
    int durationMs=50,finger=0,steps=0,fingerCount=2;
    double startRadius=0,endRadius=0,angleDegrees=0;
    std::vector<TLinkNativeGesturePoint> points;
};
inline int TLinkNativeTouchTask(TLinkNativeTouchKind kind) {
    switch(kind){case TLinkNativeTouchKind::Tap:return 62;case TLinkNativeTouchKind::Swipe:return 63;case TLinkNativeTouchKind::Gesture:case TLinkNativeTouchKind::Zoom:return 64;}return 0;
}
// Preserve NSString %.2f -> floatValue and %.0f -> intValue compatibility
// without allocating a request string or mutating the process/thread locale.
inline double TLinkNativeTouchJSNumber(double value,bool narrow,size_t *encodedBytes=nullptr) {
    // Touch preserves nonfinite input for the existing argument gate, while
    // frame coordinates use the codec's rejected-NaN result.
    if(!std::isfinite(value)){if(encodedBytes)*encodedBytes=0;return value;}
    return TLinkNativeDecimalRoundTrip(value,2,narrow,encodedBytes);
}
inline double TLinkNativeTouchJSCoordinate(double value,size_t *encodedBytes=nullptr){return TLinkNativeTouchJSNumber(value,true,encodedBytes);}
inline double TLinkNativeTouchJSZoomNumber(double value){return TLinkNativeTouchJSNumber(value,false);}
inline size_t TLinkNativeTouchIntegerBytes(int value){
    return TLinkNativeIntegerBytes(value);
}
inline bool TLinkNativeGestureInputFits(size_t pointBytes,int finger,int duration){
    const size_t overhead=6+TLinkNativeTouchIntegerBytes(finger)+TLinkNativeTouchIntegerBytes(duration);
    return TLinkNativeInputFits(overhead,{pointBytes});
}
// ASCII object batches use the same 8192-character ingress cap as task 65.
// Saturation keeps size arithmetic bounded while later JS shape errors are checked.
class TLinkNativeBatchInputSize {
    size_t bytes_=2,count_=0;
public:
    void append(size_t commandBytes) {
        const size_t separator=count_++?2:0;
        if(bytes_>8192||commandBytes>8192-bytes_||separator>8192-bytes_-commandBytes)bytes_=8193;
        else bytes_+=commandBytes+separator;
    }
    bool fits()const{return bytes_<=8192;}
    size_t bytes()const{return bytes_;}
};
inline int TLinkNativeTouchJSDuration(double value,size_t *encodedBytes=nullptr) {
    if(encodedBytes)*encodedBytes=0;
    if(!std::isfinite(value))return -1;
    value=value<0?0:(value>60000?60000:value);
    char text[16];if(!TLinkNativeDecimal(text,sizeof(text),0,value))return -1;
    if(encodedBytes)*encodedBytes=std::strlen(text);
    return int(std::strtol(text,nullptr,10));
}
#endif
