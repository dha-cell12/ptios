// Frozen complete scan adapters from 9fcf9c6b; request seam only for deterministic work/stop/fault traces.
namespace PriorColorScan {
inline bool TLinkColorMatch(int r,int g,int b,const TLinkColorPoint &target,int mode,double value){
    int dr=std::abs(r-target.r),dg=std::abs(g-target.g),db=std::abs(b-target.b);
    if(mode==1){int dev=static_cast<int>(value);return dr<=dev&&dg<=dev&&db<=dev;}
    return 1.0-(double(dr)+dg+db)/(3.0*255.0)>=value;
}
template<class Request>
inline TLinkColorScan TLinkColorRangeScan(const uint8_t *rgba,int width,int height,int skip,const TLinkColorPoint &low,const TLinkColorPoint &high,Request &request,TLinkColorResult &out){
    const int64_t step=int64_t(skip)+1;
    for(int64_t y=0;y<height;y+=step){if(request.stopped())return TLinkColorScan::Stopped;
        for(int64_t x=0;x<width;x+=step){if(!request.consume())return TLinkColorScan::Stopped;
            const uint8_t *p=rgba+(size_t(y)*width+size_t(x))*4;
            if(p[0]>=low.r&&p[0]<=high.r&&p[1]>=low.g&&p[1]<=high.g&&p[2]>=low.b&&p[2]<=high.b){out.x=int(x);out.y=int(y);out.r=p[0];out.g=p[1];out.b=p[2];return request.stopped()?TLinkColorScan::Stopped:TLinkColorScan::Match;}
        }
    }return request.stopped()?TLinkColorScan::Stopped:TLinkColorScan::NoMatch;
}
template<class Request>
inline TLinkColorScan TLinkColorMultiScan(const uint8_t *rgba,int width,const TLinkColorRect &crop,const TLinkColorRect &anchors,const std::vector<TLinkColorPoint> &points,int mode,double value,int skip,Request &request,TLinkColorResult &out){
    const int64_t step=int64_t(skip)+1;
    for(int64_t y=anchors.y;y<int64_t(anchors.y)+anchors.height;y+=step){if(request.stopped())return TLinkColorScan::Stopped;
        for(int64_t x=anchors.x;x<int64_t(anchors.x)+anchors.width;x+=step){bool match=true;
            for(const auto &p:points){if(!request.consume())return TLinkColorScan::Stopped;
                const size_t lx=size_t(x+p.dx-crop.x),ly=size_t(y+p.dy-crop.y);const uint8_t *pixel=rgba+(ly*width+lx)*4;
                if(!PriorColorScan::TLinkColorMatch(pixel[0],pixel[1],pixel[2],p,mode,value)){match=false;break;}
            }
            if(match){out.x=int(x);out.y=int(y);return request.stopped()?TLinkColorScan::Stopped:TLinkColorScan::Match;}
        }
    }return request.stopped()?TLinkColorScan::Stopped:TLinkColorScan::NoMatch;
}
template<class Request>
inline TLinkFrameSearchStatus TLinkFrameSearchScan(const uint8_t *bgra,int sw,int sh,size_t stride,double scale,
        const TLinkNativeFrameSearchRequest &r,Request &request,TLinkNativeFrameSearchValue &out) {
    int x=0,y=0,w=0,h=0;
    if(!TLinkFrameColorCoordinate(r.x,scale,r.frame.pointCoord,x)||!TLinkFrameColorCoordinate(r.y,scale,r.frame.pointCoord,y)||
       !TLinkFrameColorCoordinate(r.width,scale,r.frame.pointCoord,w)||!TLinkFrameColorCoordinate(r.height,scale,r.frame.pointCoord,h))return TLinkFrameSearchStatus::CoordinateInvalid;
    TLinkColorRect region;
    if(!TLinkImageClipRegion(sw,sh,x,y,w,h,true,region))return TLinkFrameSearchStatus::CoordinateInvalid;
    x=region.x;y=region.y;w=region.width;h=region.height;
    out.x=out.y=out.red=out.green=out.blue=-1;
    const int step=r.skip+1;
    for(int cy=0;cy<h;cy+=step){
        if(request.stopped())return TLinkFrameSearchStatus::Stopped;
        const uint8_t *row=bgra+size_t(y+cy)*stride;
        for(int cx=0;cx<w;cx+=step){
            if(!request.consume())return TLinkFrameSearchStatus::Stopped;
            const uint8_t *p=row+size_t(x+cx)*4;const int b=p[0],g=p[1],red=p[2];
            if(red>=r.redMin&&red<=r.redMax&&g>=r.greenMin&&g<=r.greenMax&&b>=r.blueMin&&b<=r.blueMax){
                out.x=x+cx;out.y=y+cy;out.red=red;out.green=g;out.blue=b;return TLinkFrameSearchStatus::Done;
            }
        }
    }
    return TLinkFrameSearchStatus::Done;
}
template<class Request>
inline bool TLinkFrameMultiScan(const uint8_t *bgra,int sw,int sh,size_t stride,const TLinkColorRect &region,
        const std::vector<TLinkColorPoint> &points,int mode,double tolerance,int skip,Request &request,TLinkNativeFrameMultiValue &out){
    out.x=out.y=-1;TLinkColorRect anchors,crop;
    if(!TLinkColorAnchors(sw,sh,region,points,anchors,crop))return true;
    const int step=skip+1;
    for(int y=anchors.y;y<anchors.y+anchors.height;y+=step){
        if(request.stopped())return false;
        for(int x=anchors.x;x<anchors.x+anchors.width;x+=step){bool matched=true;
            for(const auto &point:points){
                if(!request.consume())return false;
                const uint8_t *p=bgra+size_t(y+point.dy)*stride+size_t(x+point.dx)*4;
                if(!PriorColorScan::TLinkColorMatch(p[2],p[1],p[0],point,mode,tolerance)){matched=false;break;}
            }
            if(matched){out.x=x;out.y=y;return true;}
        }
    }
    return true;
}
template<class Request>
inline bool TLinkNativeColorPointsCompare(const uint8_t *rgba,int stridePixels,const TLinkColorRect &crop,
        const std::vector<TLinkColorPoint> &points,int mode,double tolerance,Request &request,bool &matched){
    matched=true;
    for(const auto &p:points){
        if(!request.consume())return false;
        const uint8_t *pixel=rgba+(size_t(p.dy-crop.y)*size_t(stridePixels)+size_t(p.dx-crop.x))*4;
        if(!PriorColorScan::TLinkColorMatch(pixel[0],pixel[1],pixel[2],p,mode,tolerance)){matched=false;return true;}
    }
    return true;
}
template<class Request>
inline bool TLinkFrameColorsEvaluate(const uint8_t *bgra,int sw,int sh,size_t stride,double scale,
        const std::vector<TLinkColorPoint> &points,bool pointCoord,int mode,double tolerance,Request &request,bool &matched){
    matched=true;
    for(const auto &point:points){
        int x=0,y=0;
        if(!TLinkFrameColorCoordinate(point.dx,scale,pointCoord,x)||!TLinkFrameColorCoordinate(point.dy,scale,pointCoord,y)||x<0||y<0||x>=sw||y>=sh){matched=false;return true;}
        if(!request.consume())return false;
        const uint8_t *p=bgra+size_t(y)*stride+size_t(x)*4;
        if(!PriorColorScan::TLinkColorMatch(p[2],p[1],p[0],point,mode,tolerance)){matched=false;return true;}
    }
    return true;
}
static BOOL TLinkColorMatches(int r, int g, int b, int tr, int tg, int tb, int mode, double value)
{
    int dr = abs(r - tr);
    int dg = abs(g - tg);
    int db = abs(b - tb);
    if (mode == 1) {
        int dev = (int)value;
        return dr <= dev && dg <= dev && db <= dev;
    }
    double similarity = 1.0 - ((double)dr + (double)dg + (double)db) / (3.0 * 255.0);
    return similarity >= value;
}
}
