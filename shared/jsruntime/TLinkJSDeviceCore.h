#pragma once
#include "TLinkJSAppCore.h"
#include "../TLinkSystemStatus.h"
#include "../TLinkScreenGeometry.h"

namespace TLinkJSSDK { namespace Device {
using App::Code;using App::Platform;using App::Stop;using App::Clock;
using Battery=TLinkSystemStatus::Battery;
using Screen=TLinkScreenGeometry::Sample;
struct Endpoint {
    Platform platform=Platform::None;
    Stop support,authorize;
    std::function<Code(Battery &,const std::function<bool()> &)> battery;
    Stop screenSupport;
    std::function<Code(Screen &,const std::function<bool()> &)> screen;
};
using EndpointPtr=std::shared_ptr<const Endpoint>;
inline std::mutex &endpointMutex(){static std::mutex mutex;return mutex;}
inline EndpointPtr &endpointSlot(){static EndpointPtr value;return value;}
inline void installEndpoint(Endpoint endpoint){
    auto value=std::make_shared<const Endpoint>(std::move(endpoint));
    std::lock_guard<std::mutex> lock(endpointMutex());endpointSlot()=std::move(value);
}
inline EndpointPtr endpointSnapshot(){std::lock_guard<std::mutex> lock(endpointMutex());return endpointSlot();}
struct Result {Code code=Code::BackendUnavailable;Battery battery;uint64_t startedMs=0,completedMs=0;};
struct ScreenResult {Code code=Code::BackendUnavailable;Screen screen;uint64_t startedMs=0,completedMs=0;};
inline bool validScreen(const Screen &s){
    using namespace TLinkScreenGeometry;
    return s.valid&&validPixels(s.nativePixels)&&validSize(s.ui)&&validSize(s.fixed)&&validScale(s.scale)&&validScale(s.nativeScale)&&
        s.interfaceOrientation==Orientation::Unknown;
}
class Provider {
    EndpointPtr endpoint_;
    std::atomic<bool> closed_{false};
public:
    explicit Provider(EndpointPtr endpoint):endpoint_(std::move(endpoint)){}
    void close(){closed_.store(true,std::memory_order_release);}
    Code availability(Operation operation=Operation::SystemBattery)const{
        if(closed_.load(std::memory_order_acquire))return Code::Cancelled;
        if(!endpoint_||!endpoint_->authorize)return Code::Unsupported;
        const bool screen=operation==Operation::ScreenSize;
        if(operation!=Operation::SystemBattery&&!screen)return Code::Unsupported;
        const Stop &support=screen?endpoint_->screenSupport:endpoint_->support;
        if(!support||(screen?!bool(endpoint_->screen):!bool(endpoint_->battery)))return Code::Unsupported;
        if(endpointSnapshot()!=endpoint_)return Code::ContextChanged;
        Code code=support();if(code==Code::OK)code=endpoint_->authorize();
        if(closed_.load(std::memory_order_acquire))return Code::Cancelled;
        return endpointSnapshot()==endpoint_?code:Code::ContextChanged;
    }
    Result battery(const Stop &stop,const Clock &clock=App::nowMs){
        TLinkSystemStatus::Admission admission;return batteryUnderAdmission(stop,clock,admission);
    }
    Result batteryUnderAdmission(const Stop &stop,const Clock &clock,const TLinkSystemStatus::Admission &admission){
        return observe<Result>(Operation::SystemBattery,stop,clock,admission,[&](Result &result,const std::function<bool()> &halt){
            Battery sample;const Code observed=endpoint_->battery(sample,halt);
            if(observed!=Code::OK)return observed;
            if(sample.support!=TLinkSystemStatus::State::Available)
                return sample.support==TLinkSystemStatus::State::Unsupported?Code::Unsupported:Code::BackendUnavailable;
            result.battery=sample;return Code::OK;
        });
    }
    ScreenResult screen(const Stop &stop,const Clock &clock=App::nowMs){
        TLinkSystemStatus::Admission admission;return screenUnderAdmission(stop,clock,admission);
    }
    ScreenResult screenUnderAdmission(const Stop &stop,const Clock &clock,const TLinkSystemStatus::Admission &admission){
        return observe<ScreenResult>(Operation::ScreenSize,stop,clock,admission,[&](ScreenResult &result,const std::function<bool()> &halt){
            Screen sample;const Code observed=endpoint_->screen(sample,halt);
            if(observed!=Code::OK)return observed;
            if(!validScreen(sample))return Code::BackendUnavailable;
            result.screen=sample;return Code::OK;
        });
    }
private:
    template<class R,class Reader> R observe(Operation operation,const Stop &stop,const Clock &clock,
        const TLinkSystemStatus::Admission &admission,const Reader &reader){
        R result;if(!stop){result.code=Code::Cancelled;return result;}if(!clock)return result;
        try{
            const uint64_t start=clock();uint64_t previous=start;constexpr uint64_t exact=9007199254740991ULL;
            if(start>exact)return result;
            uint32_t ceiling=2000;size_t count=0;const auto contracts=Contracts(count);
            for(size_t i=0;i<count;++i)if(contracts[i].operation==operation)ceiling=std::min(ceiling,contracts[i].deadlineMs);
            Code latched=Code::OK;
            const auto check=[&]()->Code{
                if(latched!=Code::OK)return latched;
                latched=stop();if(latched!=Code::OK)return latched;
                const uint64_t now=clock();if(now<previous||now>exact)return latched=Code::BackendUnavailable;
                previous=now;if(now-start>=ceiling)return latched=Code::Timeout;
                latched=availability(operation);if(latched==Code::OK)latched=stop();
                if(latched==Code::OK){const uint64_t after=clock();
                    if(after<previous||after>exact)latched=Code::BackendUnavailable;
                    else {previous=after;if(after-start>=ceiling)latched=Code::Timeout;}}
                return latched;
            };
            result.code=stop();if(result.code!=Code::OK)return result;
            if(!admission){result.code=Code::Busy;return result;}
            result.code=check();if(result.code!=Code::OK)return result;
            const Code observed=reader(result,[&]{return check()!=Code::OK;});
            result.code=check();if(result.code!=Code::OK)return result;
            if(observed!=Code::OK){result.code=observed;return result;}
            result.startedMs=start;result.completedMs=previous;return result;
        }catch(...){result.code=Code::BackendUnavailable;return result;}
    }
};
using ProviderPtr=std::shared_ptr<Provider>;
inline ProviderPtr nativeProvider(const std::string &platform,const std::string &execution){
    if(execution!="native")return {};
    const auto endpoint=endpointSnapshot();if(!endpoint)return {};
    if(!((platform=="rootfull"&&endpoint->platform==Platform::Rootfull)||
        (platform=="trollstore"&&endpoint->platform==Platform::TrollStore)))return {};
    return std::make_shared<Provider>(endpoint);
}
}}
