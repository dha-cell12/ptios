#ifndef TLINK_OCR_FRAME_TRANSPORT_H
#define TLINK_OCR_FRAME_TRANSPORT_H
#include "TLinkOCRPolicy.h"
#include <cstdint>
#include <cstddef>
#include <cstring>

// Internal worker protocol; never accepts paths or frame IDs in another process.
namespace TLinkOCRFrameTransport {
enum : uint32_t { Magic=0x3146434f, Version=1, Gray8=1, HeaderBytes=48,
    MaxMetadata=8192, MaxResult=1024*1024 };
enum : int { InputFD=198, OutputFD=199 };
struct Header {
    uint32_t width=0,height=0,stride=0,metadata=0,pixels=0;
    uint64_t ageMs=0,prepareNs=0;
};
inline bool valid(const Header &h,uint64_t fileBytes) {
    TLinkOCRImagePlan plan;
    return h.metadata&&h.metadata<=MaxMetadata&&h.stride==h.width&&
        TLinkOCRPlanImage(h.width,h.height,1,false,plan)&&h.pixels==plan.pixels&&
        fileBytes==uint64_t(HeaderBytes)+h.metadata+h.pixels;
}
inline void put(uint8_t *p,uint64_t value,unsigned n){for(unsigned i=0;i<n;++i)p[i]=uint8_t(value>>(i*8));}
inline uint64_t get(const uint8_t *p,unsigned n){uint64_t v=0;for(unsigned i=0;i<n;++i)v|=uint64_t(p[i])<<(i*8);return v;}
inline void encode(const Header &h,uint8_t (&out)[HeaderBytes]) {
    const uint32_t fields[]={Magic,Version,h.width,h.height,h.stride,Gray8,h.metadata,h.pixels};
    for(unsigned i=0;i<8;++i)put(out+4*i,fields[i],4);
    put(out+32,h.ageMs,8);put(out+40,h.prepareNs,8);
}
inline bool decode(const void *data,size_t length,uint64_t fileBytes,Header &h) {
    h=Header();if(!data||length!=HeaderBytes)return false;
    const auto p=static_cast<const uint8_t *>(data);
    if(get(p,4)!=Magic||get(p+4,4)!=Version||get(p+20,4)!=Gray8)return false;
    h.width=uint32_t(get(p+8,4));h.height=uint32_t(get(p+12,4));h.stride=uint32_t(get(p+16,4));
    h.metadata=uint32_t(get(p+24,4));h.pixels=uint32_t(get(p+28,4));h.ageMs=get(p+32,8);h.prepareNs=get(p+40,8);
    return valid(h,fileBytes);
}
struct Region {int x=0,y=0,width=0,height=0;};
// Rootfull OCR clamp semantics: clamp origin, then nonpositive/oversized extent
// means the remaining image. Convert all four values using the stored scale.
inline bool region(int fw,int fh,double scale,bool point,int x,int y,int w,int h,Region &out) {
    out=Region();if(fw<=0||fh<=0||fw>8192||fh>8192||!std::isfinite(scale)||scale<=0)return false;
    const double factor=point?scale:1.0;
    const double values[]={x*factor,y*factor,w*factor,h*factor};int v[4];
    for(unsigned i=0;i<4;++i){if(!std::isfinite(values[i])||values[i]<INT_MIN||values[i]>INT_MAX)return false;v[i]=int(std::llround(values[i]));}
    out.x=std::max(0,std::min(fw-1,v[0]));out.y=std::max(0,std::min(fh-1,v[1]));
    out.width=v[2]<=0||int64_t(out.x)+v[2]>fw?fw-out.x:v[2];
    out.height=v[3]<=0||int64_t(out.y)+v[3]>fh?fh-out.y:v[3];
    return out.width>0&&out.height>0;
}
// Strict integer parsing prevents NSString intValue truncation/wrap at ingress.
inline bool integer(const char *s,int64_t low,int64_t high,int64_t &out) {
    if(!s||!*s)return false;
    bool negative=*s=='-';if(negative)++s;if(!*s)return false;
    uint64_t value=0,limit=negative?uint64_t(-(low+1))+1:uint64_t(high);
    for(;*s;++s){if(*s<'0'||*s>'9')return false;unsigned d=unsigned(*s-'0');if(value>limit/10||(value==limit/10&&d>limit%10))return false;value=value*10+d;}
    if(negative){if(low>=0||value>uint64_t(INT64_MAX))return false;out=-int64_t(value);}else out=int64_t(value);
    return out>=low&&out<=high;
}
}
#endif
