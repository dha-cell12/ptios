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
    uint64_t now=100;unsigned reads=0;Screen sample;ProviderPtr provider;
    std::function<void(const std::function<bool()> &)> hook;
    explicit Rig(Platform platform){
        sample.valid=true;sample.ui={393,852};sample.fixed=sample.ui;sample.nativePixels={1179,2556};sample.scale=3;sample.nativeScale=3;
        Endpoint endpoint;endpoint.platform=platform;endpoint.authorize=[this]{return licensed;};endpoint.screenSupport=[this]{return supported;};
        endpoint.screen=[this](Screen &out,const std::function<bool()> &halt){++reads;if(hook)hook(halt);out=sample;return readCode;};
        installEndpoint(std::move(endpoint));provider=nativeProvider(platform==Platform::Rootfull?"rootfull":"trollstore","native");assert(provider);
    }
    ScreenResult run(){return provider->geometry([this]{return stopped;},[this]{return now;});}
};
int main(){
    for(Platform platform:{Platform::Rootfull,Platform::TrollStore}){
        Rig r(platform);assert(endpointSnapshot()==TLinkDeviceEndpointFromOtherTranslationUnit());
        assert(r.provider->availability(TLinkJSSDK::Operation::ScreenGeometry)==Code::OK);
        assert(r.provider->availability()==Code::Unsupported); // No battery dependency.
        assert(!nativeProvider("rootfull","helper")&&!nativeProvider("trollstore","helper"));
        assert(!nativeProvider(platform==Platform::Rootfull?"trollstore":"rootfull","native"));
        auto result=r.run();assert(result.code==Code::OK&&result.screen.ui.width==393&&result.screen.nativePixels.width==1179);
        assert(result.screen.interfaceOrientation==G::Orientation::Unknown&&result.startedMs==100&&result.completedMs==100);
        // Report independently observed units, never derive a UI-to-capture transform.
        r.sample.ui={852.5,393.25};r.sample.fixed={393,852};r.sample.nativeScale=2.75;
        result=r.run();assert(result.code==Code::OK&&result.screen.ui.width==852.5&&result.screen.fixed.width==393&&result.screen.nativeScale==2.75);
        const auto good=r.sample;
        for(double bad:{0.0,-1.0,32769.0,std::numeric_limits<double>::infinity(),std::numeric_limits<double>::quiet_NaN()}){
            r.sample=good;r.sample.ui.width=bad;assert(r.run().code==Code::BackendUnavailable);
            r.sample=good;r.sample.fixed.height=bad;assert(r.run().code==Code::BackendUnavailable);
            r.sample=good;r.sample.nativePixels.width=bad;assert(r.run().code==Code::BackendUnavailable);
        }
        r.sample=good;r.sample.nativePixels.width=1179.5;assert(r.run().code==Code::BackendUnavailable);
        r.sample=good;r.sample.nativePixels={8192,8192};assert(r.run().code==Code::BackendUnavailable);
        r.sample=good;r.sample.interfaceOrientation=G::Orientation::LandscapeLeft;assert(r.run().code==Code::BackendUnavailable);r.sample=good;
        unsigned before=r.reads;
        r.supported=Code::Unsupported;assert(r.run().code==Code::Unsupported&&r.reads==before);r.supported=Code::OK;
        r.licensed=Code::LicenseRequired;assert(r.run().code==Code::LicenseRequired&&r.reads==before);r.licensed=Code::OK;
        r.stopped=Code::Cancelled;assert(r.run().code==Code::Cancelled&&r.reads==before);r.stopped=Code::OK;
        assert(r.provider->geometry(Stop{}).code==Code::Cancelled&&r.reads==before);
        {TLinkSystemStatus::Admission a,b,c,d;assert(a&&b&&c&&d);assert(r.run().code==Code::Busy&&r.reads==before);}
        r.readCode=Code::ContextChanged;assert(r.run().code==Code::ContextChanged);r.readCode=Code::OK;
        r.hook=[&](const std::function<bool()> &halt){r.licensed=Code::LicenseRequired;assert(halt());r.licensed=Code::OK;};assert(r.run().code==Code::LicenseRequired);
        r.hook=[&](const std::function<bool()> &halt){r.stopped=Code::Cancelled;assert(halt());r.stopped=Code::OK;};assert(r.run().code==Code::Cancelled);
        r.hook=[&](const std::function<bool()> &){r.now+=1999;};assert(r.run().code==Code::OK);
        r.hook=[&](const std::function<bool()> &){r.now+=2000;};assert(r.run().code==Code::Timeout);
        r.hook=[&](const std::function<bool()> &){--r.now;};assert(r.run().code==Code::BackendUnavailable);
        r.hook=[](const std::function<bool()> &){throw std::runtime_error("fixture");};assert(r.run().code==Code::BackendUnavailable&&!TLinkSystemStatus::pending());
        r.hook=[&](const std::function<bool()> &){r.provider->close();};assert(r.run().code==Code::Cancelled);
        before=r.reads;assert(r.run().code==Code::Cancelled&&r.reads==before);
    }
    {Rig old(Platform::Rootfull);Rig replacement(Platform::Rootfull);assert(old.run().code==Code::ContextChanged&&old.reads==0);}
    {Rig r(Platform::Rootfull);r.hook=[&](const std::function<bool()> &){installEndpoint(Endpoint{});};assert(r.run().code==Code::ContextChanged);}
    assert(!TLinkSystemStatus::pending());
    puts("SDK v2 live geometry units, G1 sample validation, shared admission and stop/revoke/context/run lifecycle PASS; capture/UI mapping/device unqualified.");
}
