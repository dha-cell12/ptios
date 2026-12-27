// SDK-only immutable color template. Use the same device-RGB/BGRA renderer
// as the Root frame store. The legacy OpenCV grayscale image decoder is unchanged.
#include "../shared/jsruntime/TLinkJSImageDarwin.h"
#include "../shared/jsruntime/TLinkJSFrameCrop.h"
struct SDKRootImagePayload{
    std::shared_ptr<TLinkImageCharge> charge;
    std::vector<uint8_t> bgra;
};
TLinkJSSDK::Image::Code decodeSDKOwnedRootImage(const uint8_t *bytes,size_t length,
    TLinkJSSDK::Image::Encoding encoding,TLinkJSSDK::Image::Payload &out,const TLinkJSSDK::Image::Stop &stop){
    using namespace TLinkJSSDK::Image;
    @try{try{
        TLinkImageWork work(gImageCompute);if(!work)return Code::Busy;
        Source source;Code code=inspect(bytes,length,encoding,source,stop);if(code!=Code::OK)return code;
        auto staging=zx_reservePayload(TLinkImageKind::Image,(source.width*4+64)*source.height);if(!staging)return Code::Busy;
        auto image=std::make_shared<SDKRootImagePayload>();
        image->charge=zx_reservePayload(TLinkImageKind::Image,source.pixels*4);if(!image->charge)return Code::Busy;
        CGImageRef decoded=CGImageSourceCreateImageAtIndex(source.value,0,
            (__bridge CFDictionaryRef)@{(__bridge NSString *)kCGImageSourceShouldCache:@(false)});
        if(!decoded)return Code::BackendUnavailable;
        TLinkCaptureOwnership::Scoped<CGImageRef,decltype(&CGImageRelease)> decodedOwner(decoded,&CGImageRelease);
        if(CGImageGetWidth(decoded)!=source.width||CGImageGetHeight(decoded)!=source.height||
            CGImageGetBitsPerComponent(decoded)>8||CGImageGetBytesPerRow(decoded)>source.width*4+64)return Code::BackendUnavailable;
        code=stop();if(code!=Code::OK)return code;
        int w=0,h=0,row=0;
        if(!zx_renderBGRAFromCGImage(decoded,image->bgra,&w,&h,&row)||w!=int(source.width)||h!=int(source.height)||
            row!=w*4||image->bgra.size()!=source.pixels*4)return Code::BackendUnavailable;
        decodedOwner.reset(nullptr);
        code=stop();if(code!=Code::OK)return code;
        out=Payload{w,h,Format::BGRA,image,image->bgra.data(),size_t(row),image->bgra.size()};return Code::OK;
    }catch(...){return Code::BackendUnavailable;}}
    @catch(__unused NSException *exception){return Code::BackendUnavailable;}
}

// S3l: exact independent BGRA image from the current native frame; no screen read.
TLinkJSSDK::Frame::Code cropSDKOwnedRootFrameImage(const TLinkNativeFrameCaptureRequest &owner,
    const TLinkJSSDK::Frame::NativeValue &expected,const TLinkJSSDK::Frame::Region &region,
    TLinkJSSDK::Image::Payload &out,const TLinkJSSDK::Frame::Stop &stop){
    using namespace TLinkJSSDK::Frame;
    if(!validCrop(expected,region))return Code::InvalidArgument;
    if(!stop)return Code::Cancelled;
    Code code=stop();if(code!=Code::OK)return code;
    TLinkImageWork work(gImageCompute);if(!work)return Code::Busy;
    ZXFrameRef frame;code=zx_sdkOwnedFrame(owner,expected,frame,stop);if(code!=Code::OK)return code;
    const size_t row=size_t(region.width)*4,length=row*size_t(region.height);
    auto image=std::make_shared<SDKRootImagePayload>();
    image->charge=zx_reservePayload(TLinkImageKind::Image,length);if(!image->charge)return Code::Busy;
    image->bgra.resize(length);
    code=copyCropPixels(expected,frame->bgra.data(),frame->bytesPerRow,frame->bgra.size(),region,image->bgra.data(),length,stop);
    if(code!=Code::OK)return code;
    ZXFrameRef current;code=zx_sdkOwnedFrame(owner,expected,current,stop);if(code!=Code::OK)return code;
    if(current!=frame)return Code::ContextChanged;
    code=zx_sdkOwnedFrameFinal(expected,frame);if(code!=Code::OK)return code;
    out=TLinkJSSDK::Image::Payload{region.width,region.height,TLinkJSSDK::Image::Format::BGRA,image,image->bgra.data(),row,length};
    return Code::OK;
}
