#pragma once
#include "TLinkJSFramePixels.h"
#include "TLinkJSImageDarwin.h"
#import <CoreGraphics/CoreGraphics.h>
#import <ImageIO/ImageIO.h>
#include <mutex>

namespace TLinkJSSDK { namespace Frame {
// Capped ImageIO output consumer. No owner-thread frame callback can be invoked
// by a vendor encoder callback; only the thread-safe inherited native budget.
struct ScreenshotConsumer {
    TLinkNativeBudgetPtr budget;
    std::mutex mutex;
    std::vector<uint8_t> bytes;
    std::atomic<Code> failure{Code::OK};
    explicit ScreenshotConsumer(TLinkNativeBudgetPtr value):budget(std::move(value)){}
    static size_t put(void *info,const void *source,size_t amount)noexcept{
        auto &self=*static_cast<ScreenshotConsumer *>(info);
        try{
            std::lock_guard<std::mutex> lock(self.mutex);
            if(self.failure.load()!=Code::OK)return 0;
            if(self.budget){
                switch(self.budget->reason()){
                    case TLinkNativeStop::Cancelled:self.failure=Code::Cancelled;return 0;
                    case TLinkNativeStop::Deadline:self.failure=Code::Timeout;return 0;
                    case TLinkNativeStop::OutputLimit:self.failure=Code::OutputLimit;return 0;
                    case TLinkNativeStop::None:break;
                }
            }
            if(!amount)return 0;
            if(!source){self.failure=Code::BackendUnavailable;return 0;}
            if(amount>MaxScreenshotBytes-self.bytes.size()){self.failure=Code::OutputLimit;return 0;}
            const size_t required=self.bytes.size()+amount;
            if(required>self.bytes.capacity())self.bytes.reserve(std::min(MaxScreenshotBytes,std::max(required,self.bytes.capacity()*2)));
            const auto *begin=static_cast<const uint8_t *>(source);
            self.bytes.insert(self.bytes.end(),begin,begin+amount);return amount;
        }catch(...){self.failure=Code::BackendUnavailable;return 0;}
    }
};
struct ScreenshotCGHandles {
    CGDataProviderRef provider=nullptr;CGColorSpaceRef color=nullptr;CGImageRef full=nullptr,crop=nullptr;
    CGDataConsumerRef consumer=nullptr;CGImageDestinationRef destination=nullptr;
    void finish(){if(destination){CFRelease(destination);destination=nullptr;}if(consumer){CGDataConsumerRelease(consumer);consumer=nullptr;}}
    ~ScreenshotCGHandles(){finish();if(crop)CGImageRelease(crop);if(full)CGImageRelease(full);if(color)CGColorSpaceRelease(color);if(provider)CGDataProviderRelease(provider);}
};
inline Code encodeScreenshotPixels(const NativeValue &frame,const uint8_t *pixels,int row,size_t length,const ScreenshotPlan &plan,
    std::shared_ptr<TLinkImageCharge> charge,ScreenshotValue &out,const Stop &stop){
    @autoreleasepool{@try{try{
        if(!stop)return Code::Cancelled;
        Code code=stop();if(code!=Code::OK)return code;
        Region roi;const size_t required=screenshotWorkBytes(frame,plan);
        if(!required||!resolveScreenshotRegion(frame,plan,roi))return Code::InvalidArgument;
        if(!charge||charge->bytes()<required)return Code::Busy;
        if(!pixels||!colorGeometry(frame,row,length))return Code::BackendUnavailable;
        const auto budget=TLinkCurrentNativeBudget();
        ScreenshotConsumer state(budget);ScreenshotCGHandles handles;
        // Native immutable snapshot owns the provider bytes until all handles retire.
        handles.provider=CGDataProviderCreateWithData(nullptr,pixels,size_t(row)*size_t(frame.height),[](void *,const void *,size_t){});
        handles.color=CGColorSpaceCreateDeviceRGB();
        if(!handles.provider||!handles.color)return Code::BackendUnavailable;
        const auto format=frame.format==Format::BGRA?
            CGBitmapInfo(kCGBitmapByteOrder32Little|kCGImageAlphaNoneSkipFirst):CGBitmapInfo(kCGBitmapByteOrder32Big|kCGImageAlphaNoneSkipLast);
        handles.full=CGImageCreate(frame.width,frame.height,8,32,row,handles.color,format,handles.provider,nullptr,false,kCGRenderingIntentDefault);
        if(!handles.full)return Code::BackendUnavailable;
        CGImageRef source=handles.full;
        if(roi.x||roi.y||roi.width!=frame.width||roi.height!=frame.height){
            handles.crop=CGImageCreateWithImageInRect(handles.full,CGRectMake(roi.x,roi.y,roi.width,roi.height));source=handles.crop;
        }
        if(!source||CGImageGetWidth(source)!=size_t(roi.width)||CGImageGetHeight(source)!=size_t(roi.height))return Code::BackendUnavailable;
        code=stop();if(code!=Code::OK)return code;
        state.bytes.reserve(std::min(MaxScreenshotBytes,std::max(size_t(65536),size_t(roi.width)*size_t(roi.height)*4+4096)));
        const CGDataConsumerCallbacks callbacks={ScreenshotConsumer::put,nullptr};
        handles.consumer=CGDataConsumerCreate(&state,&callbacks);if(!handles.consumer)return Code::BackendUnavailable;
        const bool jpeg=plan.format==ScreenshotFormat::JPEG;
        handles.destination=CGImageDestinationCreateWithDataConsumer(handles.consumer,jpeg?CFSTR("public.jpeg"):CFSTR("public.png"),1,nullptr);
        if(!handles.destination)return Code::BackendUnavailable;
        NSDictionary *options=jpeg?@{(__bridge NSString *)kCGImageDestinationLossyCompressionQuality:@(double(plan.quality)/100.0)}:@{};
        CGImageDestinationAddImage(handles.destination,source,(__bridge CFDictionaryRef)options);
        const bool finalized=CGImageDestinationFinalize(handles.destination);handles.finish();
        code=stop();if(code!=Code::OK)return code;
        const Code encodedFailure=state.failure.load();if(encodedFailure!=Code::OK)return encodedFailure;
        if(!finalized||!screenshotSignature(state.bytes.data(),state.bytes.size(),plan.format,roi.width,roi.height))return Code::BackendUnavailable;
        // Confirm the emitted format, single upright image and exact pixel extent using the native metadata decoder.
        {Image::Source verified;const auto inspected=Image::inspect(state.bytes.data(),state.bytes.size(),jpeg?Image::Encoding::JPEG:Image::Encoding::PNG,verified,stop);
            if(inspected!=Code::OK)return inspected==Code::InvalidArgument?Code::BackendUnavailable:inspected;
            if(verified.width!=size_t(roi.width)||verified.height!=size_t(roi.height))return Code::BackendUnavailable;}
        code=stop();if(code!=Code::OK)return code;
        ScreenshotValue pending;pending.width=roi.width;pending.height=roi.height;pending.format=plan.format;
        pending.charge=std::move(charge);pending.bytes.swap(state.bytes);
        if(!validScreenshotValue(frame,plan,pending))return Code::BackendUnavailable;
        out=std::move(pending);return Code::OK;
    }catch(...){return Code::BackendUnavailable;}}
    @catch(__unused NSException *exception){return Code::BackendUnavailable;}}
}
}}
