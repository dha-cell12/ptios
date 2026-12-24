#include "../shared/TLinkNativeImageCapture.h"
#include "../shared/TLinkNativeFrameSearch.h"
#include <cassert>
#include <cfloat>
#include <cstring>

// Compile the actual CGRect-only TrollStore adapter on every host. Production
// arm64 CGFloat is double; UIKit ownership remains in the unchanged caller.
struct CGPoint {double x,y;};
struct CGSize {double width,height;};
struct CGRect {CGPoint origin;CGSize size;};
static const CGRect CGRectZero={{0,0},{0,0}};
static CGRect CGRectMake(double x,double y,double w,double h){return {{x,y},{w,h}};}
#include "ImageRegionAdapterUnderTest.inc"
#include "fixtures/native-image-region-before-consolidation.inc"

struct RectRandom {
    uint32_t state=22179;
    uint32_t next(){state=state*1664525U+1013904223U;return state;}
    int integer(){const uint32_t bits=next();int value;static_assert(sizeof(value)==sizeof(bits),"32-bit integer");std::memcpy(&value,&bits,sizeof(value));return value;}
};
template<class A,class B> static void sameRect(const A &a,const B &b){assert(a.x==b.x&&a.y==b.y&&a.width==b.width&&a.height==b.height);}
static void sameCGRect(CGRect a,CGRect b){assert(a.origin.x==b.origin.x&&a.origin.y==b.origin.y&&a.size.width==b.size.width&&a.size.height==b.size.height);}
static void clippingCases(){
    RectRandom random;const int edges[]={INT_MIN,-1,0,1,2,1024,8192,INT_MAX};
    for(unsigned trial=0;trial<100000;++trial){
        const int sw=trial%3?1+int(random.next()%8192):edges[random.next()%8];
        const int sh=trial%5?1+int(random.next()%8192):edges[random.next()%8];
        const int x=trial%2&&sw>0?int(random.next()%uint32_t(sw)):random.integer();
        const int y=trial%2&&sh>0?int(random.next()%uint32_t(sh)):random.integer();
        const int w=random.integer(),h=random.integer();
        TLinkNativeImageCrop expected,actual;expected.x=actual.x=71;
        const bool oldOK=PriorImageRegion::TLinkNativeImageCaptureCrop(x,y,w,h,sw,sh,expected);
        const bool newOK=TLinkNativeImageCaptureCrop(x,y,w,h,sw,sh,actual);
        assert(oldOK==newOK);sameRect(expected,actual);
        for(bool clamp:{false,true}){
            TLinkColorRect oldRegion,newRegion;oldRegion.x=newRegion.x=11;oldRegion.y=newRegion.y=22;
            oldRegion.width=newRegion.width=33;oldRegion.height=newRegion.height=44;
            assert(PriorImageRegion::TLinkColorRegion(sw,sh,x,y,w,h,clamp,oldRegion)==TLinkColorRegion(sw,sh,x,y,w,h,clamp,newRegion));
            sameRect(oldRegion,newRegion);
        }
    }
    TLinkColorRect region;region.x=81;
    assert(!TLinkColorRegion(INT_MAX,1,0,0,0,0,true,region)&&region.x==81);
    assert(TLinkColorRegion(10,20,2,3,INT_MAX,INT_MAX,false,region));
    assert(region.x==2&&region.y==3&&region.width==8&&region.height==17);
    TLinkNativeImageCrop crop;assert(TLinkNativeImageCaptureCrop(0,0,0,0,INT_MAX,1,crop)&&crop.width==INT_MAX);
    // Preserve each caller's failure publication: crop clears, color keeps out.
    crop.x=81;assert(!TLinkNativeImageCaptureCrop(1,2,3,4,0,1,crop)&&crop.x==0);
}
static void trollCases(){
    RectRandom random;
    for(unsigned trial=0;trial<50000;++trial){
        const int sw=trial%19?1+int(random.next()%8192):0,sh=trial%23?1+int(random.next()%8192):-1;
        const CGRect input=CGRectMake(double(int(random.next()%20000)-10000)+.75,
            double(int(random.next()%20000)-10000)-.25,double(int(random.next()%30000)-10000)+.5,
            double(int(random.next()%30000)-10000)-.5);
        // These original casts/additions are all within the defined int domain.
        sameCGRect(TLinkClampRectToImage(input,sw,sh),PriorImageRegion::TLinkClampRectToImage(input,sw,sh));
    }
    const double invalid[]={DBL_MAX,-DBL_MAX,INFINITY,-INFINITY,NAN,double(INT_MAX)+1.0,double(INT_MIN)-1.0};
    for(double value:invalid){
        int result=73;assert(!TLinkImageRegionInteger(value,result)&&result==73);
        for(unsigned field=0;field<4;++field){
            double values[]={1,2,3,4};values[field]=value;
            sameCGRect(TLinkClampRectToImage(CGRectMake(values[0],values[1],values[2],values[3]),100,200),CGRectZero);
        }
    }
    const double valid[]={double(INT_MAX)+.5,double(INT_MIN)-.5,
        std::nextafter(double(INT_MAX)+1.0,-INFINITY),std::nextafter(double(INT_MIN)-1.0,INFINITY),-.75,-0.0,.75};
    for(double value:valid){
        int parsed=0;assert(TLinkImageRegionInteger(value,parsed)&&parsed==static_cast<int>(value));
        for(unsigned field=0;field<4;++field){
            double values[]={10,20,double(INT_MAX),double(INT_MAX)};values[field]=value;
            TLinkNativeImageCrop expected;
            assert(PriorImageRegion::TLinkNativeImageCaptureCrop(static_cast<int>(values[0]),static_cast<int>(values[1]),
                static_cast<int>(values[2]),static_cast<int>(values[3]),1000,2000,expected));
            const CGRect actual=TLinkClampRectToImage(CGRectMake(values[0],values[1],values[2],values[3]),1000,2000);
            sameCGRect(actual,CGRectMake(expected.x,expected.y,expected.width,expected.height));
        }
    }
    sameCGRect(TLinkClampRectToImage(CGRectMake(10,20,INT_MAX,INT_MAX),1000,2000),CGRectMake(10,20,990,1980));
}
static void scanCases(){
    RectRandom random;std::vector<uint8_t> bytes(40*8,0xcd);
    for(size_t n=0;n<bytes.size();++n)bytes[n]=uint8_t(random.next());
    const double positions[]={-2.5,-.5,-0.0,.5,1.5,8,20},scales[]={0,.5,1,2,3.25,16,17,NAN};
    for(unsigned trial=0;trial<10000;++trial){
        TLinkNativeFrameSearchRequest r;r.frame.frameId=1;r.frame.pointCoord=trial%2!=0;
        r.x=positions[random.next()%7];r.y=positions[random.next()%7];
        r.width=positions[random.next()%7];r.height=positions[random.next()%7];r.skip=int(random.next()%4);
        r.redMin=int(random.next()%128);r.redMax=r.redMin+int(random.next()%128);
        r.greenMin=int(random.next()%128);r.greenMax=r.greenMin+int(random.next()%128);
        r.blueMin=int(random.next()%128);r.blueMax=r.blueMin+int(random.next()%128);
        const double scale=scales[trial%8];const uint64_t work=trial%67;
        TLinkNativeBudgetPtr parent;
        if(trial%29==0){auto token=std::make_shared<TLinkNativeCancellation>();token->cancel();parent=std::make_shared<TLinkNativeBudget>(token,0,4096);}
        TLinkNativeFrameSearchValue expected,actual;expected.x=actual.x=71;expected.totalMs=actual.totalMs=19;
        TLinkFrameSearchStatus oldStatus,newStatus;bool oldStopped=false,newStopped=false;
        {
            TLinkColorRequest request(parent,TLinkNativeNowNs(),work);assert(request.admitted());
            oldStatus=PriorImageRegion::TLinkFrameSearchScan(bytes.data(),8,8,40,scale,r,request,expected);oldStopped=request.stopped();
        }
        {
            TLinkColorRequest request(parent,TLinkNativeNowNs(),work);assert(request.admitted());
            newStatus=TLinkFrameSearchScan(bytes.data(),8,8,40,scale,r,request,actual);newStopped=request.stopped();
        }
        assert(oldStatus==newStatus&&oldStopped==newStopped&&expected.x==actual.x&&expected.y==actual.y&&
            expected.red==actual.red&&expected.green==actual.green&&expected.blue==actual.blue&&
            expected.ageMs==actual.ageMs&&expected.totalMs==actual.totalMs);
    }
    // Invalid geometry is refused before any pixel access or output reset.
    for(int sw:{INT_MIN,-1,0}){
        TLinkNativeFrameSearchRequest r;TLinkNativeFrameSearchValue out;out.x=71;
        TLinkColorRequest request({});assert(TLinkFrameSearchScan(nullptr,sw,8,0,1,r,request,out)==TLinkFrameSearchStatus::CoordinateInvalid&&out.x==71);
    }
}
void testNativeImageRegions(){
    clippingCases();trollCases();scanCases();
    puts("Image regions passed: 100k frozen capture/color plans, 50k actual TrollStore CGRect cases, defined truncation edges/overflow refusal, 10k full frame scans/work/cancel comparisons and unchanged policy caps.");
}
