#include "../shared/jsruntime/TLinkJSDeviceCore.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <limits>
#include <stdexcept>
using namespace TLinkJSSDK::Device;
namespace S=TLinkSystemStatus;
EndpointPtr TLinkDeviceEndpointFromOtherTranslationUnit();
struct Rig {
    Code supported=Code::OK,licensed=Code::OK,stopped=Code::OK;
    Status sample;uint64_t now=100;unsigned reads=0;ProviderPtr provider;std::function<void(const std::function<bool()> &)> hook;
    explicit Rig(Platform platform){
        sample.os=true;sample.major=26;sample.machine=true;std::memcpy(sample.hardwareMachine,"fixture-machine",16);
        sample.processors=true;sample.processorsTotal=8;sample.processorsActive=6;
        sample.memory=true;sample.physicalMemory=std::numeric_limits<uint64_t>::max();sample.uptimeKnown=true;sample.uptimeSeconds=100.25;
        sample.storage=S::disk(100,20,10,4096);sample.battery.support=S::State::Available;
        Endpoint ep;ep.platform=platform;ep.authorize=[this]{return licensed;};ep.statusSupport=[this]{return supported;};
        ep.status=[this](Status &out,const std::function<bool()> &halt){++reads;if(hook)hook(halt);out=sample;return Code::OK;};
        installEndpoint(std::move(ep));provider=nativeProvider(platform==Platform::Rootfull?"rootfull":"trollstore","native");assert(provider);
    }
    StatusResult run(){return provider->status([this]{return stopped;},[this]{return now;});}
};
int main(){
    for(Platform platform:{Platform::Rootfull,Platform::TrollStore}){
        Rig r(platform);assert(endpointSnapshot()==TLinkDeviceEndpointFromOtherTranslationUnit());
        assert(r.provider->availability()==Code::Unsupported); // Independent from battery/geometry support.
        assert(!nativeProvider("rootfull","helper")&&!nativeProvider("trollstore","helper"));
        assert(!nativeProvider(platform==Platform::Rootfull?"trollstore":"rootfull","native"));
        auto result=r.run();assert(result.code==Code::OK&&result.platform==platform&&result.status.os&&result.status.machine);
        assert(result.status.physicalMemory==std::numeric_limits<uint64_t>::max()&&result.status.storage.available==40960);
        const auto valid=r.sample;r.sample.major=-1;r.sample.hardwareMachine[0]='\n';r.sample.storage.free=r.sample.storage.total+1;
        result=r.run();assert(result.code==Code::OK&&!result.status.os&&!result.status.machine&&!result.status.storage.valid);r.sample=valid;
        std::memset(r.sample.hardwareMachine,'x',sizeof(r.sample.hardwareMachine));assert(!r.run().status.machine);r.sample=valid;
        r.sample.battery.monitoring=true;r.sample.battery.level=std::numeric_limits<double>::quiet_NaN();r.sample.battery.state=99;
        result=r.run();assert(result.code==Code::OK&&S::levelState(result.status.battery)==S::State::Unavailable&&S::chargingState(result.status.battery)==S::State::Unavailable);
        r.sample=valid;const auto before=r.reads;r.supported=Code::Unsupported;assert(r.run().code==Code::Unsupported&&r.reads==before);r.supported=Code::OK;
        r.licensed=Code::LicenseRequired;assert(r.run().code==Code::LicenseRequired&&r.reads==before);r.licensed=Code::OK;
        r.stopped=Code::OwnerMismatch;assert(r.run().code==Code::OwnerMismatch&&r.reads==before);r.stopped=Code::OK;
        assert(r.provider->status(Stop{}).code==Code::Cancelled&&r.reads==before);
        {S::Admission a,b,c,d;assert(a&&b&&c&&d);assert(r.run().code==Code::Busy&&r.reads==before);}
        r.hook=[&](const std::function<bool()> &halt){r.licensed=Code::LicenseRequired;assert(halt());r.licensed=Code::OK;};assert(r.run().code==Code::LicenseRequired);
        r.hook=[&](const std::function<bool()> &halt){r.stopped=Code::Cancelled;assert(halt());r.stopped=Code::OK;};assert(r.run().code==Code::Cancelled);
        r.hook=[&](const std::function<bool()> &){r.now+=2000;};assert(r.run().code==Code::Timeout);
        r.hook=[&](const std::function<bool()> &){--r.now;};assert(r.run().code==Code::BackendUnavailable);
        r.hook=[](const std::function<bool()> &){throw std::runtime_error("fixture");};assert(r.run().code==Code::BackendUnavailable&&S::pending()==0);
        r.hook=[&](const std::function<bool()> &){r.provider->close();};assert(r.run().code==Code::Cancelled);
        const auto closed=r.reads;assert(r.run().code==Code::Cancelled&&r.reads==closed);
    }
    {Rig old(Platform::Rootfull);Rig replacement(Platform::Rootfull);assert(old.run().code==Code::ContextChanged&&old.reads==0);}
    assert(!S::pending());puts("SDK v2 partial system.status field guards, shared admission, revoke/clock/endpoint and lifecycle PASS; Foundation/device unqualified.");
}
