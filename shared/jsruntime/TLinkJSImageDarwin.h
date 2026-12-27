#pragma once
#include "TLinkJSImageCore.h"
#import <Foundation/Foundation.h>
#import <ImageIO/ImageIO.h>
#include <cmath>

namespace TLinkJSSDK { namespace Image {
// Same encoded bytes for ImageIO preflight and the actual native decoder.
// Single static PNG/JPEG, upright, <=8 encoded bits/component only.
struct Source {
    CGImageSourceRef value=nullptr;size_t width=0,height=0,pixels=0;
    Source()=default;Source(const Source&)=delete;Source& operator=(const Source&)=delete;
    ~Source(){if(value)CFRelease(value);}
};
inline bool metadataInt(id raw,int minimum,int maximum,int &out){
    if(![raw isKindOfClass:NSNumber.class]||CFGetTypeID((__bridge CFTypeRef)raw)==CFBooleanGetTypeID())return false;
    const double n=[raw doubleValue];if(!std::isfinite(n)||std::floor(n)!=n||n<minimum||n>maximum)return false;
    out=int(n);return true;
}
inline Code inspect(const uint8_t *bytes,size_t length,Encoding encoding,Source &source,const Stop &stop){
    if(!bytes||!length||length>MaxEncodedBytes)return Code::InvalidArgument;
    if(!stop)return Code::Cancelled;
    Code code=stop();if(code!=Code::OK)return code;
    NSData *data=[NSData dataWithBytesNoCopy:const_cast<uint8_t *>(bytes) length:length freeWhenDone:false];
    source.value=CGImageSourceCreateWithData((__bridge CFDataRef)data,
        (__bridge CFDictionaryRef)@{(__bridge NSString *)kCGImageSourceShouldCache:@(false)});
    if(!source.value||CGImageSourceGetStatus(source.value)!=kCGImageStatusComplete||
        CGImageSourceGetCount(source.value)!=1)return Code::InvalidArgument;
    CFStringRef type=CGImageSourceGetType(source.value);
    if(!type||!CFEqual(type,encoding==Encoding::PNG?CFSTR("public.png"):CFSTR("public.jpeg")))return Code::InvalidArgument;
    NSDictionary *properties=CFBridgingRelease(CGImageSourceCopyPropertiesAtIndex(source.value,0,nullptr));
    int w=0,h=0,depth=0,orientation=1;
    id orient=properties[(__bridge NSString *)kCGImagePropertyOrientation];
    if(!metadataInt(properties[(__bridge NSString *)kCGImagePropertyPixelWidth],1,8192,w)||
       !metadataInt(properties[(__bridge NSString *)kCGImagePropertyPixelHeight],1,8192,h)||
       !metadataInt(properties[(__bridge NSString *)kCGImagePropertyDepth],1,8,depth)||
       (orient&&!metadataInt(orient,1,1,orientation))||
       !TLinkImagePixels(size_t(w),size_t(h),MaxPixels,&source.pixels))return Code::InvalidArgument;
    source.width=size_t(w);source.height=size_t(h);return stop();
}
}}
