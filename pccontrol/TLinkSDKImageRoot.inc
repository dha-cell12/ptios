// SDK-only immutable color template. Use the same device-RGB/BGRA renderer
// as the Root frame store. The legacy OpenCV grayscale image decoder is unchanged.
#include "../shared/jsruntime/TLinkJSImageDarwin.h"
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
