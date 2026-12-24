#ifndef TLINK_NATIVE_IMAGE_CAPTURE_H
#define TLINK_NATIVE_IMAGE_CAPTURE_H
#include <cstddef>
#include <string>
#include "TLinkNativeIngress.h"
#include "TLinkImageRegion.h"
struct TLinkNativeImageCaptureRequest {
    int x=0,y=0,width=0,height=0;
    std::string sessionId,runId,runtime="legacy";
};
struct TLinkNativeImageCrop {int x=0,y=0,width=0,height=0;};
inline bool TLinkNativeImageCaptureCrop(int x,int y,int width,int height,int screenWidth,int screenHeight,TLinkNativeImageCrop &out){
    out=TLinkNativeImageCrop{};
    return TLinkImageClipRegion(screenWidth,screenHeight,x,y,width,height,true,out);
}
inline bool TLinkNativeImageCaptureInputFits(size_t x,size_t y,size_t width,size_t height,size_t owner,size_t limit=8192){
    return TLinkNativeInputFits(11,{x,y,width,height,owner},limit);
}
#ifdef __OBJC__
#import <Foundation/Foundation.h>
// Keep the actual Foundation %.0f -> intValue behavior, including out-of-range scalars.
static inline int TLinkNativeImageCaptureJSInt(double value,size_t *units=nullptr){
    NSString *column=[NSString stringWithFormat:@"%.0f",value];if(units)*units=column.length;return column.intValue;
}
#endif
#endif
