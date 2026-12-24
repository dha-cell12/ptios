#include "../shared/TLinkNativeColorRange.h"
#include "../shared/TLinkNativeColorMulti.h"
#include "../shared/TLinkNativeFrameSearch.h"
#include "../shared/TLinkNativeFrameMulti.h"
#include "../shared/TLinkNativeImageCapture.h"
#include "../shared/TLinkNativeFrameImage.h"
#include "../shared/TLinkNativeTouchRequest.h"
#include "../shared/TLinkNativeOCRInput.h"
#include <cassert>
#include <climits>
#include <cfloat>
#include "fixtures/native-region-ingress-before-consolidation.inc"

struct RegionRandom {
    uint64_t state=662919;
    uint64_t next(){state=state*6364136223846793005ULL+1442695040888963407ULL;return state;}
    int integer(){const uint32_t bits=uint32_t(next()>>32);int value;static_assert(sizeof(value)==sizeof(bits),"32-bit integer");std::memcpy(&value,&bits,sizeof(value));return value;}
    double coordinate(){
        const double edges[]={-0.0,0.0,-0.5,0.5,1.5,8191.5,double(INT_MIN),double(INT_MAX),-DBL_MAX,DBL_MAX,INFINITY,-INFINITY,NAN};
        if(next()%3==0)return edges[next()%13];
        uint64_t bits=next();if((bits&0x7ff0000000000000ULL)==0x7ff0000000000000ULL)bits^=0x0010000000000000ULL;
        double value;std::memcpy(&value,&bits,sizeof(value));return value;
    }
    size_t units(){const size_t edges[]={0,1,8191,8192,8193,SIZE_MAX-1,SIZE_MAX};return next()%3?size_t(next()%8193):edges[next()%7];}
};
static void sameDouble(double a,double b){assert((std::isnan(a)&&std::isnan(b))||std::memcmp(&a,&b,sizeof(a))==0);}
template<class Actual,class Before> static void sameIntegers(const Actual &a,const Before &b){
    assert(a.x==b.x&&a.y==b.y&&a.width==b.width&&a.height==b.height&&a.coordinatesValid==b.coordinatesValid);
}
template<class Actual,class Before> static void sameDoubles(const Actual &a,const Before &b){
    sameDouble(a.x,b.x);sameDouble(a.y,b.y);sameDouble(a.width,b.width);sameDouble(a.height,b.height);
    assert(a.regionUnits==b.regionUnits);
}
static void regionCases(RegionRandom &random){
    TLinkNativeColorRangeRequest range;PriorRegionIngress::TLinkNativeColorRangeRequest oldRange;
    TLinkNativeColorMultiRequest multi;PriorRegionIngress::TLinkNativeColorMultiRequest oldMulti;
    TLinkNativeFrameSearchRequest search;PriorRegionIngress::TLinkNativeFrameSearchRequest oldSearch;
    TLinkNativeFrameMultiRequest frame;PriorRegionIngress::TLinkNativeFrameMultiRequest oldFrame;
    search.frame.frameId=oldSearch.frame.frameId=1;frame.colors.frame.frameId=oldFrame.colors.frame.frameId=1;
    for(unsigned n=0;n<10000;++n){
        // Reuse objects: failed integer columns must retain their prior values.
        const double x=random.coordinate(),y=random.coordinate(),w=random.coordinate(),h=random.coordinate();
        range.setRegion(x,y,w,h);oldRange.setRegion(x,y,w,h);sameIntegers(range,oldRange);
        assert(TLinkNativeColorRangeParameters(range)==PriorRegionIngress::TLinkNativeColorRangeParameters(oldRange));
        multi.setRegion(x,y,w,h);oldMulti.setRegion(x,y,w,h);sameIntegers(multi,oldMulti);assert(multi.regionUnits==oldMulti.regionUnits);
        assert(TLinkNativeColorMultiParameters(multi)==PriorRegionIngress::TLinkNativeColorMultiParameters(oldMulti));
        search.setRegion(x,y,w,h);oldSearch.setRegion(x,y,w,h);sameDoubles(search,oldSearch);
        assert(TLinkFrameSearchParameters(search)==PriorRegionIngress::TLinkFrameSearchParameters(oldSearch));
        frame.setRegion(x,y,w,h);oldFrame.setRegion(x,y,w,h);sameDoubles(frame,oldFrame);
        assert(TLinkFrameMultiParameters(frame)==PriorRegionIngress::TLinkFrameMultiParameters(oldFrame));
    }
}
static bool summedOracle(size_t fixed,std::initializer_list<size_t> fields,size_t limit){
    if(fixed>limit)return false;size_t total=fixed;
    for(size_t field:fields){if(field>limit||total>limit-field)return false;total+=field;}
    return true;
}
static void ingressCases(RegionRandom &random){
    TLinkNativeColorPointsRequest colors;TLinkNativeFrameColorsRequest frame;
    TLinkNativeColorMultiRequest multi;PriorRegionIngress::TLinkNativeColorMultiRequest oldMulti;
    TLinkNativeFrameSearchRequest search;PriorRegionIngress::TLinkNativeFrameSearchRequest oldSearch;
    TLinkNativeFrameMultiRequest check;PriorRegionIngress::TLinkNativeFrameMultiRequest oldCheck;
    TLinkNativeFrameImageRequest image;
    for(unsigned n=0;n<100000;++n){
        const int id=random.integer(),age=random.integer(),mode=random.integer(),skip=random.integer();
        const size_t a=random.units(),b=random.units(),c=random.units(),d=random.units(),e=random.units();
        const size_t limit=n%5?8192:SIZE_MAX,fixed=n%7?size_t(n%8200):SIZE_MAX;
        assert(TLinkNativeInputFits(fixed,{a,b,c,d,e},limit)==summedOracle(fixed,{a,b,c,d,e},limit));
        colors.mode=mode;colors.tableUnits=a;colors.toleranceUnits=b;
        assert(TLinkNativeColorPointsInputFits(colors)==PriorRegionIngress::TLinkNativeColorPointsInputFits(colors));
        multi.colors=oldMulti.colors=colors;multi.skip=oldMulti.skip=skip;multi.regionUnits=oldMulti.regionUnits=c;
        assert(TLinkNativeColorMultiInputFits(multi)==PriorRegionIngress::TLinkNativeColorMultiInputFits(oldMulti));
        assert(TLinkNativeImageCaptureInputFits(a,b,c,d,e,limit)==PriorRegionIngress::TLinkNativeImageCaptureInputFits(a,b,c,d,e,limit));
        search.frame.frameId=oldSearch.frame.frameId=id;search.frame.maxAgeMs=oldSearch.frame.maxAgeMs=age;
        search.skip=oldSearch.skip=skip;search.regionUnits=oldSearch.regionUnits=a;
        search.redMin=oldSearch.redMin=mode;search.blueMax=oldSearch.blueMax=mode;
        assert(TLinkFrameSearchInputFits(search,b)==PriorRegionIngress::TLinkFrameSearchInputFits(oldSearch,b));
        assert(TLinkFramePickInputFits(id,age,a,b,c)==PriorRegionIngress::TLinkFramePickInputFits(id,age,a,b,c));
        assert(TLinkFramePickManyInputFits(id,age,a,b)==PriorRegionIngress::TLinkFramePickManyInputFits(id,age,a,b));
        assert(TLinkNativeGestureInputFits(a,id,age)==PriorRegionIngress::TLinkNativeGestureInputFits(a,id,age));
        frame.frame.frameId=id;frame.frame.maxAgeMs=age;frame.mode=mode;frame.tableUnits=a;frame.toleranceUnits=b;
        assert(TLinkFrameColorsInputFits(frame,c)==PriorRegionIngress::TLinkFrameColorsInputFits(frame,c));
        check.colors=oldCheck.colors=frame;check.skip=oldCheck.skip=skip;check.regionUnits=oldCheck.regionUnits=d;
        assert(TLinkFrameMultiInputFits(check,c)==PriorRegionIngress::TLinkFrameMultiInputFits(oldCheck,c));
        image.frameId=id;image.imageId=mode;image.pixelSkip=skip;image.maxAgeMs=age;image.regionUnits=a;image.scalarUnits=b;
        assert(TLinkNativeFrameImageInputFits(image,c)==PriorRegionIngress::TLinkNativeFrameImageInputFits(image,c));
        assert(TLinkNativeOCRInputFits(id,mode,skip,mode,id,age,a,b,c,d)==PriorRegionIngress::TLinkNativeOCRInputFits(id,mode,skip,mode,id,age,a,b,c,d));
    }
    for(size_t limit:{size_t(0),size_t(1),size_t(10),size_t(11),size_t(8192),SIZE_MAX}){
        assert(TLinkNativeInputFits(limit,{},limit));
        assert(TLinkNativeInputFits(0,{limit,0},limit));
        assert(!TLinkNativeInputFits(limit,{1},limit));
        assert(TLinkNativeImageCaptureInputFits(0,0,0,0,0,limit)==(limit>=11));
    }
}
template<class Actual,class Before> static void exactBoundary(Actual actual,Before before){
    assert(before(0));size_t low=0,high=8193;
    while(low+1<high){const size_t middle=low+(high-low)/2;if(before(middle))low=middle;else high=middle;}
    assert(actual(low)&&!actual(low+1)&&before(low)&&!before(low+1));
    assert(!actual(SIZE_MAX));
}
static void boundaryCases(){
    for(int id:{INT_MIN,0,INT_MAX}){
        TLinkNativeColorPointsRequest colors;colors.mode=id;colors.tableUnits=0;
        exactBoundary([&](size_t n){colors.toleranceUnits=n;return TLinkNativeColorPointsInputFits(colors);},
            [&](size_t n){colors.toleranceUnits=n;return PriorRegionIngress::TLinkNativeColorPointsInputFits(colors);});
        TLinkNativeColorMultiRequest multi;PriorRegionIngress::TLinkNativeColorMultiRequest oldMulti;
        multi.colors.tableUnits=oldMulti.colors.tableUnits=0;multi.colors.toleranceUnits=oldMulti.colors.toleranceUnits=0;
        multi.colors.mode=oldMulti.colors.mode=id;multi.skip=oldMulti.skip=id;
        exactBoundary([&](size_t n){multi.regionUnits=n;return TLinkNativeColorMultiInputFits(multi);},
            [&](size_t n){oldMulti.regionUnits=n;return PriorRegionIngress::TLinkNativeColorMultiInputFits(oldMulti);});
        TLinkNativeFrameSearchRequest search;PriorRegionIngress::TLinkNativeFrameSearchRequest oldSearch;
        search.frame.frameId=oldSearch.frame.frameId=id;search.regionUnits=oldSearch.regionUnits=0;
        exactBoundary([&](size_t n){return TLinkFrameSearchInputFits(search,n);},[&](size_t n){return PriorRegionIngress::TLinkFrameSearchInputFits(oldSearch,n);});
        exactBoundary([&](size_t n){return TLinkFramePickInputFits(id,id,0,0,n);},[&](size_t n){return PriorRegionIngress::TLinkFramePickInputFits(id,id,0,0,n);});
        exactBoundary([&](size_t n){return TLinkFramePickManyInputFits(id,id,0,n);},[&](size_t n){return PriorRegionIngress::TLinkFramePickManyInputFits(id,id,0,n);});
        exactBoundary([&](size_t n){return TLinkNativeGestureInputFits(n,id,id);},[&](size_t n){return PriorRegionIngress::TLinkNativeGestureInputFits(n,id,id);});
        TLinkNativeFrameColorsRequest frame;frame.frame.frameId=id;frame.tableUnits=frame.toleranceUnits=0;
        exactBoundary([&](size_t n){return TLinkFrameColorsInputFits(frame,n);},[&](size_t n){return PriorRegionIngress::TLinkFrameColorsInputFits(frame,n);});
        TLinkNativeFrameMultiRequest check;PriorRegionIngress::TLinkNativeFrameMultiRequest oldCheck;
        check.colors.frame.frameId=oldCheck.colors.frame.frameId=id;check.regionUnits=oldCheck.regionUnits=0;
        check.colors.tableUnits=oldCheck.colors.tableUnits=check.colors.toleranceUnits=oldCheck.colors.toleranceUnits=0;
        exactBoundary([&](size_t n){return TLinkFrameMultiInputFits(check,n);},[&](size_t n){return PriorRegionIngress::TLinkFrameMultiInputFits(oldCheck,n);});
        TLinkNativeFrameImageRequest image;image.frameId=image.imageId=id;
        exactBoundary([&](size_t n){return TLinkNativeFrameImageInputFits(image,n);},[&](size_t n){return PriorRegionIngress::TLinkNativeFrameImageInputFits(image,n);});
        exactBoundary([&](size_t n){return TLinkNativeOCRInputFits(id,id,id,id,id,id,0,0,0,n);},[&](size_t n){return PriorRegionIngress::TLinkNativeOCRInputFits(id,id,id,id,id,id,0,0,0,n);});
        exactBoundary([](size_t n){return TLinkNativeImageCaptureInputFits(0,0,0,0,n);},[](size_t n){return PriorRegionIngress::TLinkNativeImageCaptureInputFits(0,0,0,0,n);});
    }
}
void testNativeRegionIngress(){
    RegionRandom random;regionCases(random);ingressCases(random);boundaryCases();
    puts("Native region/ingress passed: 10k frozen reused ROI plans and validation results, 100k eleven-policy ingress comparisons, exact 8192 boundaries, custom limits/SIZE_MAX and zero/nonfinite/overflow semantics.");
}
