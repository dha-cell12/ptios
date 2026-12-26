#include "../shared/jsruntime/TLinkJSDeviceCore.h"
#include <cassert>
#include <cstdio>
#include <limits>
#include <stdexcept>
using namespace TLinkJSSDK::Device;
namespace S=TLinkSystemStatus;
EndpointPtr TLinkDeviceEndpointFromOtherTranslationUnit();
struct Rig {
    Code supported=Code::OK,licensed=Code::OK,stopped=Code::OK;uint64_t clock=100;unsigned reads=0;
    Battery sample;ProviderPtr provider;std::function<void(const std::function<bool()> &)> hook;
    explicit Rig(Platform platform){
        sample.support=S::State::Available;Endpoint endpoint;endpoint.platform=platform;
        endpoint.support=[this]{return supported;};endpoint.authorize=[this]{return licensed;};
        endpoint.battery=[this](Battery &out,const std::function<bool()> &stop){++reads;if(hook)hook(stop);out=sample;return Code::OK;};
        installEndpoint(std::move(endpoint));provider=nativeProvider(platform==Platform::Rootfull?"rootfull":"trollstore","native");assert(provider);
    }
    Result run(){return provider->battery([this]{return stopped;},[this]{return clock;});}
};
int main(){
    assert(!nativeProvider("rootfull","native"));
    for(Platform platform:{Platform::Rootfull,Platform::TrollStore}){
        Rig rig(platform);assert(!nativeProvider("rootfull","helper")&&!nativeProvider("trollstore","helper"));
        assert(endpointSnapshot()==TLinkDeviceEndpointFromOtherTranslationUnit());
        assert(!nativeProvider(platform==Platform::Rootfull?"trollstore":"rootfull","native"));
        auto result=rig.run();assert(result.code==Code::OK&&!result.battery.monitoring&&rig.reads==1);
        rig.sample.level=1;rig.sample.state=3;result=rig.run();
        assert(S::levelState(result.battery)==S::State::Unknown&&S::chargingState(result.battery)==S::State::Unknown);
        rig.sample.monitoring=true;rig.sample.level=0;rig.sample.state=1;result=rig.run();
        assert(S::levelState(result.battery)==S::State::Available&&result.battery.level==0&&S::chargingState(result.battery)==S::State::Available);
        rig.sample.level=1;rig.sample.state=3;result=rig.run();assert(result.battery.level*100==100&&result.battery.state==3);
        rig.sample.level=-1;rig.sample.state=0;result=rig.run();assert(S::levelState(result.battery)==S::State::Unknown&&S::chargingState(result.battery)==S::State::Unknown);
        for(double level:{std::numeric_limits<double>::quiet_NaN(),std::numeric_limits<double>::infinity(),-0.1,1.1}){
            rig.sample.level=level;result=rig.run();assert(result.code==Code::OK&&S::levelState(result.battery)==S::State::Unavailable);
        }
        rig.sample.state=-1;result=rig.run();assert(S::chargingState(result.battery)==S::State::Unavailable);
        rig.sample.support=S::State::Unsupported;assert(rig.run().code==Code::Unsupported);
        rig.sample.support=S::State::Unavailable;assert(rig.run().code==Code::BackendUnavailable);rig.sample.support=S::State::Available;
        const unsigned before=rig.reads;
        rig.supported=Code::Unsupported;assert(rig.run().code==Code::Unsupported&&rig.reads==before);rig.supported=Code::OK;
        rig.licensed=Code::LicenseRequired;assert(rig.run().code==Code::LicenseRequired&&rig.reads==before);rig.licensed=Code::OK;
        rig.stopped=Code::OwnerMismatch;assert(rig.run().code==Code::OwnerMismatch&&rig.reads==before);rig.stopped=Code::OK;
        assert(rig.provider->battery(Stop{}).code==Code::Cancelled&&rig.reads==before);
        {S::Admission a,b,c,d;assert(a&&b&&c&&d);assert(rig.run().code==Code::Busy&&rig.reads==before);}
        rig.hook=[&](const std::function<bool()> &stop){rig.licensed=Code::LicenseRequired;assert(stop());rig.licensed=Code::OK;};assert(rig.run().code==Code::LicenseRequired);
        rig.hook=[&](const std::function<bool()> &stop){rig.stopped=Code::Cancelled;assert(stop());rig.stopped=Code::OK;};assert(rig.run().code==Code::Cancelled);
        rig.hook=[&](const std::function<bool()> &){rig.clock+=2000;};assert(rig.run().code==Code::Timeout);
        rig.hook=[&](const std::function<bool()> &){--rig.clock;};assert(rig.run().code==Code::BackendUnavailable);
        rig.hook=[](const std::function<bool()> &){throw std::runtime_error("fixture");};assert(rig.run().code==Code::BackendUnavailable);
        assert(!S::pending());
        rig.hook=[&](const std::function<bool()> &){rig.provider->close();};assert(rig.run().code==Code::Cancelled);
        const auto closed=rig.reads;assert(rig.run().code==Code::Cancelled&&rig.reads==closed);
    }
    {Rig old(Platform::Rootfull);Rig replacement(Platform::Rootfull);assert(old.run().code==Code::ContextChanged&&old.reads==0);}
    assert(!S::pending());
    puts("SDK v2 battery native observer admission, units/unknowns/invalid values and run lifecycle PASS; UIDevice/device unqualified.");
}
