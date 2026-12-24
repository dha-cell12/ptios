#include "../shared/TLinkSaturatedTime.h"
#include "../shared/TLinkGestureTiming.h"
#include "../shared/TLinkImageStorage.h"
#include "../shared/TLinkHelperSocketIO.h"
#include "../shared/TLinkHelperRuntimeWait.h"
#include "../shared/TLinkLicenseRetry.h"
#include <cassert>
#include <climits>
#include <cstdio>
#include <type_traits>
#include "fixtures/saturated-time-before-consolidation.inc"

static_assert(TLinkSaturatedTimeAdd(0,0)==0,"constant zero target");
static_assert(TLinkSaturatedTimeAdd(UINT64_MAX,0)==UINT64_MAX,"constant exact maximum");
static_assert(TLinkSaturatedTimeAdd(UINT64_MAX,1)==UINT64_MAX,"constant overflow saturation");
static_assert(TLinkSaturatedTimeAdd(UINT64_MAX-3,3)==UINT64_MAX,"constant exact boundary");
static_assert(sizeof(TLinkGestureTimeline)==sizeof(PriorSaturatedTime::Gesture::TLinkGestureTimeline),"gesture state unchanged");
static_assert(alignof(TLinkGestureTimeline)==alignof(PriorSaturatedTime::Gesture::TLinkGestureTimeline),"gesture alignment unchanged");
static_assert(sizeof(TLinkHelperIO::Deadline)==sizeof(PriorSaturatedTime::Socket::Deadline),"socket deadline state unchanged");
static_assert(alignof(TLinkHelperIO::Deadline)==alignof(PriorSaturatedTime::Socket::Deadline),"socket deadline alignment unchanged");
static_assert(sizeof(TLinkHelperRuntimeWindow)==sizeof(PriorSaturatedTime::Runtime::TLinkHelperRuntimeWindow),"runtime window state unchanged");
static_assert(alignof(TLinkHelperRuntimeWindow)==alignof(PriorSaturatedTime::Runtime::TLinkHelperRuntimeWindow),"runtime window alignment unchanged");
static_assert(std::is_trivially_copyable<TLinkHelperIO::Deadline>::value,"deadline remains a copyable value");

// Unsigned carry is defined arithmetic and independent of the production
// subtraction guard. No floating-point clock or rounding participates.
static uint64_t saturatedOracle(uint64_t start,uint64_t span){
    const uint64_t sum=start+span;
    return sum<start?UINT64_MAX:sum;
}
static uint64_t nextRandom(uint64_t &state){
    state^=state<<13;state^=state>>7;state^=state<<17;return state;
}
static void arithmeticCase(uint64_t start,uint64_t span){
    const uint64_t expected=saturatedOracle(start,span);
    assert(TLinkSaturatedTimeAdd(start,span)==expected);
    assert(TLinkSaturatedTimeAdd(span,start)==expected);
    assert(TLinkImageExpiry(start,span)==expected);
    assert(TLinkImageExpiry(start,span)==PriorSaturatedTime::Image::TLinkImageExpiry(start,span));
    assert(TLinkLicenseRetry::Deadline(start,span)==expected);
    assert(TLinkLicenseRetry::Deadline(start,span)==PriorSaturatedTime::Retry::Deadline(start,span));
    assert(expected>=start&&expected>=span);
}
static void socketCase(uint64_t start,int timeout,uint64_t now){
    const TLinkHelperIO::Deadline actual(start,timeout);
    const PriorSaturatedTime::Socket::Deadline before(start,timeout);
    assert(actual.valid==before.valid&&actual.end==before.end);
    assert(actual.remaining(now)==before.remaining(now));
    const uint64_t expectedEnd=timeout>0?saturatedOracle(start,uint64_t(timeout>30000?30000:timeout)):0;
    assert(actual.valid==(timeout>0)&&actual.end==expectedEnd);
    const uint64_t difference=now<expectedEnd?expectedEnd-now:0;
    const int expected=timeout<=0?0:int(difference>30000?30000:difference);
    assert(actual.remaining(now)==expected);
    assert(actual.remaining(actual.end)==0);
    assert(actual.remaining(UINT64_MAX)==0);
    if(actual.valid&&actual.end){assert(actual.remaining(actual.end-1)==1);}
    // Sender constraining still only narrows an admitted window; copying a
    // deadline cannot restart it or change the original value.
    auto copied=actual;
    if(copied.valid){copied.end=std::min(copied.end,now);}
    assert(copied.remaining(now)==0&&actual.end==expectedEnd);
}
static void runtimeCase(uint64_t start,uint64_t duration,uint64_t now,int maximum){
    const TLinkHelperRuntimeWindow actual(start,duration);
    const PriorSaturatedTime::Runtime::TLinkHelperRuntimeWindow before(start,duration);
    assert(actual.expired(now)==before.expired(now));
    assert(actual.budget(now,maximum)==before.budget(now,maximum));
    const uint64_t end=saturatedOracle(start,duration>300000?300000:duration);
    const uint64_t difference=now<end?end-now:0;
    const int expected=maximum<=0?0:int(std::min(difference,uint64_t(maximum)));
    assert(actual.budget(now,maximum)==expected&&actual.expired(now)==(now>=end));
    assert(actual.expired(end)&&actual.budget(end,INT_MAX)==0);
    if(end){assert(!actual.expired(end-1)&&actual.budget(end-1,INT_MAX)==1);}
}
static void gestureCase(uint64_t start,uint64_t duration,uint64_t now,unsigned intervals,unsigned step){
    const TLinkGestureTimeline actual(start,duration);
    const PriorSaturatedTime::Gesture::TLinkGestureTimeline before(start,duration);
    assert(actual.target(step,intervals)==before.target(step,intervals));
    assert(actual.remaining(now,step,intervals)==before.remaining(now,step,intervals));
    assert(actual.target(0,intervals)==start);
    if(intervals){
        const uint64_t end=saturatedOracle(start,duration);
        assert(actual.target(intervals,intervals)==end);
        assert(actual.target(UINT_MAX,intervals)==end);
        if(step<intervals){assert(actual.target(step,intervals)<=actual.target(step+1,intervals));}
    }else{assert(actual.target(step,0)==start);}
    const uint64_t at=actual.target(step,intervals);
    assert(actual.remaining(at,step,intervals)==0);
    if(at){assert(actual.remaining(at-1,step,intervals)==1);}
}
static void edgeCases(){
    const uint64_t values[]={0,1,2,29999,30000,30001,299999,300000,300001,
        uint64_t(INT_MAX),uint64_t(UINT_MAX),UINT64_MAX/2,UINT64_MAX/2+1,UINT64_MAX-300000,
        UINT64_MAX-30000,UINT64_MAX-2,UINT64_MAX-1,UINT64_MAX};
    const int timeouts[]={INT_MIN,-1,0,1,29999,30000,30001,INT_MAX};
    const unsigned counts[]={0,1,2,3,512,UINT_MAX};
    for(const uint64_t start:values){
        for(const uint64_t span:values){
            arithmeticCase(start,span);
            for(const int timeout:timeouts){
                socketCase(start,timeout,span);
                runtimeCase(start,span,span,timeout);
            }
            for(const unsigned intervals:counts){
                gestureCase(start,span,span,intervals,intervals/2);
                gestureCase(start,span,start,intervals,UINT_MAX);
            }
        }
    }
    // Saturation is the existing caller policy, including immediate expiry at
    // the maximum clock value and different zero-duration validity flags.
    const TLinkHelperIO::Deadline absent(UINT64_MAX,0),saturated(UINT64_MAX,1);
    assert(!absent.valid&&saturated.valid&&saturated.end==UINT64_MAX);
    assert(absent.remaining(0)==0&&saturated.remaining(UINT64_MAX)==0);
    assert(TLinkHelperRuntimeWindow(UINT64_MAX,0).expired(UINT64_MAX));
    assert(TLinkImageExpiry(UINT64_MAX,0)==UINT64_MAX);
}
void testSaturatedTimes(){
    edgeCases();
    uint64_t state=0xa4e51b9362c77d09ULL;
    for(unsigned n=0;n<100000;++n){
        uint64_t start=nextRandom(state),span=nextRandom(state),now=nextRandom(state);
        if(n%3==0){start=UINT64_MAX-(start%300002);span%=300002;now=start;}
        if(n%3==1){start%=1000000;span%=1000000;now=start+span;}
        arithmeticCase(start,span);
        const int timeout=n%7?int(nextRandom(state)%60002)-1:INT_MIN;
        socketCase(start,timeout,now);
        runtimeCase(start,span,now,n%11?int(nextRandom(state)%600002)-1:INT_MAX);
        const unsigned intervals=n%9?unsigned(nextRandom(state)):0;
        gestureCase(start,span,now,intervals,unsigned(nextRandom(state)));
    }
    std::puts("Saturated time passed: five complete preceding adapters, 100k unsigned-carry/target/remaining cases, exact UINT64 limits, zero/invalid/capped windows, endpoint/order and unchanged value layouts.");
}
