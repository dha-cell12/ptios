#include "../shared/TLinkTemplatePolicy.h"
#include "../shared/TLinkNativeFrameRelease.h"
#include "../shared/TLinkNativeImageRelease.h"
#include <cassert>
#include <cstdio>
#include <stdexcept>
#include <unordered_map>

struct StorePayload {
    std::shared_ptr<TLinkImageCharge> charge;
    std::vector<uint8_t> pixels;
    uint64_t createdAtMs=0,expiresAtMs=0;
    std::string ownerSessionId,ownerRunId,ownerRuntime;
    uint32_t identity=0;
};
using ZXFrameObject=StorePayload;
using ZXImageObject=StorePayload;
using ZXFrameRef=std::shared_ptr<const ZXFrameObject>;
using ZXImageRef=std::shared_ptr<const ZXImageObject>;
static std::unordered_map<uint32_t,ZXFrameRef> gFrameStore;
static std::unordered_map<uint32_t,ZXImageRef> gImageStore;
static const size_t kMaxFrameObjects=3;
static unsigned rearms=0,matchFault=0;
static bool timerAvailable=true,rearmFault=false;
static std::vector<uint32_t> matchedIds;
static bool zx_rearmFrameExpiryLocked(){++rearms;if(rearmFault)throw std::runtime_error("rearm");return timerAvailable;}
#include "ImageOwnerUnderTest.inc"
static bool frameMatches(const ZXFrameObject &value,const std::string &session,const std::string &run,const std::string &runtime){
    matchedIds.push_back(value.identity);if(matchedIds.size()==matchFault)throw std::runtime_error("match");
    return zx_ownerMatchesFrame(value,session,run,runtime);
}
static bool imageMatches(const ZXImageObject &value,const std::string &session,const std::string &run,const std::string &runtime){
    matchedIds.push_back(value.identity);if(matchedIds.size()==matchFault)throw std::runtime_error("match");
    return zx_ownerMatchesImage(value,session,run,runtime);
}
#include "StoreOpsAdaptersBefore.inc"
#include "StoreOpsAdaptersUnderTest.inc"

struct Outcome {
    size_t removed=0,heldBytes=0;unsigned timers=0;bool threw=false;
    std::vector<uint32_t> frames,images,matches;
};
template<class Store>static std::vector<uint32_t> keys(const Store &store){
    std::vector<uint32_t> result;for(const auto &entry:store)result.push_back(entry.first);
    std::sort(result.begin(),result.end());return result;
}
static std::shared_ptr<const StorePayload> payload(TLinkImageMemory &memory,uint32_t id,bool frame,unsigned trial){
    auto p=std::make_shared<StorePayload>();p->identity=id;p->createdAtMs=trial%3?uint64_t((trial+id)%5):9;
    p->expiresAtMs=trial%2?uint64_t((trial+id)%17):UINT64_MAX;
    p->ownerSessionId=id%2?"a":"b";p->ownerRunId=id%3?"run":"other";
    p->ownerRuntime=id%5?"js":std::string("js\0tail",7);
    p->charge=memory.reserve(frame?TLinkImageKind::Frame:TLinkImageKind::Image,32);assert(p->charge);
    p->pixels.assign(32,uint8_t(id));return p;
}
static Outcome invoke(bool old,unsigned trial){
    assert(gFrameStore.empty()&&gImageStore.empty());matchedIds.clear();rearms=0;matchFault=trial%31==0?3:0;
    timerAvailable=trial%7!=0;rearmFault=trial%97==0;
    TLinkImageMemory memory(4096,4096,8192);std::vector<ZXFrameRef> held;
    for(uint32_t id=1;id<=trial%13;++id){
        gFrameStore.emplace(id,payload(memory,id,true,trial));gImageStore.emplace(id,payload(memory,id,false,trial));
        if(id%3==0){held.push_back(gFrameStore.at(id));held.push_back(gImageStore.at(id));}
    }
    Outcome out;TLinkNativeFrameReleaseRequest frame;TLinkNativeImageReleaseRequest image;
    frame.frameId=image.imageId=trial%17;frame.all=image.all=trial%3!=0;frame.scoped=image.scoped=trial%5!=0;
    if(trial%4==0)frame.sessionId=image.sessionId="a";
    if(trial%4==1)frame.runId=image.runId="run";
    if(trial%4==2)frame.runtime=image.runtime=trial%8==2?"js ":std::string("js\0tail",7);
    try{
        if(trial%3==0){
            if(old)PriorStoreOps::zx_cleanupFramesLocked(trial%19);else CurrentStoreOps::zx_cleanupFramesLocked(trial%19);
        }
        if(trial%7==0){if(old)PriorStoreOps::zx_trimFramesLocked();else CurrentStoreOps::zx_trimFramesLocked();}
        out.removed=old?PriorStoreOps::releaseStoredFrames(frame):CurrentStoreOps::releaseStoredFrames(frame);
        out.removed+=old?PriorStoreOps::releaseStoredImages(image):CurrentStoreOps::releaseStoredImages(image);
    }catch(const std::runtime_error &){out.threw=true;}
    out.frames=keys(gFrameStore);out.images=keys(gImageStore);out.matches=matchedIds;out.timers=rearms;
    gFrameStore.clear();gImageStore.clear();out.heldBytes=memory.stats().total;
    assert(out.heldBytes==held.size()*32);
    for(const auto &reader:held)assert(reader->pixels.size()==32&&reader->pixels.back()==uint8_t(reader->identity));
    held.clear();assert(memory.stats().total==0);return out;
}
static void adapterCases(){
    for(unsigned trial=0;trial<20000;++trial){
        const Outcome old=invoke(true,trial),now=invoke(false,trial);
        const bool same=old.removed==now.removed&&old.heldBytes==now.heldBytes&&old.timers==now.timers&&old.threw==now.threw&&
            old.frames==now.frames&&old.images==now.images&&old.matches==now.matches;
        if(!same){printf("Store adapter parity failure: trial=%u old/new removed=%zu/%zu timers=%u/%u frames=%zu/%zu images=%zu/%zu\n",trial,
            old.removed,now.removed,old.timers,now.timers,old.frames.size(),now.frames.size(),old.images.size(),now.images.size());fflush(stdout);}
        assert(same);
    }
    rearmFault=false;matchFault=0;
}
struct AllocationState {size_t calls=0,fail=0,live=0;};
template<class T>struct KeyAllocator {
    using value_type=T;AllocationState *state=nullptr;
    KeyAllocator()=default;explicit KeyAllocator(AllocationState &s):state(&s){}
    template<class U>KeyAllocator(const KeyAllocator<U> &other):state(other.state){}
    T *allocate(size_t n){assert(state);if(++state->calls==state->fail)throw std::bad_alloc();T *p=std::allocator<T>().allocate(n);state->live+=n;return p;}
    void deallocate(T *p,size_t n){assert(state&&state->live>=n);state->live-=n;std::allocator<T>().deallocate(p,n);}
    template<class U>bool operator==(const KeyAllocator<U> &other)const{return state==other.state;}
    template<class U>bool operator!=(const KeyAllocator<U> &other)const{return !(*this==other);}
};
static void failureCases(){
    using Store=std::unordered_map<uint32_t,unsigned>;
    for(unsigned size=0;size<=64;++size)for(size_t fail=0;fail<9;++fail){
        Store store;for(uint32_t id=0;id<size;++id)store.emplace(id,id);
        const Store original=store;AllocationState state;state.fail=fail;bool threw=false;size_t removed=0;
        try{removed=TLinkImageStoreRelease(store,uint32_t(0),true,true,[](unsigned){return true;},KeyAllocator<uint32_t>(state));}catch(const std::bad_alloc &){threw=true;}
        assert(state.live==0);
        if(threw)assert(store==original);else assert(removed==size&&store.empty());
    }
    for(unsigned fault=1;fault<=16;++fault){
        Store store;for(uint32_t id=0;id<16;++id)store.emplace(id,id);
        const Store original=store;unsigned calls=0;bool threw=false;
        try{TLinkImageStoreRelease(store,uint32_t(0),true,true,[&](unsigned){if(++calls==fault)throw std::runtime_error("match");return true;});}catch(const std::runtime_error &){threw=true;}
        assert(threw&&store==original);
        calls=0;threw=false;
        try{TLinkImageStoreEvictOldest(store,[&](const Store::value_type &a,const Store::value_type &b){if(++calls==fault)throw std::runtime_error("compare");return a.first<b.first;});}catch(const std::runtime_error &){threw=true;}
        assert(threw&&store==original);
        Store expected=store;calls=0;
        for(const auto &entry:store){if(++calls==fault)break;if(entry.second%2==0)expected.erase(entry.first);}
        calls=0;threw=false;
        try{TLinkImageStoreEraseIf(store,[&](unsigned value){if(++calls==fault)throw std::runtime_error("expiry");return value%2==0;});}catch(const std::runtime_error &){threw=true;}
        assert(threw&&store==expected);
    }
    Store store;store.emplace(1,1);unsigned calls=0;
    const auto matches=[&](unsigned)->bool{++calls;throw std::runtime_error("unused predicate");};
    assert(TLinkImageStoreRelease(store,uint32_t(1),false,false,matches)==1&&calls==0);
    store.emplace(1,1);assert(TLinkImageStoreRelease(store,uint32_t(99),true,false,matches)==1&&calls==0);
    assert(TLinkImageStoreRelease(store,uint32_t(99),false,true,matches)==0&&calls==0);
    assert(!TLinkImageStoreEvictOldest(store,[](const Store::value_type &a,const Store::value_type &b){return a.first<b.first;}));
}
struct CacheValue {
    unsigned id;size_t &live;
    CacheValue(unsigned value,size_t &count):id(value),live(count){++live;}
    ~CacheValue(){assert(live);--live;}
};
static void lruCases(){
    using Value=std::shared_ptr<CacheValue>;
    size_t oldLive=0,newLive=0;PriorStoreOps::TLinkTemplateLRU<Value> old;TLinkTemplateLRU<Value> now;
    Value oldHeld,newHeld;uint32_t random=9811;
    for(unsigned n=0;n<100000;++n){
        random=random*1664525U+1013904223U;const std::string key=std::to_string((random>>8)%23);
        switch(random%5){
            case 0:case 1:old.put(key,std::make_shared<CacheValue>(n,oldLive),(random>>16)%8+1);now.put(key,std::make_shared<CacheValue>(n,newLive),(random>>16)%8+1);break;
            case 2:{Value a=old.get(key),b=now.get(key);assert(bool(a)==bool(b));if(a)assert(a->id==b->id);if(n%7==0){oldHeld=a;newHeld=b;}break;}
            case 3:assert(old.evict()==now.evict());break;
            default:if(n%17==0){old.clear();now.clear();}break;
        }
        assert(old.size()==now.size()&&oldLive==newLive);
    }
    old.clear();now.clear();assert(oldLive==newLive);oldHeld.reset();newHeld.reset();assert(oldLive==0&&newLive==0);
}
int main(){
    adapterCases();failureCases();lruCases();
    puts("Image store operations passed: 20k complete frozen release/expiry/trim/timer/owner traces, held-reader charges, key-allocation/predicate/comparison unwind, 100k frozen LRU operations and zero final charges/owners.");
}
