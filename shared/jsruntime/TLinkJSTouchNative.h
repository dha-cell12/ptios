#pragma once
#include "TLinkJSTouchBrokerDriver.h"
#include <atomic>
#include <chrono>
#include <string>

namespace TLinkJSSDK { namespace Touch {
enum class NativePlatform {None,Rootfull,TrollStore};
// Source provenance, not inferred from width/height equality.
enum class RasterBasis {Unknown,FixedUIKitRenderPixels};
struct NativeEndpoint {
    NativePlatform platform=NativePlatform::None;
    uint64_t generation=0;
    std::function<Code()> authorize;
    std::function<bool(double &,double &)> geometry;
    std::function<Delivery(Phase,unsigned,const Point &,bool)> emit;
    std::function<Delivery(Phase,const Pair &,bool)> emitPair;
    RasterBasis rasterBasis=RasterBasis::Unknown;
};
inline NativeEndpoint numericEndpoint(NativePlatform platform,std::function<Code()> authorize,
    std::function<bool(double &,double &)> geometry,bool (*frame)(const TLinkTouchPoint *,int),
    RasterBasis rasterBasis=RasterBasis::Unknown){
    NativeEndpoint endpoint;endpoint.platform=platform;endpoint.authorize=std::move(authorize);endpoint.geometry=std::move(geometry);
    endpoint.rasterBasis=rasterBasis;
    if(frame)endpoint.emit=[frame](Phase phase,unsigned finger,const Point &p,bool){
        const auto &claim=inputClaim();
        if(claim.broker!=&processInputBroker()||!claim.owner.valid()||!claim.lease)return Delivery::Rejected;
        if(finger>9||p.space!=Coordinate::Space::TouchPixels||!std::isfinite(p.x)||!std::isfinite(p.y)||p.x<0||p.y<0||p.x>9999||p.y>9999||
            std::floor(p.x)!=p.x||std::floor(p.y)!=p.y||(phase!=Phase::Down&&phase!=Phase::Move&&phase!=Phase::Up))return Delivery::Rejected;
        const TLinkTouchPoint point{phase==Phase::Down?1:phase==Phase::Move?2:0,int(finger),int(p.x),int(p.y)};
        return observeDispatch([&]{return frame(&point,1);});
    };
    if(frame)endpoint.emitPair=[frame](Phase phase,const Pair &points,bool cleanup){
        const auto &claim=inputClaim();
        if(claim.broker!=&processInputBroker()||!claim.owner.valid()||!claim.lease)return Delivery::Rejected;
        if((phase!=Phase::Down&&phase!=Phase::Move&&phase!=Phase::Up)||(cleanup&&phase!=Phase::Up))return Delivery::Rejected;
        const int type=phase==Phase::Down?1:phase==Phase::Move?2:0;
        TLinkTouchPoint native[2];
        for(size_t i=0;i<points.size();++i){
            const Point &p=points[i];
            if(p.space!=Coordinate::Space::TouchPixels||!std::isfinite(p.x)||!std::isfinite(p.y)||p.x<0||p.y<0||p.x>9999||p.y>9999||
                std::floor(p.x)!=p.x||std::floor(p.y)!=p.y)return Delivery::Rejected;
            native[i]={type,int(i),int(p.x),int(p.y)};
        }
        // One validated parent HID frame containing both fixed finger IDs.
        return observeDispatch([&]{return frame(native,2);});
    };
    return endpoint;
}
inline std::mutex &nativeEndpointMutex(){static std::mutex mutex;return mutex;}
inline NativeEndpoint &nativeEndpointSlot(){static NativeEndpoint endpoint;return endpoint;}
inline std::atomic<uint64_t> &nativeEndpointGeneration(){static std::atomic<uint64_t> value{0};return value;}
inline void installNativeEndpoint(NativeEndpoint endpoint){
    // Native registration and dimensions cannot be replaced while an input
    // lease/dispatch owns the real injector. No broker acquisition under slot lock.
    InputBroker::Configuration configuration(processInputBroker());if(!configuration)return;
    std::lock_guard<std::mutex> lock(nativeEndpointMutex());
    constexpr uint64_t max=9007199254740991ULL; // exact on the helper JSON wire
    const uint64_t prior=nativeEndpointGeneration().load(std::memory_order_relaxed);
    if(prior>=max){nativeEndpointSlot()={};nativeEndpointGeneration().store(UINT64_MAX,std::memory_order_release);return;} // never reuse or wrap a registration identity
    endpoint.generation=prior+1;
    nativeEndpointSlot()=std::move(endpoint);
    nativeEndpointGeneration().store(prior+1,std::memory_order_release);
}
inline NativeEndpoint nativeEndpointSnapshot(){std::lock_guard<std::mutex> lock(nativeEndpointMutex());return nativeEndpointSlot();}
inline uint64_t nativeNow(){return uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());}
inline Owner newNativeOwner(){
    static std::atomic<uint64_t> sequence{0};uint64_t prior=sequence.load(std::memory_order_relaxed);
    while(prior!=UINT64_MAX){if(sequence.compare_exchange_weak(prior,prior+1,std::memory_order_relaxed))return Owner{1,prior+1,1};}
    return {};
}
struct NativeRun {
    NativeEndpoint endpoint;
    std::function<Code()> stop;
    std::function<uint64_t()> now;
    std::function<void(uint64_t)> sleepUntil;
    std::atomic<bool> closed{false};
    uint64_t deadline=0;
    bool operationActive=false;
    Code stopReason(){
        if(closed.load(std::memory_order_acquire))return Code::Cancelled;
        Code code=stop?stop():Code::Cancelled;if(code!=Code::OK)return code;
        if(!now||!sleepUntil)return Code::BackendUnavailable;
        if(operationActive&&now()>=deadline)return Code::Timeout;
        return Code::OK;
    }
    Code dispatchAdmission(){
        Code code=stopReason();if(code!=Code::OK)return code;
        if(endpoint.generation&&endpoint.generation!=nativeEndpointGeneration().load(std::memory_order_acquire))
            return Code::ContextChanged;
        if(!endpoint.authorize)return Code::BackendUnavailable;
        code=endpoint.authorize();if(code!=Code::OK)return code;
        if(endpoint.generation&&endpoint.generation!=nativeEndpointGeneration().load(std::memory_order_acquire))
            return Code::ContextChanged;
        return stopReason();
    }
    Code admission(){
        Code code=dispatchAdmission();if(code!=Code::OK)return code;
        if(!endpoint.authorize||!endpoint.geometry||!endpoint.emit)return Code::BackendUnavailable;
        double w=0,h=0;
        if(!endpoint.geometry(w,h)||!std::isfinite(w)||!std::isfinite(h)||w<=0||h<=0)return Code::BackendUnavailable;
        return stopReason();
    }
    Code wait(uint64_t target){
        for(;;){
            const Code code=admission();if(code!=Code::OK)return code;
            const uint64_t current=now();if(current>=target)return Code::OK;
            const uint64_t slice=std::min<uint64_t>(5000000,target-current);
            sleepUntil(operationActive?std::min(current+slice,deadline):current+slice);
        }
    }
};
inline DriverCallbacks nativeCallbacks(const std::shared_ptr<NativeRun> &run){
    DriverCallbacks callbacks;callbacks.admission=[run]{return run->admission();};
    callbacks.geometry=[run](double &w,double &h){return run->endpoint.geometry&&run->endpoint.geometry(w,h);};
    callbacks.emit=[run](Phase phase,unsigned finger,const Point &point,bool cleanup){return run->endpoint.emit(phase,finger,point,cleanup);};
    if(run->endpoint.emitPair)callbacks.emitPair=[run](Phase phase,const Pair &points,bool cleanup){
        return run->endpoint.emitPair?run->endpoint.emitPair(phase,points,cleanup):Delivery::Rejected;
    };
    callbacks.now=[run]{return run->now();};callbacks.waitUntil=[run](uint64_t ns){return run->wait(ns);};
    callbacks.beforeDispatch=[run]{return run->dispatchAdmission();};return callbacks;
}
class NativeDriver : public BrokerDriver {
    std::shared_ptr<NativeRun> run_;
public:
    NativeDriver(InputBroker &broker,Owner owner,std::shared_ptr<NativeRun> run):BrokerDriver(broker,owner,nativeCallbacks(run)),run_(std::move(run)){}
    uint64_t geometryGeneration()override{return run_->endpoint.generation;}
    bool atomicPairs()override{return bool(run_->endpoint.emitPair)&&BrokerDriver::atomicPairs();}
    Code beginOperation(Operation operation)override{
        if(operation==Operation::TouchZoom){
            if(!atomicPairs()||(run_->endpoint.platform!=NativePlatform::Rootfull&&run_->endpoint.platform!=NativePlatform::TrollStore))
                return Code::InvalidArgument;
        }else if(!Touch::operation(operation))return Code::InvalidArgument;
        const Code code=availability();if(code!=Code::OK)return code;
        if(run_->operationActive)return Code::Busy;
        size_t count=0;const auto contracts=Contracts(count);uint32_t limit=0;
        for(size_t i=0;i<count;++i)if(contracts[i].operation==operation){limit=contracts[i].deadlineMs;break;}
        if(!limit)return Code::Unsupported;
        // Zoom has its own local bounded dispatch budget; the wider registry
        // ceiling cannot extend a caller deadline or the 5s gesture duration.
        if(operation==Operation::TouchZoom)limit=std::min<uint32_t>(limit,6000);
        const uint64_t now=run_->now(),duration=uint64_t(limit)*1000000;
        if(now>uint64_t(INT64_MAX)-duration)return Code::InvalidArgument;
        run_->deadline=now+duration;run_->operationActive=true;return Code::OK;
    }
    Code acquire(const Owner &claim,uint32_t fingers,uint64_t &lease)override{
        lease=0;if(!owner().valid())return Code::OwnerMismatch;
        if(!run_->operationActive)return Code::InvalidArgument;
        return BrokerDriver::acquire(claim,fingers,lease);
    }
    void endOperation()override{if(owner().valid()){run_->operationActive=false;run_->deadline=0;}}
    void close()override{run_->closed.store(true,std::memory_order_release);}
};
inline DriverPtr nativeDriver(const std::string &platform,const std::string &execution,std::function<Code()> stop){
    if(execution!="native")return {}; // Helper requires a separate, single-RPC provider.
    const NativeEndpoint endpoint=nativeEndpointSnapshot();
    if(!endpoint.generation)return {};
    if(!((platform=="rootfull"&&endpoint.platform==NativePlatform::Rootfull)||
         (platform=="trollstore"&&endpoint.platform==NativePlatform::TrollStore)))return {};
    auto run=std::make_shared<NativeRun>();run->endpoint=endpoint;run->stop=std::move(stop);run->now=nativeNow;
    run->sleepUntil=[](uint64_t ns){std::this_thread::sleep_until(std::chrono::steady_clock::time_point(std::chrono::nanoseconds(ns)));};
    return std::make_shared<NativeDriver>(processInputBroker(),newNativeOwner(),run);
}
}}
