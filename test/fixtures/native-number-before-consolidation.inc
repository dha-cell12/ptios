// Frozen numeric/counting implementations from e5101c36. Test-only oracle.
namespace PriorNativeNumber {
// One immutable C numeric locale per process; no per-call locale creation.
#ifdef _WIN32
inline _locale_t TLinkNativeNumberLocale(){static _locale_t value=_create_locale(LC_NUMERIC,"C");return value;}
#elif defined(__APPLE__)
inline locale_t TLinkNativeNumberLocale(){static locale_t value=newlocale(LC_NUMERIC_MASK,"C",nullptr);return value;}
#endif
inline bool TLinkNativeDecimal(char *out,size_t size,int precision,double value) {
#ifdef _WIN32
    const auto locale=TLinkNativeNumberLocale();
    if(!locale)return false;
    const int count=_snprintf_s_l(out,size,_TRUNCATE,"%.*f",locale,precision,value);
#elif defined(__APPLE__)
    const auto locale=TLinkNativeNumberLocale();
    if(!locale)return false;
    const int count=snprintf_l(out,size,locale,"%.*f",precision,value);
#else
    // Portable non-Apple test hosts: honor the usual C numeric locale. Production
    // Darwin and Windows test paths above use an explicit immutable locale.
    const int count=std::snprintf(out,size,"%.*f",precision,value);
#endif
    return count>0&&size_t(count)<size;
}
inline double TLinkNativeTouchJSNumber(double value,bool narrow,size_t *encodedBytes=nullptr) {
    if(encodedBytes)*encodedBytes=0;
    if(!std::isfinite(value))return value;
    char text[384];if(!TLinkNativeDecimal(text,sizeof(text),2,value))return NAN;
    if(encodedBytes)*encodedBytes=std::strlen(text);
#ifdef _WIN32
    const auto locale=TLinkNativeNumberLocale();if(!locale)return NAN;
    return narrow?double(_strtof_l(text,nullptr,locale)):_strtod_l(text,nullptr,locale);
#elif defined(__APPLE__)
    const auto locale=TLinkNativeNumberLocale();if(!locale)return NAN;
    return narrow?double(strtof_l(text,nullptr,locale)):strtod_l(text,nullptr,locale);
#else
    return narrow?double(std::strtof(text,nullptr)):std::strtod(text,nullptr);
#endif
}
inline double TLinkNativeFrameJSCoordinate(double value,size_t *bytes=nullptr) {
    if(bytes)*bytes=0;
    if(!std::isfinite(value))return NAN;
    char text[384];if(!TLinkNativeDecimal(text,sizeof(text),0,value))return NAN;
    if(bytes)*bytes=std::strlen(text);
#ifdef _WIN32
    return _strtod_l(text,nullptr,TLinkNativeNumberLocale());
#elif defined(__APPLE__)
    return strtod_l(text,nullptr,TLinkNativeNumberLocale());
#else
    return std::strtod(text,nullptr);
#endif
}
inline size_t TLinkFramePickIntegerBytes(int value) {
    uint32_t magnitude=value<0?0U-uint32_t(value):uint32_t(value);size_t bytes=value<0?2:1;
    while(magnitude>=10){magnitude/=10;++bytes;}return bytes;
}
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
        const auto integerUnits=[](int v)->size_t{char text[32];const int length=std::snprintf(text,sizeof(text),"%d",v);return size_t(length);};
        const size_t extra=(xf?std::strlen(xs):0)+(yf?std::strlen(ys):0)+8+
            integerUnits(red)+integerUnits(green)+integerUnits(blue)+(pointCount?1:0);
        tableUnits=tableUnits>131072||extra>131072-tableUnits?131073:tableUnits+extra;
        if(points.size()<512)points.push_back(point);
        if(pointCount<513)++pointCount;
    }
};
inline bool TLinkNativeColorPointsParameters(const TLinkNativeColorPointsRequest &r){return r.toleranceValid&&TLinkColorMode(r.mode,r.tolerance);}
inline bool TLinkNativeColorPointsInputFits(const TLinkNativeColorPointsRequest &r){
    // Task 28 + action 2 + three ;; separators, table, mode and tolerance. All fields are ASCII.
    char text[32];const int length=std::snprintf(text,sizeof(text),"%d",r.mode);const size_t fixed=9+size_t(length);
    return r.tableUnits<=8192-fixed&&r.toleranceUnits<=8192-fixed-r.tableUnits;
}
inline const char *TLinkNativeColorPointsTableError(const TLinkNativeColorPointsRequest &r){
    if(!r.tableUnits||r.tableUnits>131072||r.pointCount>512)return "color_point_table_limit";
    if(!r.tableValid||r.pointCount!=r.points.size())return "color_point_table_invalid";
    return r.points.empty()?"color_point_table_empty":nullptr;
}
inline bool TLinkNativeColorPointsBounds(const std::vector<TLinkColorPoint> &points,int width,int height,TLinkColorRect &crop){
    int minX=width,minY=height,maxX=0,maxY=0;
    for(const auto &p:points){
        if(p.dx<0||p.dy<0||p.dx>=width||p.dy>=height)return false;
        minX=std::min(minX,p.dx);minY=std::min(minY,p.dy);maxX=std::max(maxX,p.dx);maxY=std::max(maxY,p.dy);
    }
    crop.x=minX;crop.y=minY;crop.width=maxX-minX+1;crop.height=maxY-minY+1;return true;
}
// Geometry, full table, crop and point bounds are preflighted by the adapter.
inline bool TLinkNativeColorPointsCompare(const uint8_t *rgba,int stridePixels,const TLinkColorRect &crop,
        const std::vector<TLinkColorPoint> &points,int mode,double tolerance,TLinkColorRequest &request,bool &matched){
    matched=true;
    for(const auto &p:points){
        if(!request.consume())return false;
        const uint8_t *pixel=rgba+(size_t(p.dy-crop.y)*size_t(stridePixels)+size_t(p.dx-crop.x))*4;
        if(!TLinkColorMatch(pixel[0],pixel[1],pixel[2],p,mode,tolerance)){matched=false;return true;}
    }
    return true;
}
struct TLinkNativeColorMultiRequest {
    TLinkNativeColorPointsRequest colors;
    int x=0,y=0,width=0,height=0,skip=0;
    size_t regionUnits=4;
    bool coordinatesValid=true;
    void setRegion(double px,double py,double w,double h){
        char text[384];const double values[]={px,py,w,h};int *dest[]={&x,&y,&width,&height};coordinatesValid=true;regionUnits=0;
        for(unsigned i=0;i<4;++i){
            const bool formatted=std::isfinite(values[i])&&TLinkNativeDecimal(text,sizeof(text),0,values[i]);
            const bool valid=formatted&&TLinkColorInt(text,*dest[i]);coordinatesValid=coordinatesValid&&valid;
            if(formatted)regionUnits+=std::strlen(text);
        }
    }
};
inline bool TLinkNativeColorMultiParameters(const TLinkNativeColorMultiRequest &r){
    return r.coordinatesValid&&r.skip>=0&&TLinkNativeColorPointsParameters(r.colors);
}
inline bool TLinkNativeColorMultiInputFits(const TLinkNativeColorMultiRequest &r){
    // Task 28 + action 3 + eight ;; separators, ROI, table, mode, tolerance, skip; all ASCII.
    char mode[32],skip[32];const int m=std::snprintf(mode,sizeof(mode),"%d",r.colors.mode),s=std::snprintf(skip,sizeof(skip),"%d",r.skip);
    size_t used=19+size_t(m)+size_t(s);
    const size_t units[]={r.regionUnits,r.colors.tableUnits,r.colors.toleranceUnits};
    for(size_t length:units){if(length>8192-used)return false;used+=length;}
    return true;
}
inline bool TLinkNativeFrameImageInputFits(const TLinkNativeFrameImageRequest &r,size_t coordUnits){
    char text[160];const int count=std::snprintf(text,sizeof(text),"%d%d%d%d",r.frameId,r.imageId,r.pixelSkip,r.maxAgeMs);
    size_t used=26+size_t(count);const size_t parts[]={r.regionUnits,r.scalarUnits,coordUnits};
    for(size_t units:parts){if(units>8192-used)return false;used+=units;}return true;
}
inline bool TLinkNativeOCRInputFits(int frameId,int oem,int psm,int scale,int threshold,int age,size_t regionUnits,size_t langUnits,size_t whitelistUnits,size_t coordUnits){
    char text[160];const int count=std::snprintf(text,sizeof(text),"%d%d%d%d%d%d",frameId,oem,psm,scale,threshold,age);
    size_t used=26+size_t(count);const size_t parts[]={regionUnits,langUnits,whitelistUnits,coordUnits};
    for(size_t units:parts){if(units>8192-used)return false;used+=units;}return true;
}
}
