#include "../shared/jsruntime/TLinkJSDeviceCore.h"
#include <cassert>
#include <cstdio>
#include <limits>
#include <stdexcept>
using namespace TLinkJSSDK::Device;
namespace G=TLinkScreenGeometry;
EndpointPtr TLinkDeviceEndpointFromOtherTranslationUnit();
struct Rig {
    Code supported=Code::OK,licensed=Code::OK,stopped=Code::OK,readCode=Code::OK;
    uint64_t clock=100;unsigned reads=0;Screen sample;ProviderPtr provider;
    std::function<void(const std::function<bool()> &)> hook;
    explicit Rig(Platform platform){
        sample.valid=true;sample.ui={360,640};sample.fixed=sample.ui;sample.nativePixels={1080,1920};sample.scale=3;sample.nativeScale=3;
        Endpoint endpoint;endpoint.platform=platform;endpoint.authorize=[this]{return licensed;};
        endpoint.screenSupport=[this]{return supported;};
        endpoint.screen=[this](Screen &out,const std::function<bool()> &stop){++reads;if(hook)hook(stop);out=sample;return readCode;};
        installEndpoint(std::move(endpoint));provider=nativeProvider(platform==Platform::Rootfull?"rootfull":"trollstore","native");assert(provider);
    }
    ScreenResult run(){return provider->screen([this]{return stopped;},[this]{return clock;});}
};
int main(){
    for(Platform platform:{Platform::Rootfull,Platform::TrollStore}){
        Rig r(platform);assert(endpointSnapshot()==TLinkDeviceEndpointFromOtherTranslationUnit());
        assert(r.provider->availability()==Code::Unsupported); // Battery support does not follow screen support.
        assert(r.provider->availability(TLinkJSSDK::Operation::AppInfo)==Code::Unsupported);
        assert(!nativeProvider("rootfull","helper")&&!nativeProvider("trollstore","helper"));
        assert(!nativeProvider(platform==Platform::Rootfull?"trollstore":"rootfull","native"));
        const auto good=r.sample;auto result=r.run();assert(result.code==Code::OK&&result.screen.nativePixels.width==1080&&result.screen.scale==3);
        for(double invalid:{0.0,-1.0,1080.5,32769.0,std::numeric_limits<double>::infinity(),std::numeric_limits<double>::quiet_NaN()}){
            r.sample=good;r.sample.nativePixels.width=invalid;assert(r.run().code==Code::BackendUnavailable);
        }
        r.sample=good;r.sample.nativePixels={8192,8192};assert(r.run().code==Code::BackendUnavailable);
        r.sample=good;r.sample.scale=0.5;assert(r.run().code==Code::BackendUnavailable);
        r.sample=good;r.sample.nativeScale=9;assert(r.run().code==Code::BackendUnavailable);
        r.sample=good;r.sample.fixed.width=0;assert(r.run().code==Code::BackendUnavailable);
        r.sample=good;r.sample.interfaceOrientation=G::Orientation::Portrait;assert(r.run().code==Code::BackendUnavailable);
        r.sample=good;r.sample.valid=false;assert(r.run().code==Code::BackendUnavailable);r.sample=good;
        unsigned before=r.reads;
        r.supported=Code::Unsupported;assert(r.run().code==Code::Unsupported&&r.reads==before);r.supported=Code::OK;
        r.licensed=Code::LicenseRequired;assert(r.run().code==Code::LicenseRequired&&r.reads==before);r.licensed=Code::OK;
        r.stopped=Code::OwnerMismatch;assert(r.run().code==Code::OwnerMismatch&&r.reads==before);r.stopped=Code::OK;
        assert(r.provider->screen(Stop{}).code==Code::Cancelled&&r.reads==before);
        {TLinkSystemStatus::Admission a,b,c,d;assert(a&&b&&c&&d);assert(r.run().code==Code::Busy&&r.reads==before);}
        r.readCode=Code::ContextChanged;assert(r.run().code==Code::ContextChanged);r.readCode=Code::OK;
        r.hook=[&](const std::function<bool()> &halt){r.licensed=Code::LicenseRequired;assert(halt());r.licensed=Code::OK;};assert(r.run().code==Code::LicenseRequired);
        r.hook=[&](const std::function<bool()> &halt){r.stopped=Code::Cancelled;assert(halt());r.stopped=Code::OK;};assert(r.run().code==Code::Cancelled);
        r.hook=[&](const std::function<bool()> &){r.clock+=1999;};assert(r.run().code==Code::OK);
        r.hook=[&](const std::function<bool()> &){r.clock+=2000;};assert(r.run().code==Code::Timeout);
        r.hook=[&](const std::function<bool()> &){--r.clock;};assert(r.run().code==Code::BackendUnavailable);
        r.hook=[](const std::function<bool()> &){throw std::runtime_error("fixture");};assert(r.run().code==Code::BackendUnavailable);
        assert(!TLinkSystemStatus::pending());r.hook=[&](const std::function<bool()> &){r.provider->close();};assert(r.run().code==Code::Cancelled);
        before=r.reads;assert(r.run().code==Code::Cancelled&&r.reads==before);
    }
    {Rig old(Platform::Rootfull);Rig replacement(Platform::Rootfull);assert(old.run().code==Code::ContextChanged&&old.reads==0);}
    assert(!TLinkSystemStatus::pending());
    puts("SDK v2 screen native-display validation, shared admission and run lifecycle PASS; capture/orientation/device unqualified.");
}
