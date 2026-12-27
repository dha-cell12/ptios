#pragma once
#include "TLinkJSAppCore.h"
#include "../TLinkImageStorage.h"
#include <array>
#include <thread>

namespace TLinkJSSDK { namespace Image {
using App::Code;using App::Stop;
constexpr size_t MaxEncodedBytes=4*1024*1024,MaxPixels=4*1024*1024,MaxHandles=16;
constexpr uint64_t MaxToken=9007199254740991ULL,SequenceMask=(uint64_t(1)<<29)-1,MaxEpoch=MaxToken>>29;
enum class Encoding {PNG,JPEG};
enum class Format {Unknown,Gray,RGBA};
// Native immutable payload owns the existing backend's memory charge. No wire ID
// and no resource path: only this run can resolve its private token.
struct Payload {
    int width=0,height=0;Format format=Format::Unknown;
    std::shared_ptr<const void> native;
};
inline bool valid(const Payload &value){
    size_t pixels=0;return value.native&&value.width>0&&value.height>0&&
        TLinkImagePixels(size_t(value.width),size_t(value.height),MaxPixels,&pixels)&&
        (value.format==Format::Gray||value.format==Format::RGBA);
}
struct Driver {
    Stop authorize;
    std::function<Code(const uint8_t *,size_t,Encoding,Payload &,const Stop &)> decode;
};
using DriverPtr=std::shared_ptr<const Driver>;
inline uint64_t nextEpoch(){
    static std::atomic<uint64_t> value{0};uint64_t previous=value.load();
    while(previous<MaxEpoch)if(value.compare_exchange_weak(previous,previous+1))return previous+1;
    return 0;
}
// Encoded-data staging is also bounded per process, before descriptor read.
inline TLinkImageComputeGate &stagingGate(){static TLinkImageComputeGate gate;return gate;}
// Limit live SDK objects across simultaneous runs, including in-flight readers.
inline std::atomic<unsigned> &objectCount(){static std::atomic<unsigned> value{0};return value;}
struct SlotCharge {
    bool acquired=TLinkTryBoundedAdmission<std::memory_order_relaxed,std::memory_order_acquire>(objectCount(),64U);
    ~SlotCharge(){if(acquired)objectCount().fetch_sub(1,std::memory_order_release);}
    SlotCharge()=default;SlotCharge(const SlotCharge &)=delete;SlotCharge &operator=(const SlotCharge &)=delete;
};
struct Result {Code code=Code::BackendUnavailable;uint64_t token=0;int width=0,height=0;};
struct CloseResult {Code code=Code::BackendUnavailable;bool already=false;};
class Run {
    struct Entry {uint64_t token=0;std::shared_ptr<SlotCharge> charge;Payload value;};
    std::array<Entry,MaxHandles> items_{};
    DriverPtr driver_;const std::thread::id thread_=std::this_thread::get_id();
    const uint64_t epoch_=nextEpoch();uint64_t sequence_=0;bool closed_=false,busy_=false;
    bool ownerThread()const{return thread_==std::this_thread::get_id();}
    bool owns(uint64_t token)const{return epoch_&&token<=MaxToken&&(token>>29)==epoch_&&(token&SequenceMask)&&
        (token&SequenceMask)<=sequence_;}
    Entry *find(uint64_t token){for(auto &item:items_)if(item.token==token)return &item;return nullptr;}
    Code check(const Stop &stop)const{
        if(!ownerThread())return Code::OwnerMismatch;
        if(closed_||!stop)return Code::Cancelled;
        const auto driver=driver_;
        if(!driver||!driver->authorize||!driver->decode)return Code::Unsupported;
        Code code=stop();if(code!=Code::OK)return code;
        if(closed_)return Code::Cancelled;
        code=driver->authorize();if(code!=Code::OK)return code;
        code=stop();return closed_?Code::Cancelled:code;
    }
    static void retire(Entry &item){item.value=Payload{};item.charge.reset();item.token=0;}
    void retireAll(){closed_=true;for(auto &item:items_)retire(item);driver_.reset();}
public:
    explicit Run(DriverPtr driver):driver_(std::move(driver)){}
    ~Run(){retireAll();}
    Run(const Run &)=delete;Run &operator=(const Run &)=delete;
    void closeAll(){if(ownerThread())retireAll();}
    using Producer=std::function<Code(const Driver &,Payload &,const Stop &)>;
    Result open(const Producer &produce,const Stop &stop){
        try{
            if(!ownerThread())return {Code::OwnerMismatch};
            if(busy_)return {Code::Busy};
            struct Busy{bool &value;explicit Busy(bool &v):value(v){value=true;}~Busy(){value=false;}} busy(busy_);
            Code code=check(stop);if(code!=Code::OK)return {code};
            const auto driver=driver_;
            if(!produce)return {Code::InvalidArgument};
            if(!epoch_||sequence_>=SequenceMask)return {Code::OutputLimit};
            Entry *slot=nullptr;for(auto &item:items_)if(!item.token){slot=&item;break;}
            if(!slot)return {Code::Busy};
            TLinkImageWork staging(stagingGate());if(!staging)return {Code::Busy};
            auto charge=std::make_shared<SlotCharge>();if(!charge->acquired)return {Code::Busy};
            Payload pending;
            const Stop checked=[&]{return check(stop);};
            code=produce(*driver,pending,checked);if(code!=Code::OK)return {code};
            if(!valid(pending))return {Code::BackendUnavailable};
            code=checked();if(code!=Code::OK)return {code};
            const uint64_t token=(epoch_<<29)|++sequence_;
            const int width=pending.width,height=pending.height;
            *slot=Entry{token,std::move(charge),std::move(pending)};
            return {Code::OK,token,width,height};
        }catch(...){return {Code::BackendUnavailable};}
    }
    Code admitPublication(uint64_t token,const Stop &stop){
        if(!ownerThread()||!owns(token))return Code::OwnerMismatch;
        if(closed_)return Code::Cancelled;
        if(!find(token))return Code::Expired;
        try{
            const Code code=check(stop);if(code!=Code::OK)return code;
            const auto driver=driver_;if(!driver)return Code::Cancelled;
            // Last owner/endpoint gate after caller stop and metadata serialization.
            const Code final=driver->authorize();if(final!=Code::OK)return final;
            return closed_?Code::Cancelled:find(token)?Code::OK:Code::Expired;
        }catch(...){return Code::BackendUnavailable;}
    }
    CloseResult close(uint64_t token){
        if(!ownerThread()||!owns(token))return {Code::OwnerMismatch,false};
        auto entry=find(token);if(!entry)return {Code::OK,true};
        retire(*entry);return {Code::OK,false};
    }
};
}}
