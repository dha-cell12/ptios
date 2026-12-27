#include "../shared/jsruntime/TLinkJSAppCore.h"
#include <cassert>
#include <cstdio>
#include <stdexcept>
using namespace TLinkJSSDK::App;
namespace Q=TLinkAppQueries;
EndpointPtr TLinkAppEndpointFromOtherTranslationUnit();
struct Rig{
    uint64_t time=10;unsigned reads=0,gates=0,supportChecks=0;
    Code gate=Code::OK,support=Code::OK,caller=Code::OK;
    FrontmostSample first,last;
    std::function<Code(FrontmostSample &,const std::function<bool()> &,unsigned)> hook;
    ProviderPtr provider;
    explicit Rig(Platform platform=Platform::Rootfull){
        first={platform==Platform::Rootfull?FrontmostSource::RootSpringBoard:FrontmostSource::TrollSBSCopy,true,"test.foreground"};last=first;
        Endpoint endpoint;endpoint.platform=platform;
        endpoint.authorizeFrontmost=[this]{++gates;return gate;};
        endpoint.frontmostSupport=[this]{++supportChecks;return support;};
        endpoint.support=[](TLinkJSSDK::Operation){assert(false&&"foreground must not query registration/process support");return Code::Unsupported;};
        endpoint.frontmost=[this](FrontmostSample &sample,const std::function<bool()> &stop){
            assert(!stop());++reads;
            if(hook)return hook(sample,stop,reads);
            sample=reads%2?first:last;return Code::OK;
        };
        installEndpoint(std::move(endpoint));
        provider=nativeProvider(platform==Platform::Rootfull?"rootfull":"trollstore","native");assert(provider);
    }
    Result run(){reads=0;return provider->frontmost([&]{return caller;},[&]{return time;});}
};
static void emptyFailure(const Result &result,Code expected){
    assert(result.code==expected&&result.foreground.sample.source==FrontmostSource::Unknown&&result.foreground.sample.bundleId.empty());
}
int main(){
    for(const auto platform:{Platform::Rootfull,Platform::TrollStore}){
        Rig r(platform);
        assert(endpointSnapshot()==TLinkAppEndpointFromOtherTranslationUnit());
        assert(!nativeProvider("rootfull","helper")&&!nativeProvider("trollstore","helper"));
        assert(!nativeProvider(platform==Platform::Rootfull?"trollstore":"rootfull","native"));
        assert(r.provider->availability(TLinkJSSDK::Operation::AppFrontmost)==Code::OK&&r.reads==0);
        auto got=r.run();assert(got.code==Code::OK&&r.reads==2&&got.foreground.sample.observed&&got.foreground.sample.bundleId=="test.foreground");
        assert(got.startedMs==10&&got.foreground.firstMs==10&&got.foreground.lastMs==10&&got.completedMs==10);
        r.first.bundleId=r.last.bundleId="com.apple.springboard";got=r.run();assert(got.code==Code::OK&&got.foreground.sample.bundleId=="com.apple.springboard");
        r.first.observed=r.last.observed=false;r.first.bundleId.clear();r.last.bundleId.clear();
        got=r.run();assert(got.code==Code::OK&&!got.foreground.sample.observed&&got.foreground.sample.bundleId.empty()&&r.reads==2);
        r.last.observed=true;r.last.bundleId="test.app";emptyFailure(r.run(),Code::ContextChanged);assert(r.reads==2);
        r.first=r.last;r.last.bundleId="test.other";emptyFailure(r.run(),Code::ContextChanged);
        r.last=r.first;
        if(platform==Platform::TrollStore){
            r.last.source=FrontmostSource::TrollSBSMainDisplay;emptyFailure(r.run(),Code::ContextChanged);r.last=r.first;
            r.first.source=r.last.source=FrontmostSource::TrollSBSMainDisplay;assert(r.run().code==Code::OK);
        }
        const auto stable=r.first;
        r.first.source=platform==Platform::Rootfull?FrontmostSource::TrollSBSCopy:FrontmostSource::RootSpringBoard;
        emptyFailure(r.run(),Code::BackendUnavailable);assert(r.reads==1);r.first=r.last=stable;
        for(const auto &bad:std::vector<std::string>{"","a..b","../path","test./bad","test app",std::string(256,'a'),"a.\xc3\xa9",std::string("a\0b",3)}){
            r.first.bundleId=bad;emptyFailure(r.run(),Code::BackendUnavailable);assert(r.reads==1);
        }
        r.first=r.last=stable;r.first.observed=false;emptyFailure(r.run(),Code::BackendUnavailable);r.first=r.last=stable;
        r.gate=Code::LicenseRequired;emptyFailure(r.run(),r.gate);assert(!r.reads);r.gate=Code::OK;
        r.support=Code::Unsupported;emptyFailure(r.run(),r.support);assert(!r.reads);r.support=Code::OK;
        r.caller=Code::Cancelled;emptyFailure(r.run(),r.caller);assert(!r.reads);r.caller=Code::OK;
        {Q::BindingAdmission first,second;assert(first&&second);emptyFailure(r.run(),Code::Busy);assert(!r.reads);}
        {Q::Admission first,second;assert(first&&second);emptyFailure(r.run(),Code::Busy);assert(!r.reads);}
        for(const auto code:{Code::Unsupported,Code::BackendUnavailable,Code::PermissionDenied,Code::OwnerMismatch}){
            r.hook=[&](FrontmostSample &,const std::function<bool()> &,unsigned){return code;};
            emptyFailure(r.run(),code);assert(r.reads==1);
        }
        r.hook=[&](FrontmostSample &,const std::function<bool()> &stop,unsigned){r.caller=Code::Cancelled;assert(stop());r.caller=Code::OK;assert(stop());return Code::OK;};
        emptyFailure(r.run(),Code::Cancelled);assert(r.reads==1);
        r.hook=[&](FrontmostSample &,const std::function<bool()> &stop,unsigned){r.gate=Code::LicenseRequired;assert(stop());r.gate=Code::OK;return Code::OK;};
        emptyFailure(r.run(),Code::LicenseRequired);assert(r.reads==1);
        r.hook=[&](FrontmostSample &sample,const std::function<bool()> &,unsigned n){sample=stable;if(n==2)r.time+=499;return Code::OK;};
        got=r.run();assert(got.code==Code::OK&&r.reads==2&&got.foreground.lastMs-got.startedMs==499&&got.completedMs==got.foreground.lastMs);
        r.hook=[&](FrontmostSample &sample,const std::function<bool()> &,unsigned n){sample=stable;if(n==2)r.time+=500;return Code::OK;};
        emptyFailure(r.run(),Code::Timeout);assert(r.reads==2);
        for(auto terminal:{Code::ContextChanged,Code::OwnerMismatch,Code::LicenseRequired,Code::PermissionDenied,Code::Expired,Code::InvalidArgument}){
            r.hook=[&,terminal](FrontmostSample &,const std::function<bool()> &,unsigned){r.time+=500;return terminal;};
            emptyFailure(r.run(),terminal);assert(r.reads==1);
            r.hook=[&,terminal](FrontmostSample &,const std::function<bool()> &,unsigned){r.caller=Code::OutputLimit;return terminal;};
            emptyFailure(r.run(),terminal);assert(r.reads==1);r.caller=Code::OK;
        }
        r.hook=[&](FrontmostSample &,const std::function<bool()> &stop,unsigned){r.time+=500;assert(stop());return Code::Cancelled;};
        emptyFailure(r.run(),Code::Timeout);assert(r.reads==1);
        r.hook=[&](FrontmostSample &sample,const std::function<bool()> &,unsigned){sample=stable;--r.time;return Code::OK;};
        emptyFailure(r.run(),Code::BackendUnavailable);
        r.hook=[](FrontmostSample &,const std::function<bool()> &,unsigned)->Code{throw std::runtime_error("fixture");};emptyFailure(r.run(),Code::BackendUnavailable);
        r.hook=[&](FrontmostSample &sample,const std::function<bool()> &,unsigned){sample=stable;r.provider->close();return Code::OK;};
        emptyFailure(r.run(),Code::Cancelled);assert(r.reads==1);emptyFailure(r.run(),Code::Cancelled);assert(!r.reads);
    }
    {Rig a,b;emptyFailure(a.run(),Code::ContextChanged);assert(!a.reads);}
    {Rig r;r.hook=[](FrontmostSample &,const std::function<bool()> &,unsigned){installEndpoint(Endpoint{});return Code::OK;};emptyFailure(r.run(),Code::ContextChanged);assert(r.reads==1);}
    assert(!Q::pending()&&!Q::bindingPending());
    puts("SDK v2 foreground direct sample/source validation, two-endpoint/unknown, no process fallback, admission, stop/revoke/clock/owner PASS.");
}
