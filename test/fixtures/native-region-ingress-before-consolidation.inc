// Frozen from 19f5e9a0: complete ROI plans, parameter checks and ingress policies.
namespace PriorRegionIngress {
struct TLinkNativeColorRangeRequest {
    int x=0,y=0,width=0,height=0;
    int redMin=0,redMax=255,greenMin=0,greenMax=255,blueMin=0,blueMax=255,skip=0;
    bool coordinatesValid=true;
    void setRegion(double px,double py,double w,double h){
        char text[384];const double values[]={px,py,w,h};int *dest[]={&x,&y,&width,&height};coordinatesValid=true;
        for(unsigned i=0;i<4;++i){
            const bool valid=std::isfinite(values[i])&&TLinkNativeDecimal(text,sizeof(text),0,values[i])&&TLinkColorInt(text,*dest[i]);
            coordinatesValid=coordinatesValid&&valid;
        }
    }
};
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
struct TLinkNativeFrameSearchRequest {
    TLinkNativeFramePickRequest frame;
    double x=0,y=0,width=0,height=0;
    int redMin=0,redMax=255,greenMin=0,greenMax=255,blueMin=0,blueMax=255,skip=0;
    size_t regionUnits=4;
    void setRegion(double px,double py,double w,double h) {
        size_t units[4]={};
        x=TLinkNativeFrameJSCoordinate(px,&units[0]);y=TLinkNativeFrameJSCoordinate(py,&units[1]);
        width=TLinkNativeFrameJSCoordinate(w,&units[2]);height=TLinkNativeFrameJSCoordinate(h,&units[3]);
        regionUnits=units[0]+units[1]+units[2]+units[3];
    }
};
struct TLinkNativeFrameMultiRequest {
    TLinkNativeFrameColorsRequest colors;
    double x=0,y=0,width=0,height=0;
    size_t regionUnits=4;
    int skip=0;
    void setRegion(double px,double py,double w,double h){
        size_t units[4]={};
        x=TLinkNativeFrameJSCoordinate(px,&units[0]);y=TLinkNativeFrameJSCoordinate(py,&units[1]);
        width=TLinkNativeFrameJSCoordinate(w,&units[2]);height=TLinkNativeFrameJSCoordinate(h,&units[3]);
        regionUnits=units[0]+units[1]+units[2]+units[3];
    }
};
inline bool TLinkNativeColorRangeParameters(const TLinkNativeColorRangeRequest &r){
    return r.coordinatesValid&&r.x>=0&&r.y>=0&&r.x<8192&&r.y<8192&&r.skip>=0&&
        TLinkColorRGB(r.redMin)&&TLinkColorRGB(r.redMax)&&r.redMin<=r.redMax&&
        TLinkColorRGB(r.greenMin)&&TLinkColorRGB(r.greenMax)&&r.greenMin<=r.greenMax&&
        TLinkColorRGB(r.blueMin)&&TLinkColorRGB(r.blueMax)&&r.blueMin<=r.blueMax;
}
inline bool TLinkNativeColorMultiParameters(const TLinkNativeColorMultiRequest &r){
    return r.coordinatesValid&&r.skip>=0&&TLinkNativeColorPointsParameters(r.colors);
}
inline bool TLinkFrameSearchParameters(const TLinkNativeFrameSearchRequest &r) {
    return TLinkFramePickParameters(r.frame)&&std::isfinite(r.x)&&std::isfinite(r.y)&&std::isfinite(r.width)&&std::isfinite(r.height)&&
        std::fabs(r.x)<=double(INT_MAX)-1&&std::fabs(r.y)<=double(INT_MAX)-1&&std::fabs(r.width)<=double(INT_MAX)-1&&std::fabs(r.height)<=double(INT_MAX)-1&&
        TLinkColorRGB(r.redMin)&&TLinkColorRGB(r.redMax)&&r.redMin<=r.redMax&&
        TLinkColorRGB(r.greenMin)&&TLinkColorRGB(r.greenMax)&&r.greenMin<=r.greenMax&&
        TLinkColorRGB(r.blueMin)&&TLinkColorRGB(r.blueMax)&&r.blueMin<=r.blueMax&&r.skip>=0&&r.skip<=1023;
}
inline bool TLinkFrameMultiParameters(const TLinkNativeFrameMultiRequest &r){
    return TLinkFrameColorsParameters(r.colors)&&std::isfinite(r.x)&&std::isfinite(r.y)&&std::isfinite(r.width)&&std::isfinite(r.height)&&
        std::fabs(r.x)<=double(INT_MAX)-1&&std::fabs(r.y)<=double(INT_MAX)-1&&std::fabs(r.width)<=double(INT_MAX)-1&&std::fabs(r.height)<=double(INT_MAX)-1&&r.skip>=0&&r.skip<=1023;
}
inline bool TLinkNativeColorPointsInputFits(const TLinkNativeColorPointsRequest &r){
    // Task 28 + action 2 + three ;; separators, table, mode and tolerance. All fields are ASCII.
    const size_t fixed=9+TLinkNativeIntegerBytes(r.mode);
    return r.tableUnits<=8192-fixed&&r.toleranceUnits<=8192-fixed-r.tableUnits;
}
inline bool TLinkNativeColorMultiInputFits(const TLinkNativeColorMultiRequest &r){
    // Task 28 + action 3 + eight ;; separators, ROI, table, mode, tolerance, skip; all ASCII.
    size_t used=19+TLinkNativeIntegerBytes(r.colors.mode)+TLinkNativeIntegerBytes(r.skip);
    const size_t units[]={r.regionUnits,r.colors.tableUnits,r.colors.toleranceUnits};
    for(size_t length:units){if(length>8192-used)return false;used+=length;}
    return true;
}
inline bool TLinkNativeImageCaptureInputFits(size_t x,size_t y,size_t width,size_t height,size_t owner,size_t limit=8192){
    if(limit<11)return false;size_t used=11;const size_t parts[]={x,y,width,height,owner};
    for(size_t part:parts){if(part>limit-used)return false;used+=part;}return true;
}
inline bool TLinkFrameSearchInputFits(const TLinkNativeFrameSearchRequest &r,size_t coordUnits) {
    // Task 69, mode search_single, 14 ;; separators, 4 decimal coordinates and 9 integers.
    const size_t fixed=43+TLinkFramePickIntegerBytes(r.frame.frameId)+TLinkFramePickIntegerBytes(r.frame.maxAgeMs)+
        TLinkFramePickIntegerBytes(r.redMin)+TLinkFramePickIntegerBytes(r.redMax)+TLinkFramePickIntegerBytes(r.greenMin)+TLinkFramePickIntegerBytes(r.greenMax)+
        TLinkFramePickIntegerBytes(r.blueMin)+TLinkFramePickIntegerBytes(r.blueMax)+TLinkFramePickIntegerBytes(r.skip);
    return r.regionUnits<=8192-fixed&&coordUnits<=8192-fixed-r.regionUnits;
}
inline bool TLinkFramePickInputFits(int frame,int age,size_t xBytes,size_t yBytes,size_t coordUnits) {
    // 69 + frame;;pick;;x;;y;;coord;;age
    const size_t fixed=16+TLinkFramePickIntegerBytes(frame)+TLinkFramePickIntegerBytes(age);
    if(xBytes>8192-fixed||yBytes>8192-fixed-xBytes)return false;
    return coordUnits<=8192-fixed-xBytes-yBytes;
}
inline bool TLinkFramePickManyInputFits(int frame,int age,size_t tableUnits,size_t coordUnits) {
    // 69 + frame;;pick_many;;table;;coord;;age
    const size_t fixed=19+TLinkFramePickIntegerBytes(frame)+TLinkFramePickIntegerBytes(age);
    return tableUnits<=8192-fixed&&coordUnits<=8192-fixed-tableUnits;
}
inline bool TLinkNativeGestureInputFits(size_t pointBytes,int finger,int duration){
    const size_t overhead=6+TLinkNativeTouchIntegerBytes(finger)+TLinkNativeTouchIntegerBytes(duration);
    return pointBytes<=8192-overhead;
}
inline bool TLinkFrameMultiInputFits(const TLinkNativeFrameMultiRequest &r,size_t coordUnits){
    // Task 69 + find_multi_point + eleven ;; separators, four integers, ROI, table, tolerance and coord.
    size_t fixed=40+TLinkFramePickIntegerBytes(r.colors.frame.frameId)+TLinkFramePickIntegerBytes(r.colors.frame.maxAgeMs)+TLinkFramePickIntegerBytes(r.colors.mode)+TLinkFramePickIntegerBytes(r.skip);
    for(size_t units:{r.regionUnits,r.colors.tableUnits,r.colors.toleranceUnits,coordUnits}){
        if(units>8192-fixed)return false;fixed+=units;
    }
    return true;
}
inline bool TLinkNativeFrameImageInputFits(const TLinkNativeFrameImageRequest &r,size_t coordUnits){
    size_t used=26+TLinkNativeIntegerBytes(r.frameId)+TLinkNativeIntegerBytes(r.imageId)+
        TLinkNativeIntegerBytes(r.pixelSkip)+TLinkNativeIntegerBytes(r.maxAgeMs);
    const size_t parts[]={r.regionUnits,r.scalarUnits,coordUnits};
    for(size_t units:parts){if(units>8192-used)return false;used+=units;}return true;
}
inline bool TLinkFrameColorsInputFits(const TLinkNativeFrameColorsRequest &r,size_t coordUnits){
    // Task 69 + is_colors + six ;; separators, frame/mode/age, table/tolerance/coord.
    size_t fixed=23+TLinkFramePickIntegerBytes(r.frame.frameId)+TLinkFramePickIntegerBytes(r.mode)+TLinkFramePickIntegerBytes(r.frame.maxAgeMs);
    if(r.tableUnits>8192-fixed)return false;fixed+=r.tableUnits;
    if(r.toleranceUnits>8192-fixed)return false;fixed+=r.toleranceUnits;
    return coordUnits<=8192-fixed;
}
inline bool TLinkNativeOCRInputFits(int frameId,int oem,int psm,int scale,int threshold,int age,size_t regionUnits,size_t langUnits,size_t whitelistUnits,size_t coordUnits){
    size_t used=26+TLinkNativeIntegerBytes(frameId)+TLinkNativeIntegerBytes(oem)+TLinkNativeIntegerBytes(psm)+
        TLinkNativeIntegerBytes(scale)+TLinkNativeIntegerBytes(threshold)+TLinkNativeIntegerBytes(age);
    const size_t parts[]={regionUnits,langUnits,whitelistUnits,coordUnits};
    for(size_t units:parts){if(units>8192-used)return false;used+=units;}return true;
}
}
