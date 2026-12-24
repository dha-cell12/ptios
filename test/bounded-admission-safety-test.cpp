#include "../shared/TLinkImageStorage.h"
#include "../shared/TLinkOCRPolicy.h"
#include "../shared/TLinkEventPollCore.h"
#include "../shared/TLinkLicenseHotState.h"
#include <cassert>
#include <climits>
#include <cstdio>
#include <stdexcept>
#include <thread>
#include "fixtures/bounded-admission-before-consolidation.inc"
#include "AdmissionScriptsBefore.inc"

static_assert(sizeof(TLinkImageComputeGate)==sizeof(PriorBoundedAdmission::TLinkImageComputeGate),"image gate layout size");
static_assert(sizeof(TLinkOCRAdmission)==sizeof(PriorBoundedAdmission::TLinkOCRAdmission),"OCR owner layout size");
static_assert(sizeof(TLinkEventPollLease)==sizeof(PriorBoundedAdmission::TLinkEventPollLease),"event owner layout size");
static_assert(sizeof(TLinkLicenseAuthorityAdmission)==sizeof(PriorBoundedAdmission::TLinkLicenseAuthorityAdmission),"authority gate layout size");
static_assert(!std::is_copy_constructible<TLinkOCRAdmission>::value&&!std::is_move_constructible<TLinkOCRAdmission>::value,"OCR ownership is not transferable");
static_assert(!std::is_copy_constructible<TLinkEventPollLease>::value&&!std::is_move_constructible<TLinkEventPollLease>::value,"event ownership is not transferable");
template<class Count>struct AtomicScript {
    struct Entry {
        char operation;Count expected,desired;std::memory_order order;
        bool operator==(const Entry &other)const{return operation==other.operation&&expected==other.expected&&desired==other.desired&&order==other.order;}
    };
    Count value,replacement;unsigned failures=0,attempts=0;std::vector<Entry> trace;
    AtomicScript(Count initial,Count changed,unsigned count):value(initial),replacement(changed),failures(count){}
    Count load(std::memory_order order=std::memory_order_seq_cst){trace.push_back(Entry{'L',value,value,order});return value;}
    bool compare_exchange_weak(Count &expected,Count desired,std::memory_order order=std::memory_order_seq_cst){
        trace.push_back(Entry{'C',expected,desired,order});++attempts;
        if(attempts<=failures){if(attempts==failures)value=replacement;expected=value;return false;}
        if(expected!=value){expected=value;return false;}
        value=desired;return true;
    }
};
template<class Count>static void sameScript(bool expected,bool actual,const AtomicScript<Count> &old,const AtomicScript<Count> &now){
    assert(expected==actual&&old.value==now.value&&old.attempts==now.attempts&&old.trace==now.trace);
}
static void scriptCases(){
    const unsigned values[]={0,1,2,7,8,UINT_MAX-1,UINT_MAX};
    const int signedValues[]={INT_MIN,-3,-1,0,1,2,7,8,INT_MAX-1,INT_MAX};
    for(unsigned n=0;n<10000;++n){
        const unsigned initial=values[n%7],replacement=values[(n/7)%7],failures=n%4;
        AtomicScript<unsigned> old(initial,replacement,failures),now=old;
        bool a=PriorAdmissionScripts::image(old),b=TLinkTryBoundedAdmission<std::memory_order_relaxed,std::memory_order_acquire>(now,2U);sameScript(a,b,old,now);
        old=AtomicScript<unsigned>(initial,replacement,failures);now=old;
        a=PriorAdmissionScripts::ocr(old);b=TLinkTryBoundedAdmission(now,2U);sameScript(a,b,old,now);
        old=AtomicScript<unsigned>(initial,replacement,failures);now=old;
        a=PriorAdmissionScripts::authority(old);b=TLinkTryBoundedAdmission(now,8U);sameScript(a,b,old,now);
        const int limit=signedValues[(n/13)%10];
        AtomicScript<int> oldEvent(signedValues[n%10],signedValues[(n/10)%10],failures),nowEvent=oldEvent;
        a=PriorAdmissionScripts::event(oldEvent,limit);b=TLinkTryBoundedAdmission(nowEvent,limit);sameScript(a,b,oldEvent,nowEvent);
    }
}
static void frozenGateCases(){
    PriorBoundedAdmission::TLinkImageComputeGate oldImage;TLinkImageComputeGate image;
    PriorBoundedAdmission::TLinkLicenseAuthorityAdmission oldAuthority;TLinkLicenseAuthorityAdmission authority;
    unsigned imageHeld=0,authorityHeld=0;uint32_t random=7367;
    for(unsigned n=0;n<100000;++n){
        random=random*1664525U+1013904223U;
        if(imageHeld&&random%3==0){oldImage.leave();image.leave();--imageHeld;}
        else {const bool a=oldImage.enter(),b=image.enter();assert(a==b);if(b)++imageHeld;}
        if(authorityHeld&&random%5==0){oldAuthority.release();authority.release();--authorityHeld;}
        else {const bool a=oldAuthority.acquire(),b=authority.acquire();assert(a==b);if(b)++authorityHeld;}
        assert(imageHeld<=2&&authorityHeld<=8&&oldAuthority.active()==authority.active()&&authority.active()==authorityHeld);
    }
    while(imageHeld){oldImage.leave();image.leave();--imageHeld;}
    while(authorityHeld){oldAuthority.release();authority.release();--authorityHeld;}
    assert(authority.active()==0);
}
static void ownerCases(){
    for(unsigned n=0;n<10000;++n){
        std::atomic<unsigned> a{0},b{0};
        try{
            PriorBoundedAdmission::TLinkOCRAdmission oldOuter(a);TLinkOCRAdmission outer(b);assert(bool(oldOuter)&&bool(outer));
            {
                PriorBoundedAdmission::TLinkOCRAdmission oldInner(a);TLinkOCRAdmission inner(b);assert(bool(oldInner)&&bool(inner));
                {PriorBoundedAdmission::TLinkOCRAdmission oldDenied(a);TLinkOCRAdmission denied(b);assert(!bool(oldDenied)&&!bool(denied));}
                assert(a.load()==2&&b.load()==2);
                if(n%2)throw std::runtime_error("owner unwind");
            }
            assert(a.load()==1&&b.load()==1);
        }catch(const std::runtime_error &){}
        assert(a.load()==0&&b.load()==0);
        const int limit=n%11==0?INT_MAX:int(n%9),initial=n%11==0?INT_MAX-1:int(n%10);
        std::atomic<int> oldActive{initial},active{initial};
        {
            PriorBoundedAdmission::TLinkEventPollLease old(oldActive,limit);TLinkEventPollLease now(active,limit);
            assert(old.admitted()==now.admitted()&&oldActive.load()==active.load());
            assert(old.finish()==now.finish());assert(old.finish()==now.finish());
            old.cancel();now.cancel();assert(old.cancelled()&&now.cancelled());
            assert(oldActive.load()==initial&&active.load()==initial);
        }
        assert(oldActive.load()==initial&&active.load()==initial);
    }
}
template<class Enter,class Leave>static void stressGate(unsigned limit,Enter enter,Leave leave){
    std::atomic<unsigned> inside{0},accepted{0};std::atomic<bool> start{false};std::vector<std::thread> workers;
    for(unsigned n=0;n<8;++n)workers.emplace_back([&]{
        while(!start.load())std::this_thread::yield();
        for(unsigned i=0;i<10000;++i)if(enter()){
            const unsigned count=inside.fetch_add(1)+1;assert(count<=limit);accepted.fetch_add(1);
            if(i%31==0)std::this_thread::yield();
            assert(inside.fetch_sub(1)>0);leave();
        }
    });
    start.store(true);
    for(auto &worker:workers){worker.join();}
    assert(inside.load()==0&&accepted.load()>0);
    for(unsigned n=0;n<limit;++n){assert(enter());}
    assert(!enter());
    for(unsigned n=0;n<limit;++n)leave();
}
static void concurrentCases(){
    TLinkImageComputeGate image;stressGate(2,[&]{return image.enter();},[&]{image.leave();});
    TLinkLicenseAuthorityAdmission authority;stressGate(8,[&]{return authority.acquire();},[&]{authority.release();});assert(authority.active()==0);
    // Real scope owners, including destructor-after-explicit-finish/cancel.
    std::atomic<unsigned> ocrActive{0},ocrInside{0};std::atomic<int> eventActive{0},eventInside{0};
    std::vector<std::thread> workers;
    for(unsigned n=0;n<8;++n)workers.emplace_back([&]{
        for(unsigned i=0;i<10000;++i){
            {TLinkOCRAdmission lease(ocrActive);if(bool(lease)){
                const unsigned count=ocrInside.fetch_add(1)+1;assert(count<=2);
                if(i%31==0)std::this_thread::yield();
                assert(ocrInside.fetch_sub(1)>0);
            }}
            {TLinkEventPollLease lease(eventActive);if(lease.admitted()){
                const int count=eventInside.fetch_add(1)+1;assert(count<=8);
                if(i%31==0)std::this_thread::yield();
                assert(eventInside.fetch_sub(1)>0);
            }
            if(i%2)lease.cancel();else assert(lease.finish());}
        }
    });
    for(auto &worker:workers){worker.join();}
    assert(ocrActive.load()==0&&eventActive.load()==0&&ocrInside.load()==0&&eventInside.load()==0);
}
template<class Lease>static void finishRace(){
    for(unsigned mixed=0;mixed<2;++mixed){
        std::atomic<int> active{0};Lease lease(active);assert(lease.admitted());
        std::atomic<unsigned> finished{0};std::vector<std::thread> workers;
        for(unsigned n=0;n<8;++n)workers.emplace_back([&,n]{
            for(unsigned i=0;i<1000;++i){if(mixed&&(i+n)%2)lease.cancel();else if(lease.finish())finished.fetch_add(1);}
        });
        for(auto &worker:workers)worker.join();
        assert(active.load()==0&&(mixed?finished.load()<=1:finished.load()==1));
        lease.cancel();assert(lease.cancelled()&&!lease.finish()&&active.load()==0);
    }
}
void testBoundedAdmissions(){
    scriptCases();frozenGateCases();ownerCases();concurrentCases();
    finishRace<PriorBoundedAdmission::TLinkEventPollLease>();finishRace<TLinkEventPollLease>();
    puts("Bounded admission passed: 40k frozen memory-order/CAS-retry traces, 100k image/authority actions, 10k nested/denied/unwind/event lifecycles, four 8x10k concurrent domains, finish/cancel races and unchanged owner state sizes.");
}
