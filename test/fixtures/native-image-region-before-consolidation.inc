// Frozen from 5ed7f3d4: clipping policies and complete frame scan.
namespace PriorImageRegion {
inline bool TLinkColorRegion(int sw,int sh,int x,int y,int width,int height,bool clamp,TLinkColorRect &out){
    size_t pixels=0;if(!TLinkImagePixels(sw>0?size_t(sw):0,sh>0?size_t(sh):0,8388608,&pixels))return false;
    if(clamp){x=std::max(0,std::min(x,sw-1));y=std::max(0,std::min(y,sh-1));}
    if(x<0||y<0||x>=sw||y>=sh)return false;
    out.x=x;out.y=y;out.width=width<=0?sw-x:std::min(width,sw-x);out.height=height<=0?sh-y:std::min(height,sh-y);return true;
}
inline bool TLinkNativeImageCaptureCrop(int x,int y,int width,int height,int screenWidth,int screenHeight,TLinkNativeImageCrop &out){
    out=TLinkNativeImageCrop{};if(screenWidth<=0||screenHeight<=0)return false;
    x=x<0?0:(x>=screenWidth?screenWidth-1:x);y=y<0?0:(y>=screenHeight?screenHeight-1:y);
    // Remaining extents are positive; avoid overflow in x+width/y+height.
    if(width<=0||width>screenWidth-x)width=screenWidth-x;
    if(height<=0||height>screenHeight-y)height=screenHeight-y;
    out.x=x;out.y=y;out.width=width;out.height=height;return true;
}
inline TLinkFrameSearchStatus TLinkFrameSearchScan(const uint8_t *bgra,int sw,int sh,size_t stride,double scale,
        const TLinkNativeFrameSearchRequest &r,TLinkColorRequest &request,TLinkNativeFrameSearchValue &out) {
    int x=0,y=0,w=0,h=0;
    if(!TLinkFrameColorCoordinate(r.x,scale,r.frame.pointCoord,x)||!TLinkFrameColorCoordinate(r.y,scale,r.frame.pointCoord,y)||
       !TLinkFrameColorCoordinate(r.width,scale,r.frame.pointCoord,w)||!TLinkFrameColorCoordinate(r.height,scale,r.frame.pointCoord,h))return TLinkFrameSearchStatus::CoordinateInvalid;
    if(x<0)x=0;if(y<0)y=0;if(x>=sw)x=sw-1;if(y>=sh)y=sh-1;
    if(w<=0||w>sw-x)w=sw-x;if(h<=0||h>sh-y)h=sh-y;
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
static CGRect TLinkClampRectToImage(CGRect rect, int width, int height)
{
    if (width <= 0 || height <= 0) return CGRectZero;
    int x = (int)rect.origin.x;
    int y = (int)rect.origin.y;
    int w = (int)rect.size.width;
    int h = (int)rect.size.height;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x >= width) x = width - 1;
    if (y >= height) y = height - 1;
    if (w <= 0 || x + w > width) w = width - x;
    if (h <= 0 || y + h > height) h = height - y;
    if (w <= 0 || h <= 0) return CGRectZero;
    return CGRectMake(x, y, w, h);
}
}
