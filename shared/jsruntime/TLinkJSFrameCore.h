#pragma once
#include "TLinkJSAppCore.h"
#include "../TLinkImageStorage.h"
#include <array>
#include <thread>
#include <vector>

namespace TLinkJSSDK { namespace Frame {
using App::Code;using App::Platform;using App::Stop;using App::Clock;
constexpr uint32_t DefaultTTL=1000,MaxTTL=5000;
constexpr size_t MaxFrames=3,MaxPickPoints=512,MaxColorReplyBytes=64*1024;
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
struct Point {int x=0,y=0;};
struct Color {int x=0,y=0,red=0,green=0,blue=0;};
inline bool pickOperation(Operation op){return op==Operation::FramePickColor||op==Operation::FramePickColors;}
inline bool validPoints(const NativeValue &frame,const std::vector<Point> &points){
    if(!valid(frame)||points.empty()||points.size()>MaxPickPoints)return false;
    for(const auto &point:points)if(point.x<0||point.y<0||point.x>=frame.width||point.y>=frame.height)return false;
    return true;
}
inline bool validColors(const std::vector<Point> &points,const std::vector<Color> &colors){
    if(points.size()!=colors.size())return false;
    for(size_t i=0;i<points.size();++i){const auto &c=colors[i];
        if(c.x!=points[i].x||c.y!=points[i].y||c.red<0||c.red>255||c.green<0||c.green>255||c.blue<0||c.blue>255)return false;
    }return true;
}
struct Driver {
    Platform platform=Platform::None;
    Stop authorize;
    // Set out.id as soon as publication becomes possible, including on failure.
    std::function<Code(uint32_t ttl,NativeValue &out,const Stop &)> capture;
    // Exact immutable owner and single id only: 1 removed, 0 absent, -1 failure.
    std::function<int(uint32_t)> release;
    Stop authorizePick;
    std::function<Code(const NativeValue &,const std::vector<Point> &,std::vector<Color> &,const Stop &)> pick;
    // Rejoin the live native store at the final reply boundary; no pixel access.
    std::function<Code(const NativeValue &,const Stop &)> validatePick;
};
using DriverPtr=std::shared_ptr<const Driver>;
struct Endpoint {Platform platform=Platform::None;Stop authorize;std::function<DriverPtr(const std::string &)> makeRun;Stop authorizePick;};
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
inline Code availability(const std::string &platform,const std::string &execution,Operation op=Operation::ScreenCapture){
    try{
        const auto endpoint=endpointSnapshot();const auto requested=platformFor(platform,execution);
        if(requested==Platform::None||!endpoint||endpoint->platform!=requested||!endpoint->authorize)return Code::Unsupported;
        if(pickOperation(op)&&!endpoint->authorizePick)return Code::Unsupported;
        Code status=endpoint->authorize();if(status==Code::OK&&pickOperation(op))status=endpoint->authorizePick();
        return endpointSnapshot()==endpoint?status:Code::ContextChanged;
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
struct ColorResult {Code code=Code::BackendUnavailable;std::vector<Color> colors;};
class Run {
    struct Entry {uint64_t token=0,created=0,expires=0;NativeValue value;};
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
    Code checkPick(const Stop &stop){
        Code code=check(stop);if(code!=Code::OK)return code;
        if(!driver_->authorizePick||!driver_->pick||!driver_->validatePick)return Code::Unsupported;
        code=driver_->authorizePick();return code==Code::OK?stop():code;
    }
    bool issued(uint64_t token)const{return epoch_&&(token>>29)==epoch_&&(token&SequenceMask)&&(token&SequenceMask)<=issued_;}
    Code localPick(uint64_t token,const Clock &clock,NativeValue *value=nullptr)const{
        if(!issued(token))return Code::OwnerMismatch;
        if(!clock)return Code::BackendUnavailable;
        for(const auto &entry:items_)if(entry.token==token){
            const auto now=clock();if(now<entry.created||now>MaxToken)return Code::BackendUnavailable;
            if(now>=entry.expires)return Code::Expired;
            if(value){*value=entry.value;}
            return Code::OK;
        }
        return Code::Expired;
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
            pending->token=(epoch_<<29)|++issued_;pending->created=start;pending->expires=start+ttl;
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
    ColorResult pick(uint64_t token,const std::vector<Point> &points,const Stop &stop,const Clock &clock=App::nowMs){
        ColorResult result;if(!owned()){result.code=Code::OwnerMismatch;return result;}
        try{
            result.code=checkPick(stop);if(result.code!=Code::OK)return result;
            NativeValue expected;result.code=localPick(token,clock,&expected);if(result.code!=Code::OK)return result;
            if(!validPoints(expected,points)){result.code=Code::InvalidArgument;return result;}
            const Stop check=[&]{const auto code=stop();return code==Code::OK?localPick(token,clock):code;};
            std::vector<Color> colors;result.code=driver_->pick(expected,points,colors,check);
            if(result.code!=Code::OK)return result;
            if(!validColors(points,colors)){result.code=Code::BackendUnavailable;return result;}
            result.code=admitPickPublication(token,stop,clock);if(result.code==Code::OK)result.colors=std::move(colors);
        }catch(...){result.code=Code::BackendUnavailable;}
        return result;
    }
    Code admitPickPublication(uint64_t token,const Stop &stop,const Clock &clock=App::nowMs){
        if(!owned())return Code::OwnerMismatch;
        try{
            Code code=checkPick(stop);if(code!=Code::OK)return code;
            NativeValue expected;code=localPick(token,clock,&expected);if(code!=Code::OK)return code;
            const Stop check=[&]{const auto state=stop();return state==Code::OK?localPick(token,clock):state;};
            // Provider performs the last stop/authority checks and then rejoins its live store.
            // Do not invoke another arbitrary callback after that native identity check.
            code=driver_->validatePick(expected,check);return code==Code::OK?localPick(token,clock):code;
        }catch(...){return Code::BackendUnavailable;}
    }
    CloseResult close(uint64_t token)noexcept{
        CloseResult result;
        if(!owned()){result.code=Code::OwnerMismatch;return result;}
        if(!issued(token)){result.code=Code::OwnerMismatch;return result;}
        for(auto &entry:items_)if(entry.token==token){
            const int removed=retire(entry);if(removed<0)return result;
            result.code=Code::OK;result.already=removed==0;return result;
        }
        result.code=Code::OK;result.already=true;return result;
    }
};
}}
