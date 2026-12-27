// SDK-only immutable color template. Direct existing device RGB rasterizer;
// the legacy UIImage/image-store publication path is unchanged.
#include "../../shared/jsruntime/TLinkJSImageDarwin.h"
#include "../../shared/jsruntime/TLinkJSFrameMatch.h"
struct TLinkSDKImagePayload{
    std::shared_ptr<TLinkImageCharge> charge;
    __strong NSData *rgba=nil;
};
static TLinkJSSDK::Image::Code TLinkSDKDecodeOwnedImage(const uint8_t *bytes,size_t length,
    TLinkJSSDK::Image::Encoding encoding,TLinkJSSDK::Image::Payload &out,const TLinkJSSDK::Image::Stop &stop){
    using namespace TLinkJSSDK::Image;
    @try{try{
        TLinkImageWork work(sTLinkVisionCompute);if(!work)return Code::Busy;
        Source source;Code code=inspect(bytes,length,encoding,source,stop);if(code!=Code::OK)return code;
        auto staging=sTLinkVisionMemory.reserve(TLinkImageKind::Image,(source.width*4+64)*source.height);
        if(!staging)return Code::Busy;
        auto object=std::make_shared<TLinkSDKImagePayload>();
        object->charge=sTLinkVisionMemory.reserve(TLinkImageKind::Image,source.pixels*4);
        if(!object->charge)return Code::Busy;
        CGImageRef decoded=CGImageSourceCreateImageAtIndex(source.value,0,
            (__bridge CFDictionaryRef)@{(__bridge NSString *)kCGImageSourceShouldCache:@NO});
        if(!decoded)return Code::BackendUnavailable;
        int w=0,h=0,row=0;
        @try{
            if(CGImageGetWidth(decoded)!=source.width||CGImageGetHeight(decoded)!=source.height||
                CGImageGetBitsPerComponent(decoded)>8||CGImageGetBytesPerRow(decoded)>source.width*4+64)
                return Code::BackendUnavailable;
            code=stop();if(code!=Code::OK)return code;
            object->rgba=TLinkRGBADataFromCGImage(decoded,&w,&h,&row);
        }@finally{CGImageRelease(decoded);}
        if(!object->rgba||w!=int(source.width)||h!=int(source.height)||row!=w*4||
            object->rgba.length!=source.pixels*4)return Code::BackendUnavailable;
        code=stop();if(code!=Code::OK)return code;
        out=Payload{w,h,Format::RGBA,object,static_cast<const uint8_t *>(object->rgba.bytes),size_t(row),object->rgba.length};
        return Code::OK;
    }catch(...){return Code::BackendUnavailable;}}
    @catch(__unused NSException *exception){return Code::BackendUnavailable;}
}
