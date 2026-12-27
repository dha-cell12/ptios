// SDK-only immutable template: same grayscale decoder and native compute/memory
// ledger as legacy Root images, but no globally guessable image ID or eviction.
#include "../shared/jsruntime/TLinkJSImageDarwin.h"
TLinkJSSDK::Image::Code decodeSDKOwnedRootImage(const uint8_t *bytes,size_t length,
    TLinkJSSDK::Image::Encoding encoding,TLinkJSSDK::Image::Payload &out,const TLinkJSSDK::Image::Stop &stop){
    using namespace TLinkJSSDK::Image;
    @try{try{
        TLinkImageWork work(gImageCompute);if(!work)return Code::Busy;
        Source source;Code code=inspect(bytes,length,encoding,source,stop);if(code!=Code::OK)return code;
        auto staging=zx_reservePayload(TLinkImageKind::Image,source.pixels*4);if(!staging)return Code::Busy;
        auto charge=zx_reservePayload(TLinkImageKind::Image,source.pixels);if(!charge)return Code::Busy;
        cv::Mat input(1,int(length),CV_8UC1,const_cast<uint8_t *>(bytes));
        cv::Mat gray=cv::imdecode(input,IMREAD_GRAYSCALE);
        if(gray.empty()||gray.cols!=int(source.width)||gray.rows!=int(source.height)||gray.type()!=CV_8UC1||!gray.isContinuous()||gray.step[0]!=source.width)return Code::BackendUnavailable;
        code=stop();if(code!=Code::OK)return code;
        auto image=std::make_shared<ZXImageObject>();
        image->charge=std::move(charge);image->gray=std::move(gray);image->w=image->gray.cols;image->h=image->gray.rows;
        image->createdAtMs=zx_nowMs();image->ttlMs=0;
        out=Payload{image->w,image->h,Format::Gray,std::move(image)};return Code::OK;
    }catch(...){return Code::BackendUnavailable;}}
    @catch(__unused NSException *exception){return Code::BackendUnavailable;}
}
