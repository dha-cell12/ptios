#include "../shared/jsruntime/TLinkJSDeviceCore.h"
#include <cassert>
#include <cstdio>
#include <limits>
#include <stdexcept>
using namespace TLinkJSSDK::Device;
namespace Q=TLinkDeviceSettings;
EndpointPtr TLinkDeviceEndpointFromOtherTranslationUnit();
struct Rig {
    Code supported=Code::OK,licensed=Code::OK,stopped=Code::OK;uint64_t now=100;unsigned reads=0;
    Settings sample;ProviderPtr provider;std::function<void(const std::function<bool()> &)> hook;
    explicit Rig(Platform platform){
        sample.brightnessSupport=sample.powerSupport=Q::State::Available;sample.brightnessBefore=sample.brightnessAfter=0.5;
        Endpoint ep;ep.platform=platform;ep.authorize=[this]{return licensed;};ep.settingsSupport=[this]{return supported;};
        ep.settings=[this](Settings &out,const std::function<bool()> &halt){++reads;if(hook)hook(halt);out=sample;return Code::OK;};
        installEndpoint(std::move(ep));provider=nativeProvider(platform==Platform::Rootfull?"rootfull":"trollstore","native");assert(provider);
    }
    SettingsResult run(){return provider->settings([this]{return stopped;},[this]{return now;});}
};
int main(){
    for(Platform platform:{Platform::Rootfull,Platform::TrollStore}){
        Rig r(platform);assert(endpointSnapshot()==TLinkDeviceEndpointFromOtherTranslationUnit());
        assert(r.provider->availability()==Code::Unsupported&&r.provider->availability(TLinkJSSDK::Operation::SystemStatus)==Code::Unsupported);
        assert(!nativeProvider("rootfull","helper")&&!nativeProvider("trollstore","helper"));
        assert(!nativeProvider(platform==Platform::Rootfull?"trollstore":"rootfull","native"));
        auto result=r.run();assert(result.code==Code::OK&&result.platform==platform&&result.settings.brightnessAfter==0.5);
        assert(Q::brightness(result.settings.brightnessSupport,result.settings.brightnessBefore,result.settings.brightnessAfter)==Q::State::Available);
        r.sample.brightnessAfter=0.75;r.sample.powerAfter=true;result=r.run();
        assert(result.code==Code::OK&&Q::brightness(result.settings.brightnessSupport,result.settings.brightnessBefore,result.settings.brightnessAfter)==Q::State::Inconsistent);
        assert(Q::power(result.settings.powerSupport,result.settings.powerBefore,result.settings.powerAfter)==Q::State::Inconsistent);
        for(double bad:{-1.0,1.1,std::numeric_limits<double>::quiet_NaN(),std::numeric_limits<double>::infinity()}){
            r.sample.brightnessAfter=bad;result=r.run();assert(result.code==Code::OK&&Q::brightness(result.settings.brightnessSupport,result.settings.brightnessBefore,result.settings.brightnessAfter)==Q::State::Unavailable);
        }
        r.sample=Settings{};result=r.run();assert(result.code==Code::OK&&result.settings.brightnessSupport==Q::State::Unsupported);
        const unsigned before=r.reads;r.supported=Code::Unsupported;assert(r.run().code==Code::Unsupported&&r.reads==before);r.supported=Code::OK;
        r.licensed=Code::LicenseRequired;assert(r.run().code==Code::LicenseRequired&&r.reads==before);r.licensed=Code::OK;
        r.stopped=Code::OwnerMismatch;assert(r.run().code==Code::OwnerMismatch&&r.reads==before);r.stopped=Code::OK;
        assert(r.provider->settings(Stop{}).code==Code::Cancelled&&r.reads==before);
        {Q::Admission a,b,c,d;assert(a&&b&&c&&d);assert(r.run().code==Code::Busy&&r.reads==before);}
        {TLinkSystemStatus::Admission a,b,c,d;assert(a&&b&&c&&d);assert(r.run().code==Code::OK);}
        r.hook=[&](const std::function<bool()> &halt){r.licensed=Code::LicenseRequired;assert(halt());r.licensed=Code::OK;};assert(r.run().code==Code::LicenseRequired);
        r.hook=[&](const std::function<bool()> &halt){r.stopped=Code::Cancelled;assert(halt());r.stopped=Code::OK;};assert(r.run().code==Code::Cancelled);
        r.hook=[&](const std::function<bool()> &){r.now+=499;};assert(r.run().code==Code::OK);
        r.hook=[&](const std::function<bool()> &){r.now+=500;};assert(r.run().code==Code::Timeout);
        r.hook=[&](const std::function<bool()> &){--r.now;};assert(r.run().code==Code::BackendUnavailable);
        r.hook=[](const std::function<bool()> &){throw std::runtime_error("fixture");};assert(r.run().code==Code::BackendUnavailable&&!Q::pending());
        r.hook=[&](const std::function<bool()> &){r.provider->close();};assert(r.run().code==Code::Cancelled);
        const unsigned closed=r.reads;assert(r.run().code==Code::Cancelled&&r.reads==closed);
    }
    {Rig old(Platform::Rootfull);Rig replacement(Platform::Rootfull);assert(old.run().code==Code::ContextChanged&&old.reads==0);}
    assert(!Q::pending());puts("SDK v2 read-only settings partial/inconsistent fields, shared S2a admission, 500ms stop/revoke/clock and run lifecycle PASS; Foundation/device unqualified.");
}
