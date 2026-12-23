#ifndef TLINK_VISION_OCR_WIRE_H
#define TLINK_VISION_OCR_WIRE_H
#include <cstddef>
#include <cstdint>
#include <limits>
#include <utility>

namespace TLinkVisionOCRWire {
enum class Version : unsigned {Invalid=0,PathPNG=2,InlinePNG=3,InlineRGBA=4};
constexpr uint64_t MaxPayloadBytes=32ULL*1024*1024;
inline bool inlinePayload(Version version){return version==Version::InlinePNG||version==Version::InlineRGBA;}
inline bool validLength(uint64_t length){return length>0&&length<=MaxPayloadBytes;}
inline size_t metadataOffset(Version version){return version==Version::InlineRGBA?5:2;}
inline bool validHeader(Version version,size_t fields){
    return (version==Version::PathPNG||inlinePayload(version))&&fields>=(version==Version::InlineRGBA?15U:12U);
}
inline bool rgbaPayloadSize(size_t width,size_t height,size_t stride,size_t length){
    return width>0&&height>0&&width<=std::numeric_limits<size_t>::max()/4&&stride>=width*4&&
        height<=std::numeric_limits<size_t>::max()/stride&&length==height*stride;
}
inline bool rgbaExtent(size_t width,size_t height,size_t stride,size_t length){
    return width<=12000&&height<=12000&&rgbaPayloadSize(width,height,stride,length);
}
}

#ifdef __OBJC__
#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>

inline TLinkVisionOCRWire::Version TLinkVisionOCRWireVersion(NSString *field){
    using V=TLinkVisionOCRWire::Version;
    if([field isEqualToString:@"2"])return V::PathPNG;
    if([field isEqualToString:@"3"])return V::InlinePNG;
    if([field isEqualToString:@"4"])return V::InlineRGBA;
    return V::Invalid;
}
struct TLinkVisionOCRWireRequest {
    NSArray<NSString *> *parts=nil;
    NSData *imageData=nil;
    TLinkVisionOCRWire::Version version=TLinkVisionOCRWire::Version::Invalid;
    NSUInteger metadataOffset=0;
};

// The path reader is synchronous; protocol 2's existing prefix policy is checked
// before invoking it. Publish no partial request after a validation failure.
inline NSString *TLinkVisionOCRWireDecode(NSString *line,NSData *inlineImageData,
    NSData *(^readPath)(NSString *),TLinkVisionOCRWireRequest &out){
    TLinkVisionOCRWireRequest request;
    request.parts=[[line?:@"" stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet] componentsSeparatedByString:@";;"];
    request.version=TLinkVisionOCRWireVersion(request.parts.firstObject);
    if(!TLinkVisionOCRWire::validHeader(request.version,request.parts.count))
        return @"-1;;uiservice_ocr_bad_request protocol=2_or_3_or_4_required\r\n";
    request.imageData=inlineImageData;
    if(request.version==TLinkVisionOCRWire::Version::PathPNG){
        NSString *imagePath=request.parts[1];
        if(![imagePath hasPrefix:@"/var/mobile/Library/TLinkauto/tmp/appocr-"])
            return @"-1;;uiservice_ocr_path_rejected\r\n";
        request.imageData=readPath(imagePath);
        if(!TLinkVisionOCRWire::validLength(request.imageData.length))
            return [NSString stringWithFormat:@"-1;;uiservice_ocr_png_missing_or_too_large path=%@\r\n",imagePath];
    }else{
        const unsigned long long declaredLength=[request.parts[1] longLongValue];
        if(!TLinkVisionOCRWire::validLength(declaredLength)||request.imageData.length!=(NSUInteger)declaredLength)
            return [NSString stringWithFormat:@"-1;;uiservice_ocr_inline_length_mismatch declared=%llu actual=%lu\r\n",declaredLength,(unsigned long)request.imageData.length];
    }
    request.metadataOffset=TLinkVisionOCRWire::metadataOffset(request.version);
    out=std::move(request);
    return nil;
}

struct TLinkVisionOCRWireIngress {bool inlinePayload=false;unsigned long long length=0;};
inline TLinkVisionOCRWireIngress TLinkVisionOCRWirePlanIngress(NSString *line){
    // Ingress historically recognizes the untrimmed first two fields before
    // full request validation. Keep that ordering for malformed old clients.
    NSArray<NSString *> *parts=[line componentsSeparatedByString:@";;"];
    TLinkVisionOCRWireIngress plan;
    if(parts.count>=2&&TLinkVisionOCRWire::inlinePayload(TLinkVisionOCRWireVersion(parts[0]))){
        plan.inlinePayload=true;plan.length=[parts[1] longLongValue];
    }
    return plan;
}

inline NSString *TLinkVisionOCRWireEncode(TLinkVisionOCRWire::Version version,NSUInteger length,
    int width,int height,int stride,CGRect region,CGFloat minimumTextHeight,int level,
    NSString *wordsBase64,NSString *languagesBase64,BOOL correction,NSString *profile){
    // Keep Foundation's original decimal/NaN/Unicode/NUL and nil formatting.
    if(version==TLinkVisionOCRWire::Version::InlineRGBA)
        return [NSString stringWithFormat:@"4;;%lu;;%d;;%d;;%d;;%.0f;;%.0f;;%.0f;;%.0f;;%.8f;;%d;;%@;;%@;;%d;;%@\n",
            (unsigned long)length,width,height,stride,region.origin.x,region.origin.y,region.size.width,region.size.height,
            minimumTextHeight,level,wordsBase64,languagesBase64,correction?1:0,profile?:@"app_cpu"];
    if(version==TLinkVisionOCRWire::Version::InlinePNG)
        return [NSString stringWithFormat:@"3;;%lu;;%.0f;;%.0f;;%.0f;;%.0f;;%.8f;;%d;;%@;;%@;;%d;;%@\n",
            (unsigned long)length,region.origin.x,region.origin.y,region.size.width,region.size.height,
            minimumTextHeight,level,wordsBase64,languagesBase64,correction?1:0,profile?:@"app_cpu"];
    return nil;
}
#endif
#endif
