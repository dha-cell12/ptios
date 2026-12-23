#include "../shared/TLinkNativeColorPoints.h"
#include "../shared/TLinkNativeFrameColors.h"
#include <cassert>
#include <climits>
#include <new>
#include "fixtures/native-point-tables-before-consolidation.inc"

static void sameDouble(double a,double b){assert((std::isnan(a)&&std::isnan(b))||std::memcmp(&a,&b,sizeof(a))==0);}
template<class Actual,class Before> static void sameColors(const Actual &a,const Before &b){
    assert(a.pointCount==b.pointCount&&a.tableUnits==b.tableUnits&&a.tableValid==b.tableValid);
    assert(a.mode==b.mode&&a.toleranceUnits==b.toleranceUnits&&a.toleranceValid==b.toleranceValid);
    sameDouble(a.tolerance,b.tolerance);assert(a.points.size()==b.points.size());
    for(size_t n=0;n<a.points.size();++n){const auto &p=a.points[n],&q=b.points[n];
        assert(p.dx==q.dx&&p.dy==q.dy&&p.r==q.r&&p.g==q.g&&p.b==q.b);}
}
static void samePick(const TLinkNativeFramePickManyRequest &a,const PriorPointTables::TLinkNativeFramePickManyRequest &b){
    assert(a.pointCount==b.pointCount&&a.tableUnits==b.tableUnits&&a.points.size()==b.points.size());
    for(size_t n=0;n<a.points.size();++n){sameDouble(a.points[n].x,b.points[n].x);sameDouble(a.points[n].y,b.points[n].y);}
}
static void goldenPlans(){
    uint32_t random=91829;
    const auto next=[&random]()->uint32_t{random=random*1664525U+1013904223U;return random;};
    const unsigned edges[]={0,1,2,511,512,513,514,800};
    const double scalars[]={-0.0,0.0,-0.5,0.5,1.5,8191.5,double(INT_MIN),double(INT_MAX),-1e308,1e308,INFINITY,-INFINITY,NAN};
    for(unsigned trial=0;trial<1000;++trial){
        TLinkNativeColorPointsRequest live;PriorPointTables::TLinkNativeColorPointsRequest oldLive;
        TLinkNativeFrameColorsRequest frame;PriorPointTables::TLinkNativeFrameColorsRequest oldFrame;
        TLinkNativeFramePickManyRequest pick;PriorPointTables::TLinkNativeFramePickManyRequest oldPick;
        const unsigned count=trial<8?edges[trial]:trial%29;
        for(unsigned n=0;n<count;++n){
            const double x=trial%3==0?double(next()%8192):trial%3==1?scalars[next()%13]:1e308;
            const double y=trial%3==0?double(next()%8192):trial%3==1?scalars[next()%13]:-1e308;
            const int red=trial%3==0?int(next()%256):INT_MIN,green=int(next()%256),blue=trial%3==1?INT_MAX:int(next()%256);
            live.append(x,y,red,green,blue);oldLive.append(x,y,red,green,blue);sameColors(live,oldLive);
            frame.append(x,y,red,green,blue);oldFrame.append(x,y,red,green,blue);sameColors(frame,oldFrame);
            pick.append(x,y);oldPick.append(x,y);samePick(pick,oldPick);
        }
        assert(live.points.size()<=512&&frame.points.size()<=512&&pick.points.size()<=512);
        assert(live.pointCount<=513&&frame.pointCount<=513&&pick.pointCount<=513);
    }
    // Color tables still validate a late point after storage/count saturation.
    TLinkNativeColorPointsRequest live;TLinkNativeFrameColorsRequest frame;
    for(unsigned n=0;n<600;++n){live.append(0,0,1,2,3);frame.append(0,0,1,2,3);}
    assert(live.tableValid&&frame.tableValid);
    live.append(INFINITY,0,1,2,3);frame.append(0,0,-1,2,3);
    assert(!live.tableValid&&!frame.tableValid&&live.points.size()==512&&frame.points.size()==512);
    // Pick-many retains its existing early no-op only once BOTH limits saturate.
    TLinkNativeFramePickManyRequest pick;PriorPointTables::TLinkNativeFramePickManyRequest oldPick;
    pick.pointCount=oldPick.pointCount=513;pick.tableUnits=oldPick.tableUnits=32768;
    pick.append(INFINITY,0);oldPick.append(INFINITY,0);samePick(pick,oldPick);assert(pick.tableUnits==32769);
    pick.append(123,456);oldPick.append(123,456);samePick(pick,oldPick);assert(pick.points.size()==1);
}
template<size_t Limit> static void boundaryPlans(){
    const size_t sizes[]={0,512},counts[]={0,512,513,SIZE_MAX},units[]={0,Limit?Limit-1:0,Limit,Limit+1,SIZE_MAX};
    const size_t extras[]={0,1,Limit+1,SIZE_MAX};
    const TLinkColorPoint point={1,2,3,4,5};
    for(size_t size:sizes)for(size_t count:counts)for(size_t used:units)for(size_t extra:extras){
        std::vector<TLinkColorPoint> points(size,point);size_t actualCount=count,actualUnits=used;
        // Independent bounded sum: only add operands already known <= Limit.
        const size_t expected=used>Limit||extra>Limit?Limit+1:std::min(Limit+1,used+extra);
        TLinkNativeAppendPoint<Limit>(points,actualCount,actualUnits,point,extra);
        assert(actualUnits==expected&&actualCount==(count<513?count+1:count));
        assert(points.size()==(size<512?size+1:size));
    }
}
struct AllocationTrace {bool denied=false;size_t live=0,attempts=0;};
template<class T> struct PointAllocator {
    using value_type=T;AllocationTrace *trace=nullptr;
    explicit PointAllocator(AllocationTrace *value):trace(value){}
    template<class U> PointAllocator(const PointAllocator<U> &other):trace(other.trace){}
    template<class U> struct rebind {using other=PointAllocator<U>;};
    T *allocate(size_t count){
        ++trace->attempts;if(trace->denied||count>SIZE_MAX/sizeof(T))throw std::bad_alloc();
        void *bytes=std::malloc(count*sizeof(T));if(!bytes)throw std::bad_alloc();++trace->live;return static_cast<T *>(bytes);
    }
    void deallocate(T *bytes,size_t)noexcept{assert(trace->live);--trace->live;std::free(bytes);}
};
template<class T,class U> inline bool operator==(const PointAllocator<T> &a,const PointAllocator<U> &b){return a.trace==b.trace;}
template<class T,class U> inline bool operator!=(const PointAllocator<T> &a,const PointAllocator<U> &b){return !(a==b);}
static void allocationCases(){
    for(bool held:{false,true})for(bool invalid:{false,true}){
        AllocationTrace a,b;
        {
            using Points=std::vector<TLinkColorPoint,PointAllocator<TLinkColorPoint>>;
            Points current{PointAllocator<TLinkColorPoint>(&a)},before{PointAllocator<TLinkColorPoint>(&b)};
            if(held){current.reserve(1);before.reserve(1);current.push_back({1,2,3,4,5});before.push_back({1,2,3,4,5});}
            const auto currentData=current.data(),beforeData=before.data();
            size_t count=held?1:0,oldCount=count,units=17,oldUnits=units;bool valid=true,oldValid=true;
            a.denied=b.denied=true;bool caught=false,oldCaught=false;
            try{TLinkNativeAppendColorPoint<131072>(current,count,units,valid,1.5,2.5,invalid?-1:1,2,3);}catch(const std::bad_alloc &){caught=true;}
            try{PriorPointTables::appendColorBefore(before,oldCount,oldUnits,oldValid,1.5,2.5,invalid?-1:1,2,3);}catch(const std::bad_alloc &){oldCaught=true;}
            assert(caught&&oldCaught&&count==oldCount&&units==oldUnits&&valid==oldValid&&units>17);
            assert(count==(held?1U:0U)&&current.data()==currentData&&before.data()==beforeData);
            assert(current.size()==before.size()&&a.live==b.live&&a.attempts==b.attempts);
            a.denied=b.denied=false;
            TLinkNativeAppendColorPoint<131072>(current,count,units,valid,1.5,2.5,1,2,3);
            PriorPointTables::appendColorBefore(before,oldCount,oldUnits,oldValid,1.5,2.5,1,2,3);
            assert(count==oldCount&&units==oldUnits&&valid==oldValid&&current.size()==before.size());
            const auto &p=current.back(),&q=before.back();assert(p.dx==q.dx&&p.dy==q.dy&&p.r==q.r&&p.g==q.g&&p.b==q.b);
        }
        assert(a.live==0&&b.live==0);
    }
}
void testNativePointTables(){
    goldenPlans();boundaryPlans<32768>();boundaryPlans<131072>();boundaryPlans<0>();allocationCases();
    puts("Native point tables passed: 1000 frozen live/frame/pick-many plans, 512/513 prefixes, distinct byte caps, late validation/early-stop parity, SIZE_MAX and allocation-failure update order with zero live blocks.");
}
