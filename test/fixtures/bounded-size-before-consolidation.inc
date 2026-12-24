// Complete six headers from d624244a; only includes/guards are removed.
namespace PriorBoundedSize {
// TLinkNativeIngress.h

// Request adapters supply their exact fixed overhead and encoded field sizes.
// Consume remaining capacity instead of summing untrusted size_t lengths.
inline bool TLinkNativeInputFits(size_t fixed,std::initializer_list<size_t> fields,size_t limit=8192) {
    if(fixed>limit)return false;
    size_t remaining=limit-fixed;
    for(size_t units:fields){if(units>remaining)return false;remaining-=units;}
    return true;
}

// TLinkNativePointTable.h

// Count the complete input while retaining only the existing 512-entry prefix.
// Preserve update order: bytes first, vector publication, then point count. If
// push_back throws, callers retain the same partial accounting as before.
template<size_t TableLimit,class Point,class Allocator>
inline void TLinkNativeAppendPoint(std::vector<Point,Allocator> &points,size_t &pointCount,
                            size_t &tableUnits,const Point &point,size_t extra) {
    static_assert(TableLimit<size_t(-1),"point table needs a saturation sentinel");
    tableUnits=tableUnits>TableLimit||extra>TableLimit-tableUnits?TableLimit+1:tableUnits+extra;
    if(points.size()<512)points.push_back(point);
    if(pointCount<513)++pointCount;
}

// TLinkNativeTouchRequest.h
// Numeric task boundary; the shared executor performs argument validation.
enum class TLinkNativeTouchKind { Tap, Swipe, Gesture, Zoom };
struct TLinkNativeGesturePoint {double x,y;};
struct TLinkNativeTouchRequest {
    TLinkNativeTouchKind kind=TLinkNativeTouchKind::Tap;
    double x1=0,y1=0,x2=0,y2=0;
    int durationMs=50,finger=0,steps=0,fingerCount=2;
    double startRadius=0,endRadius=0,angleDegrees=0;
    std::vector<TLinkNativeGesturePoint> points;
};
inline int TLinkNativeTouchTask(TLinkNativeTouchKind kind) {
    switch(kind){case TLinkNativeTouchKind::Tap:return 62;case TLinkNativeTouchKind::Swipe:return 63;case TLinkNativeTouchKind::Gesture:case TLinkNativeTouchKind::Zoom:return 64;}return 0;
}
// Preserve NSString %.2f -> floatValue and %.0f -> intValue compatibility
// without allocating a request string or mutating the process/thread locale.
inline double TLinkNativeTouchJSNumber(double value,bool narrow,size_t *encodedBytes=nullptr) {
    // Touch preserves nonfinite input for the existing argument gate, while
    // frame coordinates use the codec's rejected-NaN result.
    if(!std::isfinite(value)){if(encodedBytes)*encodedBytes=0;return value;}
    return TLinkNativeDecimalRoundTrip(value,2,narrow,encodedBytes);
}
inline double TLinkNativeTouchJSCoordinate(double value,size_t *encodedBytes=nullptr){return TLinkNativeTouchJSNumber(value,true,encodedBytes);}
inline double TLinkNativeTouchJSZoomNumber(double value){return TLinkNativeTouchJSNumber(value,false);}
inline size_t TLinkNativeTouchIntegerBytes(int value){
    return TLinkNativeIntegerBytes(value);
}
inline bool TLinkNativeGestureInputFits(size_t pointBytes,int finger,int duration){
    const size_t overhead=6+TLinkNativeTouchIntegerBytes(finger)+TLinkNativeTouchIntegerBytes(duration);
    return TLinkNativeInputFits(overhead,{pointBytes});
}
// ASCII object batches use the same 8192-character ingress cap as task 65.
// Saturation keeps size arithmetic bounded while later JS shape errors are checked.
class TLinkNativeBatchInputSize {
    size_t bytes_=2,count_=0;
public:
    void append(size_t commandBytes) {
        const size_t separator=count_++?2:0;
        if(bytes_>8192||commandBytes>8192-bytes_||separator>8192-bytes_-commandBytes)bytes_=8193;
        else bytes_+=commandBytes+separator;
    }
    bool fits()const{return bytes_<=8192;}
    size_t bytes()const{return bytes_;}
};
inline int TLinkNativeTouchJSDuration(double value,size_t *encodedBytes=nullptr) {
    if(encodedBytes)*encodedBytes=0;
    if(!std::isfinite(value))return -1;
    value=value<0?0:(value>60000?60000:value);
    char text[16];if(!TLinkNativeDecimal(text,sizeof(text),0,value))return -1;
    if(encodedBytes)*encodedBytes=std::strlen(text);
    return int(std::strtol(text,nullptr,10));
}

// TLinkNativeFrameImage.h
struct TLinkNativeFrameImageRequest {
    int frameId=0,imageId=0,x=0,y=0,width=0,height=0,pixelSkip=0,maxAgeMs=1000;
    double acceptable=.95,low=1,high=1,step=1;
    float scaleMin=1,scaleMax=1,scaleStep=1;
    size_t regionUnits=0,scalarUnits=0;
    bool pointCoord=false,validCoord=true,coordinatesValid=true,scalarsValid=true;
    void regionPart(unsigned i,const char *text,size_t units){
        int *dest[]={&x,&y,&width,&height};regionUnits=units>8192||regionUnits>8192-units?8193:regionUnits+units;
        const bool valid=i<4&&TLinkColorInt(text,*dest[i]);coordinatesValid=coordinatesValid&&valid;
    }
    void scalarPart(unsigned i,const char *text,size_t units){
        double parsed=0;scalarUnits=units>8192||scalarUnits>8192-units?8193:scalarUnits+units;
        const bool valid=TLinkColorDouble(text,parsed);scalarsValid=scalarsValid&&valid;
        if(i==0)acceptable=parsed;
        else if(i==1){low=parsed;scaleMin=(valid?std::strtof(text,nullptr):0);}
        else if(i==2){high=parsed;scaleMax=(valid?std::strtof(text,nullptr):0);}
        else {step=parsed;scaleStep=(valid?std::strtof(text,nullptr):0);}
    }
};
inline bool TLinkNativeFrameImageParameters(const TLinkNativeFrameImageRequest &r){
    return r.frameId>0&&r.imageId>0&&r.coordinatesValid&&r.scalarsValid&&r.validCoord&&r.maxAgeMs>=0&&r.maxAgeMs<=5000&&
        TLinkModernImageParameters(r.acceptable,r.scaleMin,r.scaleMax,r.scaleStep,r.pixelSkip)&&std::fabs(r.high-r.low)/r.step<=63;
}
inline bool TLinkNativeFrameImageInputFits(const TLinkNativeFrameImageRequest &r,size_t coordUnits){
    size_t used=26+TLinkNativeIntegerBytes(r.frameId)+TLinkNativeIntegerBytes(r.imageId)+
        TLinkNativeIntegerBytes(r.pixelSkip)+TLinkNativeIntegerBytes(r.maxAgeMs);
    return TLinkNativeInputFits(used,{r.regionUnits,r.scalarUnits,coordUnits});
}
struct TLinkNativeFrameImageValue {
    int x=-1,y=-1,width=0,height=0;double centerX=-1,centerY=-1,score=0,totalMs=0;uint64_t ageMs=0;
};

// TLinkPersistenceJSONQuota.h

class TLinkPersistenceJSONQuota {
    std::size_t limit_=0,bytes_=0;
    bool failed_=false;
public:
    explicit TLinkPersistenceJSONQuota(std::size_t limit=0):limit_(limit){}
    bool append(std::size_t bytes){
        if(failed_)return false;
        if(bytes>limit_-bytes_){failed_=true;return false;}
        bytes_+=bytes;return true;
    }
    void fail(){failed_=true;}
    std::size_t size()const{return bytes_;}
    bool failed()const{return failed_;}
};

// TLinkAXJSONQuota.h

namespace TLinkAXJSONOutput {
static const size_t MaxJSONBytes = ((TLinkAXWireOutput::MaxSuccessWireBytes - 5) / 4) * 3;
class Quota {
    size_t size_ = 0;
    bool exceeded_ = false;
public:
    bool append(size_t bytes) {
        if (exceeded_) return false;
        if (bytes > MaxJSONBytes - size_) { exceeded_ = true; return false; }
        size_ += bytes;
        return true;
    }
    size_t size() const { return size_; }
    bool exceeded() const { return exceeded_; }
};
}

}
