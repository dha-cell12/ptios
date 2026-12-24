#include "../shared/TLinkFrameLifecycle.h"
#include "../shared/TLinkImageRegion.h"
#include <atomic>
#include <cassert>
#include <cstdlib>
#include <cstdio>
#include <functional>
#include <new>
#include <thread>
static std::atomic<int> allocationFailure{-1};
void *operator new(size_t size){
    const int left=allocationFailure.load();
    if(left>=0){if(!left)throw std::bad_alloc();allocationFailure=left-1;}
    if(void *value=std::malloc(size?size:1))return value;
    throw std::bad_alloc();
}
void operator delete(void *value)noexcept{std::free(value);}
void operator delete(void *value,size_t)noexcept{std::free(value);}
void *operator new[](size_t size){return ::operator new(size);}
void operator delete[](void *value)noexcept{std::free(value);}
void operator delete[](void *value,size_t)noexcept{std::free(value);}
using namespace TLinkFrameLifecycle;
struct Image {
    std::shared_ptr<TLinkImageCharge> charge;
    unsigned pixels;std::function<void()> retired;
    Image(std::shared_ptr<TLinkImageCharge> value,unsigned bytes):charge(std::move(value)),pixels(bytes){}
    ~Image(){if(retired)retired();}
};
using Images=Store<std::shared_ptr<Image>>;
static void legacyCropCases(){
    TLinkImagePixelRegion crop;
    assert(TLinkImageClipRegion(2,2,9,9,1,1,true,crop));
    assert(crop.x==1&&crop.y==1&&crop.width==1&&crop.height==1);
    const auto previous=crop;
    assert(!TLinkImageClipRegion(2,2,9,9,1,1,false,crop));
    assert(crop.x==previous.x&&crop.y==previous.y&&crop.width==previous.width&&crop.height==previous.height);
}
static std::shared_ptr<Image> image(TLinkImageMemory &memory,unsigned pixels){
    auto charge=memory.reserve(TLinkImageKind::Image,8);assert(charge);
    return std::make_shared<Image>(std::move(charge),pixels);
}
static void fullStoreCases(){
    TLinkImageMemory memory(1024,1024,2048);Images images(64);Owner owner{"session","run","trollstore"};
    std::array<uint32_t,64> identifiers;
    for(auto &identifier:identifiers)identifier=images.publish(image(memory,0x5a),owner,1,0,1);
    auto reader=images.snapshot(identifiers[0],2);assert(reader);
    {
        auto full=memory.reserve(TLinkImageKind::Image,512);assert(full&&!memory.reserve(TLinkImageKind::Image,1));
        for(auto identifier:identifiers)assert(images.snapshot(identifier,UINT64_MAX)->pixels==0x5a);
    }
    for(unsigned n=0;n<10000;++n){
        auto pending=image(memory,0xa5);
        assert(!images.publishIf(pending,owner,2,0,2,[](uint32_t){return false;}));
        bool caught=false;
        try{images.publishIf(pending,owner,2,0,2,[](uint32_t)->bool{throw 1;});}catch(int){caught=true;}
        assert(caught&&images.count()==64&&reader->pixels==0x5a);
    }
    assert(memory.stats().images==512);
    const auto next=images.publishIf(image(memory,0xa5),owner,2,0,2,[](uint32_t){return true;});
    assert(next&&!images.snapshot(identifiers[0],2)&&images.snapshot(identifiers[1],2));
    assert(images.snapshot(next,2)->pixels==0xa5&&reader->pixels==0x5a&&memory.stats().images==520);
    images.release(0,true);assert(memory.stats().images==8);reader.reset();assert(memory.stats().total==0);
}
static void allocationCases(){
    Owner owner{std::string(64,'s'),std::string(64,'r'),"trollstore"};
    for(int fault=0;fault<10;++fault){
        TLinkImageMemory memory(1024,1024,2048);Images images(1);
        auto old=images.publish(image(memory,0x5a),owner,1,0,1);auto pending=image(memory,0xa5);
        bool caught=false;allocationFailure=fault;
        try{images.publishIf(pending,owner,2,0,2,[](uint32_t){return true;});}catch(const std::bad_alloc &){caught=true;}
        allocationFailure=-1;assert(images.count()==1);
        if(caught)assert(images.snapshot(old,2)->pixels==0x5a);
        images.release(0,true);pending.reset();assert(memory.stats().total==0);
    }
    TLinkImageMemory memory(1024,1024,2048);Images images(64);
    auto pending=image(memory,1);pending->retired=[&]{assert(images.count()==0);};
    assert(!images.publishIf(std::move(pending),owner,1,0,1,[](uint32_t){return false;}));
    assert(memory.stats().total==0);
}
static void concurrentCases(){
    TLinkImageMemory memory(4096,4096,8192);Images images(64);std::vector<std::thread> workers;
    for(unsigned n=0;n<8;++n)workers.emplace_back([&,n]{
        Owner owner{std::to_string(n),"run","trollstore"};
        for(unsigned i=0;i<10000;++i){
            auto value=image(memory,n);const auto identifier=images.publishIf(value,owner,1,0,1,[i](uint32_t){return i%3!=0;});
            auto held=images.snapshot(identifier,2);images.release(0,true,&owner);
            if(held)assert(held->pixels==n);
        }
    });
    for(auto &worker:workers){worker.join();}
    images.release(0,true);assert(memory.stats().total==0);
}
int main(){legacyCropCases();fullStoreCases();allocationCases();concurrentCases();
    std::puts("A0 image core passed: legacy clamped crop, full 64-slot quota rejection, 10k reject/throw rollbacks, deterministic victim, unchanged retained pixels/charge, allocation faults/reentry and 80k concurrent transactions; zero final charges.");
}
