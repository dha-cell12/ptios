#pragma once
#include "TLinkJSFramePixels.h"

namespace TLinkJSSDK { namespace Frame {
// Fixed-size exact RGB SAD: ignore alpha as a separate channel, compare the
// stored premultiplied RGB bytes. No rescale, conversion, allocation or capture.
// Worst-case comparisons are preflighted independently of pruning.
template<bool SameOrder>inline Code matchRGB(const uint8_t *data,size_t stride,const Image::Payload &image,
    const ImagePlan &plan,ImageMatch &out,const Stop &stop){
    const auto &r=plan.region;
    const uint64_t maximum=uint64_t(image.width)*uint64_t(image.height)*765;
    uint64_t best=maximum+1,compared=0;int bx=0,by=0;
    for(int y=r.y;y<=r.y+r.height-image.height;y+=plan.step){
        Code code=stop();if(code!=Code::OK)return code;
        for(int x=r.x;x<=r.x+r.width-image.width;x+=plan.step){
            uint64_t sad=0;
            for(int ty=0;ty<image.height;++ty){
                const uint8_t *a=data+size_t(y+ty)*stride+size_t(x)*4;
                const uint8_t *b=image.bytes+size_t(ty)*image.stride;
                for(int tx=0;tx<image.width;++tx,a+=4,b+=4){
                    if((compared++&1023)==0){code=stop();if(code!=Code::OK)return code;}
                    sad+=uint64_t(std::abs(int(a[0])-int(b[SameOrder?0:2]))+
                        std::abs(int(a[1])-int(b[1]))+std::abs(int(a[2])-int(b[SameOrder?2:0])));
                    if(sad>=best)break;
                }
                if(sad>=best)break;
            }
            if(sad<best){best=sad;bx=x;by=y;}
            if(best==0)break; // first exact hit is globally optimal, row-major tie.
        }
        if(best==0)break;
    }
    const auto code=stop();if(code!=Code::OK)return code;
    if(best>maximum)return Code::BackendUnavailable;
    ImageMatch value;value.scorePermille=int((maximum-best)*1000/maximum);
    value.matched=value.scorePermille>=plan.minScorePermille;
    if(value.matched)value.point={bx,by};
    out=value;return Code::OK;
}
inline Code matchPixels(const NativeValue &frame,const uint8_t *bytes,int stride,size_t length,const Image::Payload &image,
    const ImagePlan &plan,ImageMatch &out,const Stop &stop){
    if(!stop)return Code::Cancelled;
    const Code code=stop();if(code!=Code::OK)return code;
    if(!validImagePlan(frame,image,plan))return Code::InvalidArgument;
    if(!bytes||!colorGeometry(frame,stride,length))return Code::BackendUnavailable;
    const bool same=(frame.format==Format::BGRA)==(image.format==Image::Format::BGRA);
    return same?matchRGB<true>(bytes,size_t(stride),image,plan,out,stop):
        matchRGB<false>(bytes,size_t(stride),image,plan,out,stop);
}
}}
