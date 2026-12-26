#pragma once
#include "TLinkJSAppCore.h"
#include "../TLinkImageStorage.h"
#include <array>
#include <thread>

namespace TLinkJSSDK { namespace Frame {
using App::Code;using App::Platform;using App::Stop;using App::Clock;
constexpr uint32_t DefaultTTL=1000,MaxTTL=5000;
constexpr size_t MaxFrames=3;
constexpr uint64_t MaxToken=9007199254740991ULL,SequenceMask=(uint64_t(1)<<29)-1,MaxEpoch=MaxToken>>29;
inline uint64_t nextEpoch(){
    static std::atomic<uint64_t> value{0};uint64_t current=value.load();
    while(current<MaxEpoch)if(value.compare_exchange_weak(current,current+1))return current+1;
    return 0;
}
enum class Format {Unknown,BGRA,RGBA};
struct NativeValue {uint32_t id=0;int width=0,height=0;Format format=Format::Unknown;};
inline bool valid(const NativeValue &v){
    size_t pixels=0;
    return v.id&&v.id<=2147483647U&&v.width>0&&v.height>0&&
        TLinkImagePixels(size_t(v.width),size_t(v.height),16*1024*1024,&pixels)&&
        (v.format==Format::BGRA||v.format==Format::RGBA);
}
struct Driver {
    Platform platform=Platform::None;
    Stop authorize;
    // Set out.id as soon as publication becomes possible, including on failure.
    std::function<Code(uint32_t ttl,NativeValue &out,const Stop &)> capture;
    // Exact immutable owner and single id only: 1 removed, 0 absent, -1 failure.
    std::function<int(uint32_t)> release;
};
using DriverPtr=std::shared_ptr<const Driver>;
struct Endpoint {Platform platform=Platform::None;Stop authorize;std::function<DriverPtr(const std::string &)> makeRun;};
using EndpointPtr=std::shared_ptr<const Endpoint>;
inline std::mutex &endpointMutex(){static std::mutex value;return value;}
inline EndpointPtr &endpointSlot(){static EndpointPtr value;return value;}
inline void installEndpoint(Endpoint endpoint){
    auto value=std::make_shared<const Endpoint>(std::move(endpoint));std::lock_guard<std::mutex> lock(endpointMutex());endpointSlot()=std::move(value);
}
inline EndpointPtr endpointSnapshot(){std::lock_guard<std::mutex> lock(endpointMutex());return endpointSlot();}
inline Platform platformFor(const std::string &platform,const std::string &execution){
    if(execution!="native")return Platform::None;
    return platform=="rootfull"?Platform::Rootfull:platform=="trollstore"?Platform::TrollStore:Platform::None;
}
inline Code availability(const std::string &platform,const std::string &execution){
    try{
        const auto endpoint=endpointSnapshot();const auto requested=platformFor(platform,execution);
        if(requested==Platform::None||!endpoint||endpoint->platform!=requested||!endpoint->authorize)return Code::Unsupported;
        const Code status=endpoint->authorize();return endpointSnapshot()==endpoint?status:Code::ContextChanged;
    }catch(...){return Code::BackendUnavailable;}
}
inline DriverPtr &boundDriver(){static thread_local DriverPtr value;return value;}
// Bound by the native actor, not by JS. The immutable driver carries the exact run generation.
class DriverScope {
    DriverPtr old_;
public:
    explicit DriverScope(DriverPtr driver):old_(std::move(boundDriver())){boundDriver()=std::move(driver);}
    ~DriverScope(){boundDriver()=std::move(old_);}
    DriverScope(const DriverScope &)=delete;DriverScope &operator=(const DriverScope &)=delete;
};
inline DriverPtr nativeDriver(const std::string &platform,const std::string &execution,const std::string &run){
    try{
        auto requested=platformFor(platform,execution);if(requested==Platform::None||run.empty())return {};
        auto endpoint=endpointSnapshot();if(!endpoint||endpoint->platform!=requested)return {};
        if(auto bound=boundDriver())return bound->platform==requested?bound:DriverPtr{};
        return endpoint->makeRun?endpoint->makeRun(run):DriverPtr{};
    }catch(...){return {};}
}
struct Result {Code code=Code::BackendUnavailable;uint64_t token=0;NativeValue value;uint32_t ttl=0;};
struct CloseResult {Code code=Code::BackendUnavailable;bool already=false;};
class Run {
    struct Entry {uint64_t token=0,expires=0;NativeValue value;};
    std::array<Entry,MaxFrames> items_{};
    DriverPtr driver_;uint64_t issued_=0;const uint64_t epoch_=nextEpoch();
    const std::thread::id owner_=std::this_thread::get_id();bool active_=true;
    bool owned()const{return owner_==std::this_thread::get_id();}
    int retire(Entry &entry)noexcept{
        int removed=0;
        if(entry.value.id){
            try{removed=driver_&&driver_->release?driver_->release(entry.value.id):-1;}catch(...){removed=-1;}
            if(removed<0||removed>1)return -1;
        }
        entry=Entry{};return removed;
    }
    Code check(const Stop &stop){
        if(!active_||!stop)return Code::Cancelled;
        Code code=stop();if(code!=Code::OK)return code;
        if(!driver_||!driver_->authorize||!driver_->capture||!driver_->release)return Code::Unsupported;
        code=driver_->authorize();return code==Code::OK?stop():code;
    }
public:
    explicit Run(DriverPtr driver):driver_(std::move(driver)){}
    Run(const Run &)=delete;Run &operator=(const Run &)=delete;
    ~Run(){closeAll();}
    void closeAll()noexcept{
        if(!owned())return;
        active_=false;for(auto &entry:items_)if(entry.token)retire(entry);
        driver_.reset(); // Do not retain a native actor through late JS closures.
    }
    Result capture(uint32_t ttl,const Stop &stop,const Clock &clock=App::nowMs){
        Result result;
        if(!owned()){result.code=Code::OwnerMismatch;return result;}
        if(ttl<1||ttl>MaxTTL||!clock){result.code=Code::InvalidArgument;return result;}
        Entry *pending=nullptr;
        try{
            result.code=check(stop);if(result.code!=Code::OK)return result;
            const uint64_t start=clock();if(start>MaxToken-MaxTTL){result.code=Code::BackendUnavailable;return result;}
            for(auto &entry:items_)if(entry.token&&start>=entry.expires)retire(entry);
            for(auto &entry:items_)if(!entry.token){pending=&entry;break;}
            if(!pending||!epoch_||issued_==SequenceMask){result.code=Code::Busy;return result;}
            pending->token=(epoch_<<29)|++issued_;pending->expires=start+ttl;
            result.code=driver_->capture(ttl,pending->value,stop);
            if(result.code==Code::OK)result.code=check(stop);
            if(result.code==Code::OK){
                const uint64_t end=clock();
                if(end<start||end>MaxToken||!valid(pending->value))result.code=Code::BackendUnavailable;
                else if(end>=pending->expires)result.code=Code::Timeout;
            }
            if(result.code==Code::OK){
                result.token=pending->token;result.value=pending->value;result.ttl=ttl;return result;
            }
        }catch(...){result.code=Code::BackendUnavailable;}
        if(pending&&pending->token)retire(*pending);
        return result;
    }
    Code admitPublication(uint64_t token,const Stop &stop,const Clock &clock=App::nowMs){
        if(!owned())return Code::OwnerMismatch;
        try{
            const auto code=check(stop);if(code!=Code::OK)return code;
            if(!clock)return Code::BackendUnavailable;
            for(const auto &entry:items_)if(entry.token==token)return clock()<entry.expires?Code::OK:Code::Timeout;
            return Code::OwnerMismatch;
        }catch(...){return Code::BackendUnavailable;}
    }
    CloseResult close(uint64_t token)noexcept{
        CloseResult result;
        if(!owned()){result.code=Code::OwnerMismatch;return result;}
        if(!epoch_||(token>>29)!=epoch_||!(token&SequenceMask)||(token&SequenceMask)>issued_){result.code=Code::OwnerMismatch;return result;}
        for(auto &entry:items_)if(entry.token==token){
            const int removed=retire(entry);if(removed<0)return result;
            result.code=Code::OK;result.already=removed==0;return result;
        }
        result.code=Code::OK;result.already=true;return result;
    }
};
}}
