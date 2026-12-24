#include "../shared/TLinkFrameLifecycle.h"
#include <atomic>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <new>
#include <thread>

static std::atomic<int> failAfter{-1};
void *operator new(size_t bytes){
    int remaining=failAfter.load();
    if(remaining>=0){if(!remaining)throw std::bad_alloc();failAfter.store(remaining-1);}
    if(void *value=std::malloc(bytes?bytes:1)){return value;}
    throw std::bad_alloc();
}
void operator delete(void *value)noexcept{std::free(value);}
void operator delete(void *value,size_t)noexcept{std::free(value);}
void *operator new[](size_t bytes){return ::operator new(bytes);}
void operator delete[](void *value)noexcept{std::free(value);}
void operator delete[](void *value,size_t)noexcept{std::free(value);}
using namespace TLinkFrameLifecycle;
static std::atomic<int> live{0};
struct Payload {
    std::shared_ptr<TLinkImageCharge> charge;std::function<void()> dropped;
    Payload(){++live;}
    ~Payload(){if(dropped)dropped();--live;}
};
using Value=std::shared_ptr<Payload>;
using Frames=Store<Value>;
static Value payload(TLinkImageMemory &memory,size_t bytes=8){
    auto value=std::make_shared<Payload>();value->charge=memory.reserve(TLinkImageKind::Frame,bytes);assert(value->charge);return value;
}
static void policyCases(){
    size_t bytes=0;
    assert(payloadBytes(2,3,8,0,bytes)&&bytes==48);
    assert(payloadBytes(2,3,16,64,bytes)&&bytes==112);
    assert(!payloadBytes(0,3,8,0,bytes)&&!payloadBytes(8193,1,32772,0,bytes));
    assert(!payloadBytes(8192,8192,32768,0,bytes));
    assert(!payloadBytes(1,2,SIZE_MAX,0,bytes)&&!payloadBytes(1,1,1,SIZE_MAX,bytes));
    assert(fresh(100,200,100,0)&&fresh(100,200,150,50));
    assert(!fresh(100,200,151,50)&&!fresh(100,200,200,0));
    assert(!fresh(100,200,99,0)&&!fresh(100,200,UINT64_MAX,0));
    assert(TLinkImageExpiry(UINT64_MAX-2,1000)==UINT64_MAX);
    assert(!expired(UINT64_MAX-2,UINT64_MAX,UINT64_MAX-1));
    assert(expired(UINT64_MAX-2,UINT64_MAX,UINT64_MAX));
}
static void storeCases(){
    TLinkImageMemory memory(1024,1024,2048);Frames frames(4);
    const Owner a{"session-a","run-1","trollstore"},b{"session-b","run-1","trollstore"};
    const uint32_t newer=frames.publish(payload(memory),a,20,120,20);
    const uint32_t oldest=frames.publish(payload(memory),b,10,110,20);
    const uint32_t tieFirst=frames.publish(payload(memory),a,15,115,20);
    const uint32_t tieLast=frames.publish(payload(memory),a,15,115,20);
    auto held=frames.snapshot(oldest,20);assert(held&&frames.count()==4);
    const uint32_t next=frames.publish(payload(memory),a,30,130,30);
    assert(next&&!frames.snapshot(oldest,30)&&held&&memory.stats().frames==40);
    frames.publish(payload(memory),a,30,130,30);
    assert(!frames.snapshot(tieFirst,30)&&frames.snapshot(tieLast,30));
    assert(frames.snapshot(newer,119)&&!frames.snapshot(newer,120));
    assert(frames.nextExpiry()==130||frames.nextExpiry()==115);
    assert(frames.expire(130)>0&&frames.count()==0&&held&&memory.stats().frames==8);
    held.reset();assert(memory.stats().frames==0);
    assert(!frames.publish(payload(memory),a,100,110,110));
    assert(!frames.publish(payload(memory),a,100,110,99));
    assert(frames.count()==0&&memory.stats().frames==0);
    const Owner a2{"session-a","run-2","trollstore"},foreign{"session-a","run-1","other"};
    const auto aId=frames.publish(payload(memory),a,1,100,1);
    frames.publish(payload(memory),a2,1,100,1);frames.publish(payload(memory),b,1,100,1);
    frames.publish(payload(memory),foreign,1,100,1);
    assert(frames.release(0,true,&a)==1&&!frames.snapshot(aId,2)&&frames.count()==3);
    assert(frames.release(0,true,&a,true)==1&&frames.count()==2);
    const Owner missing{};assert(frames.release(0,true,&missing)==0);
    assert(frames.release(0,true)==2&&memory.stats().total==0);
    auto reentry=payload(memory);reentry->dropped=[&]{assert(frames.count()==0);};
    frames.publish(std::move(reentry),a,1,2,1);
    // Expiry/release retirement must allocate nothing, even under allocation failure.
    failAfter=0;assert(frames.expire(2)==1);assert(failAfter==0);failAfter=-1;
    assert(live==0&&memory.stats().total==0);
}
static void budgetCases(){
    const size_t mib=1024*1024;
    TLinkImageMemory memory(96*mib,64*mib,128*mib);Frames frames(4);Owner owner{"s","r","trollstore"};
    auto held=payload(memory,64*mib);auto image=memory.reserve(TLinkImageKind::Image,64*mib);
    assert(image&&memory.stats().total==128*mib&&!memory.reserve(TLinkImageKind::Frame,1));
    auto id=frames.publish(held,owner,1,10,1);assert(id);
    frames.release(id,false);assert(frames.count()==0&&!memory.reserve(TLinkImageKind::Frame,1));
    held.reset();assert(memory.stats().frames==0&&memory.stats().images==64*mib);
    auto pending=memory.reserve(TLinkImageKind::Frame,64*mib);assert(pending&&!memory.reserve(TLinkImageKind::Frame,1));
    pending.reset();image.reset();assert(memory.stats().total==0);
}
static void failureCases(){
    Owner owner{std::string(64,'s'),std::string(64,'r'),"trollstore"};
    for(int fault=0;fault<8;++fault){
        TLinkImageMemory memory(1024,1024,2048);Frames frames(1);
        const auto old=frames.publish(payload(memory),owner,1,100,1);auto pending=payload(memory);
        bool threw=false;failAfter=fault;
        try{(void)frames.publish(pending,owner,2,100,2);}catch(const std::bad_alloc &){threw=true;}
        failAfter=-1;
        assert(frames.count()==1);
        if(threw){assert(frames.snapshot(old,2));}
        frames.release(0,true);pending.reset();assert(memory.stats().total==0);
    }
}
static void transactionCases(){
    TLinkImageMemory memory(64,64,128);Frames frames(4);Owner owner{"s","r","trollstore"};
    uint32_t ids[4];
    for(unsigned n=0;n<4;++n)ids[n]=frames.publish(payload(memory),owner,n+1,100,n+1);
    auto reader=frames.snapshot(ids[0],5);
    {
        auto full=memory.reserve(TLinkImageKind::Frame,32);assert(full);
        assert(!memory.reserve(TLinkImageKind::Frame,1));
        for(auto id:ids)assert(frames.snapshot(id,5));
    }
    // Render/TTL failures occur before publish; rejected and throwing commits
    // must also preserve every previous handle, including a held oldest reader.
    assert(!frames.publish(payload(memory),owner,5,6,6));
    auto pending=payload(memory);
    assert(!frames.publishIf(pending,owner,5,100,5,[](uint32_t){return false;}));
    bool threw=false;
    try{frames.publishIf(pending,owner,5,100,5,[](uint32_t)->bool{throw 7;});}catch(int){threw=true;}
    assert(threw&&frames.count()==4);
    for(auto id:ids)assert(frames.snapshot(id,5));
    auto next=frames.publishIf(pending,owner,5,100,5,[](uint32_t id){return id!=0;});
    assert(next&&!frames.snapshot(ids[0],5)&&reader&&memory.stats().frames==40);
    frames.release(0,true);pending.reset();assert(memory.stats().frames==8);
    reader.reset();assert(memory.stats().total==0);
    // Reject/unwind releases the pending payload outside the store mutex.
    auto reentry=payload(memory);reentry->dropped=[&]{assert(frames.count()==0);};
    assert(!frames.publishIf(std::move(reentry),owner,5,100,5,[](uint32_t){return false;}));
    assert(memory.stats().total==0);
}
static void cancellationCases(){
    auto cancellation=std::make_shared<TLinkNativeCancellation>();
    auto parent=std::make_shared<TLinkNativeBudget>(cancellation,0,16,false,true);
    TLinkNativeBudgetScope scope(parent);RequestStop request(TLinkCurrentNativeBudget());
    bool closed=false;assert(!request.stopped([&]{return closed;}));
    closed=true;assert(request.stopped([&]{return closed;}));
    closed=false;assert(request.stopped([&]{return closed;})); // Old run cannot revive.
    assert(TLinkCurrentNativeBudget()==parent&&!parent->stopped());
    RequestStop child(parent);cancellation->cancel();assert(child.stopped([]{return false;}));
    auto expired=std::make_shared<TLinkNativeBudget>(nullptr,1,16);
    RequestStop deadline(expired);assert(deadline.stopped([]{return false;}));
    auto output=std::make_shared<TLinkNativeBudget>(nullptr,0,1,false,true);
    RequestStop bounded(output);assert(!output->outputAllowed(2)&&bounded.stopped([]{return false;}));
    for(unsigned run=1;run<=100000;++run){
        RequestStop local(nullptr);unsigned generation=run;
        assert(!local.stopped([&]{return generation!=run;}));
        ++generation;assert(local.stopped([&]{return generation!=run;}));
        generation=run;assert(local.stopped([&]{return generation!=run;}));
    }
}
static void lifecycleCases(){
    TLinkImageMemory memory(1024,1024,2048);Frames frames(4);Owner owner{"s","r","trollstore"};
    for(unsigned n=0;n<100000;++n){
        const uint64_t start=uint64_t(n)*10+1;
        const auto id=frames.publish(payload(memory),owner,start,start+5,start);
        auto reader=frames.snapshot(id,start+1);assert(reader&&frames.nextExpiry()==start+5);
        if(n%2)assert(frames.expire(start+5)==1);else assert(frames.release(id,false)==1);
        assert(frames.count()==0&&memory.stats().frames==8);
        reader.reset();assert(memory.stats().total==0);
    }
    std::vector<std::thread> workers;
    for(unsigned worker=0;worker<8;++worker)workers.emplace_back([&,worker]{
        Owner local{std::to_string(worker),"run","trollstore"};
        for(unsigned n=0;n<10000;++n){
            const auto id=frames.publish(payload(memory),local,1,100000,1);
            auto reader=frames.snapshot(id,2);frames.release(0,true,&local);
        }
    });
    for(auto &worker:workers)worker.join();
    frames.release(0,true);assert(live==0&&memory.stats().total==0);
}
int main(){policyCases();storeCases();budgetCases();failureCases();transactionCases();cancellationCases();lifecycleCases();
    std::puts("TrollStore frame core passed: latched request cancellation and parent deadlines/output, transactional eviction/refusal/throw/reentry, TTL/max-age/clock faults, scoped owners, retained/pending 96/64/128-MiB charges, allocation unwind, 100k lifecycles and 80k concurrent operations; zero final payload charges.");
}
