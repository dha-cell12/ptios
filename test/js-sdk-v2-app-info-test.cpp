#include "../shared/jsruntime/TLinkJSAppCore.h"
#include <cassert>
#include <cstdio>
#include <stdexcept>
using namespace TLinkJSSDK;
using namespace TLinkJSSDK::App;
namespace Q=TLinkAppQueries;
struct Rig {
    Code licensed=Code::OK,stopped=Code::OK;unsigned queries=0;uint64_t clock=100;
    Info value;
    std::function<Code(const std::function<bool()> &)> hook;
    ProviderPtr provider;
    explicit Rig(Platform platform=Platform::Rootfull){
        value.bundleId="test.fixture";value.name={true,"Fixture"};value.shortVersion={true,"1.2"};
        Endpoint endpoint;endpoint.platform=platform;endpoint.authorizeInfo=[this]{return licensed;};
        endpoint.info=[this](const std::string &bid,Info &out,const std::function<bool()> &stop){
            ++queries;assert(bid=="test.fixture");if(hook){const Code code=hook(stop);if(code!=Code::OK)return code;}
            out=value;return Code::OK;
        };
        installEndpoint(std::move(endpoint));provider=nativeProvider(platform==Platform::Rootfull?"rootfull":"trollstore","native");assert(provider);
    }
    Result run(const std::string &bid="test.fixture"){return provider->info(bid,[this]{return stopped;},[this]{return clock;});}
};
int main(){
    for(const auto &bytes:{std::string("\xc0\xaf"),std::string("\xed\xa0\x80"),std::string("\xf4\x90\x80\x80"),
        std::string("\xf0\x9f"),std::string("\x80"),std::string("a\0b",3)})assert(!infoText(bytes,1024));
    assert(infoText("\xf0\x9f\x92\xa1",4)&&!infoText("\xf0\x9f\x92\xa1",3));
    assert(valid(InfoField{true,""},1)&&valid(InfoField{},1)&&!valid(InfoField{false,"unexpected"},1024));
    for(Platform platform:{Platform::Rootfull,Platform::TrollStore}){
        Rig rig(platform);assert(rig.provider->availability(Operation::AppRunning)==Code::Unsupported);
        assert(rig.provider->availability(Operation::AppInfo)==Code::OK);
        assert(!nativeProvider("rootfull","helper")&&!nativeProvider("trollstore","helper"));
        auto result=rig.run();assert(result.code==Code::OK&&result.info.name.value=="Fixture"&&!result.info.bundleVersion.known&&rig.queries==1);
        for(const auto &bid:{std::string(),std::string("../fixture"),std::string("test..fixture"),std::string(256,'x'),std::string("test.\xc3\xa9"),std::string("test\0fixture",12)})
            assert(rig.run(bid).code==Code::InvalidArgument);
        assert(rig.queries==1);
        rig.licensed=Code::LicenseRequired;assert(rig.run().code==Code::LicenseRequired&&rig.queries==1);rig.licensed=Code::OK;
        rig.stopped=Code::OwnerMismatch;assert(rig.run().code==Code::OwnerMismatch&&rig.queries==1);rig.stopped=Code::OK;
        assert(rig.provider->info("test.fixture",Stop{}).code==Code::Cancelled&&rig.queries==1);
        {Q::BindingAdmission a,b;assert(rig.run().code==Code::Busy&&rig.queries==1);}
        {Q::Admission a,b;assert(rig.run().code==Code::Busy&&rig.queries==1);}
        rig.value.bundleId="test.other";assert(rig.run().code==Code::ContextChanged);rig.value.bundleId="test.fixture";
        rig.value.name.value=std::string(1025,'x');assert(rig.run().code==Code::BackendUnavailable);
        rig.value.name.value="Fixture";rig.value.shortVersion.value=std::string(257,'1');assert(rig.run().code==Code::BackendUnavailable);
        rig.value.shortVersion.value="1.2";rig.value.name.value="\xed\xa0\x80";assert(rig.run().code==Code::BackendUnavailable);
        rig.value.name={};assert(rig.run().code==Code::OK); // Unknown stays nullable, never fabricated.
        rig.hook=[&](const std::function<bool()> &stop){rig.licensed=Code::LicenseRequired;assert(stop());rig.licensed=Code::OK;return Code::OK;};
        assert(rig.run().code==Code::LicenseRequired);
        rig.hook=[&](const std::function<bool()> &stop){rig.stopped=Code::Cancelled;assert(stop());rig.stopped=Code::OK;return Code::OK;};
        assert(rig.run().code==Code::Cancelled);
        rig.hook=[&](const std::function<bool()> &){rig.clock+=500;return Code::OK;};assert(rig.run().code==Code::Timeout);
        rig.hook=[&](const std::function<bool()> &){--rig.clock;return Code::OK;};assert(rig.run().code==Code::BackendUnavailable);
        rig.hook=[](const std::function<bool()> &)->Code{throw std::runtime_error("fixture");};assert(rig.run().code==Code::BackendUnavailable);
        assert(!Q::pending()&&!Q::bindingPending());
        rig.hook=[&](const std::function<bool()> &){rig.provider->close();return Code::OK;};assert(rig.run().code==Code::Cancelled);
        const unsigned old=rig.queries;assert(rig.run().code==Code::Cancelled&&rig.queries==old);
    }
    {Rig first;Rig next;assert(first.run().code==Code::ContextChanged&&first.queries==0);}
    assert(!Q::pending()&&!Q::bindingPending());
    puts("SDK v2 app.info schema/UTF-8, operation-specific admission, revoke, owner/deadline and nullable fields PASS; device unqualified.");
}
