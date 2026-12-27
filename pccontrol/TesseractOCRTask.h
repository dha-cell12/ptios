#ifndef TESSERACT_OCR_TASK_H
#define TESSERACT_OCR_TASK_H

#import <Foundation/Foundation.h>
#include <stdint.h>
#ifdef __cplusplus
#include <functional>
namespace cv { class Mat; }
#endif

#ifdef __cplusplus
struct TLinkNativeFrameOCRRequest {
    uint32_t frameId=0;int x=0,y=0,width=0,height=0,oem=1,psm=7,scaleUp=2,thresholdMode=0;
    uint64_t maxAgeMs=1000;
    NSString *lang=@"vie",*whitelist=@"",*coord=@"pixel";
};
struct TLinkNativeFrameOCRValue {
    NSString *text=@"",*body=@"";
    NSArray<NSString *> *columns=nil;
    double confidence=-1; // Typed SDK result; legacy wire columns remain unchanged.
};
TLinkNativeFrameOCRValue TLinkFormatFrameOCRValue(NSString *text,double confidence,uint64_t ageMs,double ocrMs,double preprocessMs,double totalMs);
bool recognizeFrameWithTesseract(const TLinkNativeFrameOCRRequest &request,TLinkNativeFrameOCRValue &value,NSError **error);
constexpr size_t kTLinkSDKFrameOCRMaxTextBytes=16*1024;
using TLinkSDKFrameOCRCopy=std::function<bool(cv::Mat &,uint64_t *,NSError *__autoreleasing *)>;
// SDK-only ROI producer runs on the existing serialized OCR owner with its native budget.
bool recognizeSDKFrameWithTesseract(const TLinkNativeFrameOCRRequest &request,const TLinkSDKFrameOCRCopy &copy,TLinkNativeFrameOCRValue &value,NSError **error);
bool TLinkSDKFrameOCRAvailable();
#endif

NSDictionary *TLinkTesseractOCRPerformance(void);
NSString *TLinkTesseractOCRLanguages(void);
NSString *handleTesseractOCRTaskFromRawData(UInt8 *eventData, NSError **error);

#endif
