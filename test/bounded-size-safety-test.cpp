#include "../shared/TLinkBoundedSize.h"
#include "../shared/TLinkNativeTouchRequest.h"
#include "../shared/TLinkNativeFrameImage.h"
#include "../shared/TLinkNativePointTable.h"
#include "../shared/TLinkPersistenceJSONQuota.h"
#include "../shared/TLinkAXJSONQuota.h"
#include <cassert>
#include <cerrno>
#include <cstdio>
#include <limits>
#include "fixtures/bounded-size-before-consolidation.inc"

static_assert(sizeof(TLinkPersistenceJSONQuota)==sizeof(PriorBoundedSize::TLinkPersistenceJSONQuota),"persistence quota retains its state size");
static_assert(sizeof(TLinkAXJSONOutput::Quota)==sizeof(PriorBoundedSize::TLinkAXJSONOutput::Quota),"AX quota retains its state size");
static bool sumFits(size_t a,size_t b,size_t limit){
    const size_t sum=a+b; // Unsigned carry is the independent overflow oracle.
    return sum>=a&&sum<=limit;
}
template<size_t Limit>static void saturationCase(size_t used,size_t amount){
    const size_t expected=sumFits(used,amount,Limit)?used+amount:Limit+1;
    assert(TLinkSaturatedSizeAdd<Limit>(used,amount)==expected);
}
static void arithmeticCases(){
    uint64_t random=19837;
    for(unsigned n=0;n<100000;++n){
        random=random*6364136223846793005ULL+1;size_t used=size_t(random);
        random=random*6364136223846793005ULL+1;size_t amount=size_t(random);
        random=random*6364136223846793005ULL+1;size_t limit=n%7?size_t(random):SIZE_MAX;
        if(n%3==0){used%=16385;amount%=16385;limit=n%2?8192:SIZE_MAX;}
        const bool accepted=sumFits(used,amount,limit);size_t actual=used;
        errno=E2BIG;assert(TLinkCheckedSizeAdd(actual,amount,limit)==accepted&&errno==E2BIG);
        assert(actual==(accepted?used+amount:used));
        bool failed=n%5==0;const bool before=failed;actual=used;
        assert(TLinkQuotaSizeAppend(actual,failed,amount,limit)==(!before&&accepted));
        assert(failed==(before||!accepted)&&actual==(!before&&accepted?used+amount:used));
        saturationCase<0>(used,amount);saturationCase<1>(used,amount);saturationCase<8192>(used,amount);
        saturationCase<32768>(used,amount);saturationCase<131072>(used,amount);saturationCase<SIZE_MAX-1>(used,amount);
        const std::initializer_list<size_t> fields={amount,size_t(n%13),n%19==0?SIZE_MAX:size_t(n%17)};
        assert(TLinkNativeInputFits(used,fields,limit)==PriorBoundedSize::TLinkNativeInputFits(used,fields,limit));
    }
    for(size_t cap:{size_t(0),size_t(1),size_t(8192),SIZE_MAX-1,SIZE_MAX}){
        size_t value=0;assert(TLinkCheckedSizeAdd(value,cap,cap)&&value==cap);
        assert(TLinkCheckedSizeAdd(value,0,cap)&&value==cap);
        assert(!TLinkCheckedSizeAdd(value,1,cap)&&value==cap);
        assert(TLinkNativeInputFits(cap,{},cap)&&!TLinkNativeInputFits(SIZE_MAX,{},cap==SIZE_MAX?0:cap));
    }
}
static void batchCases(){
    for(size_t trial=0;trial<10000;++trial){
        PriorBoundedSize::TLinkNativeBatchInputSize old;TLinkNativeBatchInputSize now;
        for(unsigned n=0;n<32;++n){
            const size_t amount=n%17==0&&trial%7==0?SIZE_MAX:(trial+n*31)%1025;
            old.append(amount);now.append(amount);assert(old.bytes()==now.bytes()&&old.fits()==now.fits());
        }
    }
    TLinkNativeBatchInputSize exact;exact.append(4000);exact.append(4188);assert(exact.bytes()==8192&&exact.fits());
    exact.append(0);assert(exact.bytes()==8193&&!exact.fits());exact.append(SIZE_MAX);assert(exact.bytes()==8193);
}
static bool sameNumber(double a,double b){return (std::isnan(a)&&std::isnan(b))||(a==b&&std::signbit(a)==std::signbit(b));}
static void sameFrame(const PriorBoundedSize::TLinkNativeFrameImageRequest &a,const TLinkNativeFrameImageRequest &b){
    assert(a.x==b.x&&a.y==b.y&&a.width==b.width&&a.height==b.height&&a.regionUnits==b.regionUnits&&a.scalarUnits==b.scalarUnits);
    assert(a.coordinatesValid==b.coordinatesValid&&a.scalarsValid==b.scalarsValid);
    assert(sameNumber(a.acceptable,b.acceptable)&&sameNumber(a.low,b.low)&&sameNumber(a.high,b.high)&&sameNumber(a.step,b.step));
    assert(sameNumber(a.scaleMin,b.scaleMin)&&sameNumber(a.scaleMax,b.scaleMax)&&sameNumber(a.scaleStep,b.scaleStep));
    assert(PriorBoundedSize::TLinkNativeFrameImageParameters(a)==TLinkNativeFrameImageParameters(b));
    assert(PriorBoundedSize::TLinkNativeFrameImageInputFits(a,5)==TLinkNativeFrameImageInputFits(b,5));
}
static void frameCases(){
    const char *tokens[]={"0","-0","1","2147483647","2147483648","1.5","nan","inf","1e300"," 2 ","1e-400","junk",nullptr};
    const size_t units[]={0,1,8191,8192,8193,32768,SIZE_MAX};
    for(unsigned trial=0;trial<10000;++trial){
        PriorBoundedSize::TLinkNativeFrameImageRequest old;TLinkNativeFrameImageRequest now;
        old.frameId=now.frameId=1;old.imageId=now.imageId=1;
        for(unsigned n=0;n<16;++n){
            const char *token=tokens[(trial+n)%13];const size_t count=units[(trial+n*3)%7];const unsigned field=(trial+n)%6;
            errno=E2BIG;
            if(n%2)old.regionPart(field,token,count);else old.scalarPart(field,token,count);
            const int expectedErrno=errno;errno=E2BIG;
            if(n%2)now.regionPart(field,token,count);else now.scalarPart(field,token,count);
            assert(errno==expectedErrno);sameFrame(old,now);
        }
    }
}
struct Allocation {unsigned calls=0,failAt=0;size_t live=0;};
template<class T>struct PointAllocator {
    using value_type=T;Allocation *state=nullptr;
    PointAllocator()=default;explicit PointAllocator(Allocation &s):state(&s){}
    template<class U>PointAllocator(const PointAllocator<U> &other):state(other.state){}
    T *allocate(size_t count){assert(state);if(++state->calls==state->failAt)throw std::bad_alloc();T *p=std::allocator<T>().allocate(count);state->live+=count;return p;}
    void deallocate(T *p,size_t count){assert(state&&state->live>=count);state->live-=count;std::allocator<T>().deallocate(p,count);}
    template<class U>bool operator==(const PointAllocator<U> &other)const{return state==other.state;}
    template<class U>bool operator!=(const PointAllocator<U> &other)const{return !(*this==other);}
};
struct Point {unsigned id;bool operator==(const Point &other)const{return id==other.id;}};
static void pointCases(){
    for(unsigned trial=0;trial<100;++trial){
        Allocation a,b;a.failAt=b.failAt=trial%12;
        {
            std::vector<Point,PointAllocator<Point>> old{PointAllocator<Point>(a)},now{PointAllocator<Point>(b)};
            size_t oldCount=trial%7?0:SIZE_MAX,newCount=oldCount,oldBytes=trial%5?0:SIZE_MAX,newBytes=oldBytes;
            for(unsigned n=0;n<600;++n){
                const Point point={n};const size_t amount=trial%13==0&&n%17==0?SIZE_MAX:(n*trial)%113;
                bool oldThrew=false,newThrew=false;
                try{PriorBoundedSize::TLinkNativeAppendPoint<32768>(old,oldCount,oldBytes,point,amount);}catch(const std::bad_alloc &){oldThrew=true;}
                try{TLinkNativeAppendPoint<32768>(now,newCount,newBytes,point,amount);}catch(const std::bad_alloc &){newThrew=true;}
                assert(oldThrew==newThrew&&oldCount==newCount&&oldBytes==newBytes&&old.size()==now.size()&&a.calls==b.calls&&a.live==b.live);
                if(oldThrew)a.failAt=b.failAt=0;
            }
            assert(old==now&&now.size()==512);
        }
        assert(a.live==0&&b.live==0);
    }
}
static void quotaCases(){
    const size_t caps[]={0,1,8192,4*1024*1024,32*1024*1024,SIZE_MAX};
    for(size_t cap:caps){
        PriorBoundedSize::TLinkPersistenceJSONQuota old(cap);TLinkPersistenceJSONQuota now(cap);
        assert(old.append(cap)&&now.append(cap)&&now.size()==cap);
        assert(old.append(0)&&now.append(0));assert(!old.append(1)&&!now.append(1));
        assert(!old.append(0)&&!now.append(0)&&old.size()==now.size()&&old.failed()==now.failed());
    }
    uint64_t random=72837;
    for(unsigned trial=0;trial<10000;++trial){
        const size_t cap=caps[trial%6];PriorBoundedSize::TLinkPersistenceJSONQuota old(cap);TLinkPersistenceJSONQuota now(cap);
        PriorBoundedSize::TLinkAXJSONOutput::Quota oldAX;TLinkAXJSONOutput::Quota nowAX;
        for(unsigned chunk=0;chunk<16;++chunk){
            random=random*6364136223846793005ULL+1;const size_t amount=trial%29==0?SIZE_MAX:size_t(random%(1048576));
            assert(old.append(amount)==now.append(amount)&&old.size()==now.size()&&old.failed()==now.failed());
            assert(oldAX.append(amount)==nowAX.append(amount)&&oldAX.size()==nowAX.size()&&oldAX.exceeded()==nowAX.exceeded());
        }
        old.fail();now.fail();assert(!old.append(0)&&!now.append(0)&&old.size()==now.size());
    }
}
void testBoundedSizes(){
    arithmeticCases();batchCases();frameCases();pointCases();quotaCases();
    puts("Bounded sizes passed: 100k unsigned-carry/ingress oracles, six saturation caps including SIZE_MAX-1, 10k batch/frame/quota lifecycles, parser/errno/partial fields, allocation-failure publication order and unchanged quota state sizes.");
}
