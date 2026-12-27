// SDK-only image payload, not published in legacy global sTLinkImages.
#include "../../shared/jsruntime/TLinkJSImageDarwin.h"
static TLinkJSSDK::Image::Code TLinkSDKDecodeOwnedImage(const uint8_t *bytes,size_t length,
    TLinkJSSDK::Image::Encoding encoding,TLinkJSSDK::Image::Payload &out,const TLinkJSSDK::Image::Stop &stop){
    using namespace TLinkJSSDK::Image;
    @try{try{
        TLinkImageWork work(sTLinkVisionCompute);if(!work)return Code::Busy;
        Source source;Code code=inspect(bytes,length,encoding,source,stop);if(code!=Code::OK)return code;
        // Bound the decoder's retained staging allocation before ImageIO.
        auto staging=sTLinkVisionMemory.reserve(TLinkImageKind::Image,(source.width*4+64)*source.height);
        if(!staging)return Code::Busy;
        CGImageRef decoded=CGImageSourceCreateImageAtIndex(source.value,0,
            (__bridge CFDictionaryRef)@{(__bridge NSString *)kCGImageSourceShouldCache:@NO});
        if(!decoded)return Code::BackendUnavailable;
        UIImage *image=nil;
        @try{
            if(CGImageGetWidth(decoded)!=source.width||CGImageGetHeight(decoded)!=source.height||
                CGImageGetBitsPerComponent(decoded)>8||CGImageGetBytesPerRow(decoded)>source.width*4+64)
                return Code::BackendUnavailable;
            image=[UIImage imageWithCGImage:decoded scale:1 orientation:UIImageOrientationUp];
        }@finally{CGImageRelease(decoded);}
        if(!image||!image.CGImage)return Code::BackendUnavailable;
        code=stop();if(code!=Code::OK)return code;
        TLinkImageObject *object=[TLinkImageObject new];object.image=image;
        if(!TLinkReserveVisionPayload(image,nil,TLinkImageKind::Image,object->payloadCharge))return Code::Busy;
        int width=0,height=0,row=0;
        object.rgbaData=TLinkRGBADataFromImage(image,&width,&height,&row);
        if(!object.rgbaData||width!=int(source.width)||height!=int(source.height)||row!=width*4||
            object.rgbaData.length!=source.pixels*4)return Code::BackendUnavailable;
        code=stop();if(code!=Code::OK)return code;
        // Do not retain ImageIO's potentially lazy source/no-copy backing. Only
        // the independently rendered RGBA belongs to the private resource.
        object.image=nil;image=nil;
        object.width=width;object.height=height;object.bytesPerRow=row;object.createdAtMs=TLinkNowMs();
        out=Payload{width,height,Format::RGBA,std::make_shared<const TLinkImageBox>(object)};return Code::OK;
    }catch(...){return Code::BackendUnavailable;}}
    @catch(__unused NSException *exception){return Code::BackendUnavailable;}
}
