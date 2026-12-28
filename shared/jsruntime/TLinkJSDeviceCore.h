#pragma once
#include "TLinkJSAppCore.h"
#include "TLinkJSCoordinate.h"
#include "../TLinkSystemStatus.h"
#include "../TLinkScreenGeometry.h"
#include "../TLinkDeviceSettings.h"

namespace TLinkJSSDK { namespace Device {
using App::Code;using App::Platform;using App::Stop;using App::Clock;
using Battery=TLinkSystemStatus::Battery;
struct Screen : TLinkScreenGeometry::Sample {
    uint64_t geometryGeneration=0; // Only the existing display tracker; no orientation or touch proof.
};
inline Coordinate::Extent nominalRenderPixels(const Screen &s){
    const Coordinate::Extent value{s.ui.width*s.scale,s.ui.height*s.scale};
    return Coordinate::validPixels(value)?value:Coordinate::Extent{};
}
using Status=TLinkSystemStatus::Raw;
using Settings=TLinkDeviceSettings::Raw;
inline Status statusFields(Status value){
    using namespace TLinkSystemStatus;
    value.os=value.os&&value.major>0&&value.major<=999&&value.minor>=0&&value.minor<=999&&value.patch>=0&&value.patch<=999;
    bool machine=false;for(size_t i=0;i<sizeof(value.hardwareMachine);++i){
        const unsigned char c=static_cast<unsigned char>(value.hardwareMachine[i]);
        if(!c){machine=i>0;break;}if(c<32||c>126)break;
    }value.machine=value.machine&&machine;
    value.storage.valid=value.storage.valid&&value.storage.total>0&&value.storage.free<=value.storage.total&&value.storage.available<=value.storage.free;
    return value;
}
struct Endpoint {
    Platform platform=Platform::None;
    Stop support,authorize;
    std::function<Code(Battery &,const std::function<bool()> &)> battery;
    Stop screenSupport;
    std::function<Code(Screen &,const std::function<bool()> &)> screen;
    // Read-only optional configured numeric touch extent, not a mapping/effect probe.
    std::function<bool(double &,double &,uint64_t &)> touchExtent;
    Stop statusSupport;
    std::function<Code(Status &,const std::function<bool()> &)> status;
    Stop settingsSupport;
    std::function<Code(Settings &,const std::function<bool()> &)> settings;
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
struct ScreenResult {
    Code code=Code::BackendUnavailable;Screen screen;
    Coordinate::Extent renderPixels,touchPixels;
    uint64_t touchGeometryGeneration=0;
    uint64_t startedMs=0,completedMs=0;
};
struct StatusResult {Code code=Code::BackendUnavailable;Status status;Platform platform=Platform::None;uint64_t startedMs=0,completedMs=0;};
struct SettingsResult {Code code=Code::BackendUnavailable;Settings settings;Platform platform=Platform::None;uint64_t startedMs=0,completedMs=0;};
inline bool validScreen(const TLinkScreenGeometry::Sample &s){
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
        const bool screen=operation==Operation::ScreenSize||operation==Operation::ScreenGeometry;
        const bool status=operation==Operation::SystemStatus;
        const bool settings=operation==Operation::SettingsRead;
        if(operation!=Operation::SystemBattery&&!screen&&!status&&!settings)return Code::Unsupported;
        const Stop &support=settings?endpoint_->settingsSupport:status?endpoint_->statusSupport:screen?endpoint_->screenSupport:endpoint_->support;
        if(!support||(settings?!bool(endpoint_->settings):status?!bool(endpoint_->status):screen?!bool(endpoint_->screen):!bool(endpoint_->battery)))return Code::Unsupported;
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
        return observeScreen(Operation::ScreenSize,stop,clock,admission);
    }
    ScreenResult geometry(const Stop &stop,const Clock &clock=App::nowMs){
        TLinkSystemStatus::Admission admission;return geometryUnderAdmission(stop,clock,admission);
    }
    ScreenResult geometryUnderAdmission(const Stop &stop,const Clock &clock,const TLinkSystemStatus::Admission &admission){
        return observeScreen(Operation::ScreenGeometry,stop,clock,admission);
    }
    StatusResult status(const Stop &stop,const Clock &clock=App::nowMs){
        TLinkSystemStatus::Admission admission;return statusUnderAdmission(stop,clock,admission);
    }
    StatusResult statusUnderAdmission(const Stop &stop,const Clock &clock,const TLinkSystemStatus::Admission &admission){
        return observe<StatusResult>(Operation::SystemStatus,stop,clock,admission,[&](StatusResult &result,const std::function<bool()> &halt){
            Status sample;const auto code=endpoint_->status(sample,halt);if(code!=Code::OK)return code;
            result.status=statusFields(sample);result.platform=endpoint_->platform;return Code::OK;
        });
    }
    SettingsResult settings(const Stop &stop,const Clock &clock=App::nowMs){
        TLinkDeviceSettings::Admission admission;return settingsUnderAdmission(stop,clock,admission);
    }
    SettingsResult settingsUnderAdmission(const Stop &stop,const Clock &clock,const TLinkDeviceSettings::Admission &admission){
        return observe<SettingsResult>(Operation::SettingsRead,stop,clock,admission,[&](SettingsResult &result,const std::function<bool()> &halt){
            Settings sample;const auto code=endpoint_->settings(sample,halt);if(code!=Code::OK)return code;
            result.settings=sample;result.platform=endpoint_->platform;return Code::OK;
        });
    }
private:
    ScreenResult observeScreen(Operation operation,const Stop &stop,const Clock &clock,const TLinkSystemStatus::Admission &admission){
        return observe<ScreenResult>(operation,stop,clock,admission,[&](ScreenResult &result,const std::function<bool()> &halt){
            Coordinate::Extent firstTouch,lastTouch;uint64_t firstGeneration=0,lastGeneration=0;
            bool firstKnown=false;
            const bool reportGeometry=operation==Operation::ScreenGeometry;
            if(reportGeometry&&endpoint_->touchExtent){
                if(halt())return Code::Cancelled;
                try{firstKnown=endpoint_->touchExtent(firstTouch.width,firstTouch.height,firstGeneration)&&firstGeneration&&firstGeneration<=9007199254740991ULL&&Coordinate::validTouchPixels(firstTouch);}
                catch(...){firstKnown=false;}
                if(halt())return Code::Cancelled;
            }
            Screen sample;const Code observed=endpoint_->screen(sample,halt);
            if(observed!=Code::OK)return observed;
            if(!validScreen(sample))return Code::BackendUnavailable;
            if(reportGeometry){
                result.renderPixels=nominalRenderPixels(sample);
                if(firstKnown&&!halt()){
                    bool lastKnown=false;
                    try{lastKnown=endpoint_->touchExtent(lastTouch.width,lastTouch.height,lastGeneration)&&Coordinate::validTouchPixels(lastTouch);}
                    catch(...){lastKnown=false;}
                    if(lastKnown&&firstGeneration==lastGeneration&&Coordinate::same(firstTouch,lastTouch)){
                        result.touchPixels=lastTouch;result.touchGeometryGeneration=lastGeneration;
                    }
                }
            }
            result.screen=sample;return Code::OK;
        });
    }
    template<class R,class Token,class Reader> R observe(Operation operation,const Stop &stop,const Clock &clock,
        const Token &admission,const Reader &reader){
        R result;if(!stop){result.code=Code::Cancelled;return result;}if(!clock)return result;
        try{
            const uint64_t start=clock();uint64_t previous=start;constexpr uint64_t exact=9007199254740991ULL;
            if(start>exact)return result;
            uint32_t ceiling=operation==Operation::SettingsRead?500:2000;size_t count=0;const auto contracts=Contracts(count);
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
