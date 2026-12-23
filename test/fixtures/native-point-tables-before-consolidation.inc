// Frozen from 517d4da6. Complete request plans and preceding allocation order.
namespace PriorPointTables {
struct TLinkNativeColorPointsRequest {
    std::vector<TLinkColorPoint> points;
    size_t pointCount=0,tableUnits=0,toleranceUnits=6;
    int mode=1;
    double tolerance=0;
    bool tableValid=true,toleranceValid=true;
    void append(double x,double y,int red,int green,int blue){
        char xs[384],ys[384];TLinkColorPoint point={0,0,red,green,blue};
        const bool xf=TLinkNativeDecimal(xs,sizeof(xs),0,x),yf=TLinkNativeDecimal(ys,sizeof(ys),0,y);
        const bool xv=xf&&TLinkColorInt(xs,point.dx),yv=yf&&TLinkColorInt(ys,point.dy);
        tableValid=tableValid&&xv&&yv&&TLinkColorRGB(red)&&TLinkColorRGB(green)&&TLinkColorRGB(blue);
        const size_t extra=(xf?std::strlen(xs):0)+(yf?std::strlen(ys):0)+8+
            TLinkNativeIntegerBytes(red)+TLinkNativeIntegerBytes(green)+TLinkNativeIntegerBytes(blue)+(pointCount?1:0);
        tableUnits=tableUnits>131072||extra>131072-tableUnits?131073:tableUnits+extra;
        if(points.size()<512)points.push_back(point);
        if(pointCount<513)++pointCount;
    }
};
struct TLinkNativeFrameColorsRequest {
    TLinkNativeFramePickRequest frame;
    std::vector<TLinkColorPoint> points;
    size_t pointCount=0,tableUnits=0,toleranceUnits=6;
    int mode=1;
    double tolerance=0;
    bool tableValid=true,toleranceValid=true;
    void append(double x,double y,int red,int green,int blue) {
        char xs[384],ys[384];TLinkColorPoint point={0,0,red,green,blue};
        const bool xf=TLinkNativeDecimal(xs,sizeof(xs),0,x),yf=TLinkNativeDecimal(ys,sizeof(ys),0,y);
        const bool xv=xf&&TLinkColorInt(xs,point.dx),yv=yf&&TLinkColorInt(ys,point.dy);
        tableValid=tableValid&&xv&&yv&&TLinkColorRGB(red)&&TLinkColorRGB(green)&&TLinkColorRGB(blue);
        const size_t extra=(xf?std::strlen(xs):0)+(yf?std::strlen(ys):0)+8+
            TLinkFramePickIntegerBytes(red)+TLinkFramePickIntegerBytes(green)+TLinkFramePickIntegerBytes(blue)+(pointCount?1:0);
        tableUnits=tableUnits>32768||extra>32768-tableUnits?32769:tableUnits+extra;
        if(points.size()<512)points.push_back(point);
        if(pointCount<513)++pointCount;
    }
};
struct TLinkNativeFramePickManyRequest {
    TLinkNativeFramePickRequest frame;
    std::vector<TLinkNativeFramePoint> points;
    size_t pointCount=0,tableUnits=0;
    void append(double x,double y) {
        if(pointCount==513&&tableUnits==32769)return;
        size_t xBytes=0,yBytes=0;
        TLinkNativeFramePoint point;point.x=TLinkNativeFrameJSCoordinate(x,&xBytes);point.y=TLinkNativeFrameJSCoordinate(y,&yBytes);
        // Keep complete JS validation outside this bounded plan. Count/byte failures remain lazy.
        size_t extra=xBytes+1+yBytes+(pointCount?1:0);
        tableUnits=tableUnits>32768||extra>32768-tableUnits?32769:tableUnits+extra;
        if(points.size()<512)points.push_back(point);
        if(pointCount<513)++pointCount;
    }
};
template<class Allocator>
void appendColorBefore(std::vector<TLinkColorPoint,Allocator> &points,size_t &pointCount,
                       size_t &tableUnits,bool &tableValid,double x,double y,int red,int green,int blue) {
        char xs[384],ys[384];TLinkColorPoint point={0,0,red,green,blue};
        const bool xf=TLinkNativeDecimal(xs,sizeof(xs),0,x),yf=TLinkNativeDecimal(ys,sizeof(ys),0,y);
        const bool xv=xf&&TLinkColorInt(xs,point.dx),yv=yf&&TLinkColorInt(ys,point.dy);
        tableValid=tableValid&&xv&&yv&&TLinkColorRGB(red)&&TLinkColorRGB(green)&&TLinkColorRGB(blue);
        const size_t extra=(xf?std::strlen(xs):0)+(yf?std::strlen(ys):0)+8+
            TLinkNativeIntegerBytes(red)+TLinkNativeIntegerBytes(green)+TLinkNativeIntegerBytes(blue)+(pointCount?1:0);
        tableUnits=tableUnits>131072||extra>131072-tableUnits?131073:tableUnits+extra;
        if(points.size()<512)points.push_back(point);
        if(pointCount<513)++pointCount;
}
}
