#ifndef TLINK_COLOR_PIXELS_H
#define TLINK_COLOR_PIXELS_H
#include <cstddef>
#include <cstdint>
#include <cmath>
#include <cstdlib>
#include <vector>

struct TLinkColorPoint {int dx,dy,r,g,b;};
struct TLinkColorRect {int x=0,y=0,width=0,height=0;};
struct TLinkColorResult {int x=0,y=0,r=0,g=0,b=0;};
inline bool TLinkColorMode(int mode,double value){return std::isfinite(value)&&value>=0&&((mode==0&&value<=1)||(mode==1&&value<=255));}
inline bool TLinkColorRGB(int value){return value>=0&&value<=255;}
inline bool TLinkColorMatch(int r,int g,int b,const TLinkColorPoint &target,int mode,double value){
    int dr=std::abs(r-target.r),dg=std::abs(g-target.g),db=std::abs(b-target.b);
    if(mode==1){int dev=static_cast<int>(value);return dr<=dev&&dg<=dev&&db<=dev;}
    return 1.0-(double(dr)+dg+db)/(3.0*255.0)>=value;
}
enum class TLinkColorScan {Match,NoMatch,Stopped};
// Immutable pixels only. Adapters own geometry/table admission, memory and task policy.
struct TLinkColorPixelView {
    const uint8_t *bytes;
    size_t stride;
    int originX,originY;
    TLinkColorPixelView(const uint8_t *data,size_t rowBytes,int x=0,int y=0):bytes(data),stride(rowBytes),originX(x),originY(y){}
    const uint8_t *at(int64_t x,int64_t y)const{
        return bytes+size_t(y-originY)*stride+size_t(x-originX)*4;
    }
};
// Channel order is compile-time; terminal checks retain each caller's historical
// stop/publication semantics. Output is touched only on a hit, before that check.
template<unsigned Red,unsigned Blue,bool CheckTerminal,class Request>
inline TLinkColorScan TLinkColorRangePixels(const TLinkColorPixelView &image,const TLinkColorRect &region,int skip,
        const TLinkColorPoint &low,const TLinkColorPoint &high,Request &request,TLinkColorResult &out){
    static_assert((Red==0&&Blue==2)||(Red==2&&Blue==0),"RGBA or BGRA");
    const int64_t step=int64_t(skip)+1;
    for(int64_t y=region.y;y<int64_t(region.y)+region.height;y+=step){
        if(request.stopped())return TLinkColorScan::Stopped;
        for(int64_t x=region.x;x<int64_t(region.x)+region.width;x+=step){
            if(!request.consume())return TLinkColorScan::Stopped;
            const uint8_t *p=image.at(x,y);
            if(p[Red]>=low.r&&p[Red]<=high.r&&p[1]>=low.g&&p[1]<=high.g&&p[Blue]>=low.b&&p[Blue]<=high.b){
                out.x=int(x);out.y=int(y);out.r=p[Red];out.g=p[1];out.b=p[Blue];
                return CheckTerminal&&request.stopped()?TLinkColorScan::Stopped:TLinkColorScan::Match;
            }
        }
    }
    return CheckTerminal&&request.stopped()?TLinkColorScan::Stopped:TLinkColorScan::NoMatch;
}
template<unsigned Red,unsigned Blue,bool CheckTerminal,class Request>
inline TLinkColorScan TLinkColorMultiPixels(const TLinkColorPixelView &image,const TLinkColorRect &anchors,
        const std::vector<TLinkColorPoint> &points,int mode,double tolerance,int skip,Request &request,TLinkColorResult &out){
    static_assert((Red==0&&Blue==2)||(Red==2&&Blue==0),"RGBA or BGRA");
    const int64_t step=int64_t(skip)+1;
    for(int64_t y=anchors.y;y<int64_t(anchors.y)+anchors.height;y+=step){
        if(request.stopped())return TLinkColorScan::Stopped;
        for(int64_t x=anchors.x;x<int64_t(anchors.x)+anchors.width;x+=step){bool matched=true;
            for(const auto &point:points){
                if(!request.consume())return TLinkColorScan::Stopped;
                const uint8_t *p=image.at(x+point.dx,y+point.dy);
                if(!TLinkColorMatch(p[Red],p[1],p[Blue],point,mode,tolerance)){matched=false;break;}
            }
            if(matched){
                out.x=int(x);out.y=int(y);
                return CheckTerminal&&request.stopped()?TLinkColorScan::Stopped:TLinkColorScan::Match;
            }
        }
    }
    return CheckTerminal&&request.stopped()?TLinkColorScan::Stopped:TLinkColorScan::NoMatch;
}
// Coordinate conversion/refusal runs before consume, as on frame-backed callers.
template<unsigned Red,unsigned Blue,class Request,class Coordinate>
inline bool TLinkColorPointsPixels(const TLinkColorPixelView &image,const std::vector<TLinkColorPoint> &points,
        int mode,double tolerance,Request &request,bool &matched,Coordinate coordinate){
    static_assert((Red==0&&Blue==2)||(Red==2&&Blue==0),"RGBA or BGRA");
    matched=true;
    for(const auto &point:points){int x=0,y=0;
        if(!coordinate(point,x,y)){matched=false;return true;}
        if(!request.consume())return false;
        const uint8_t *p=image.at(x,y);
        if(!TLinkColorMatch(p[Red],p[1],p[Blue],point,mode,tolerance)){matched=false;return true;}
    }
    return true;
}
#endif
