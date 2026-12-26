#include "../shared/jsruntime/TLinkJSAppCore.h"
#include <cassert>
#include <cstdio>
#include <map>
#include <stdexcept>
using namespace TLinkJSSDK;
using namespace TLinkJSSDK::App;
namespace Q=TLinkAppQueries;
namespace B=TLinkAppQueriesBackend;
struct Backend {
    Q::Support support=Q::Support::Reported;
    bool pidOK=true,processOK=true;
    unsigned registrations=0,pidReads=0;
    std::vector<int64_t> ids{12};std::map<int64_t,unsigned> reads;
    std::function<void(unsigned,B::Registration &)> registrationHook;
    std::function<void(int64_t,unsigned,B::Process &)> processHook;
    std::function<void()> pidHook;
    Q::Support registration(const std::string &bid,B::Registration &out,const std::function<bool()> &){
        ++registrations;out.bundleId=bid;out.primary=true;out.directory="/private/Fixture.app";out.executableName="Runner";
        out.directoryStamp.inode=1;out.infoStamp.inode=2;out.infoStamp.size=128;
        if(registrationHook)registrationHook(registrations,out);return support;
    }
    bool pids(std::vector<int64_t> &out,const std::function<bool()> &){++pidReads;out=ids;if(pidHook)pidHook();return pidOK;}
    bool process(int64_t pid,B::Process &out,const std::function<bool()> &){
        const auto n=++reads[pid];out.pid=pid;out.birth=100;out.path="/private/Fixture.app/Runner";
        if(processHook)processHook(pid,n,out);return processOK;
    }
};
static void observations(){
    const std::function<bool()> live=[]{return false;};State state;
    {Backend b;assert(observeState(b,"test.fixture",state,live)==StateOutcome::Observed);
        assert(valid(state)&&state.runningObserved&&state.pid==12&&b.registrations==2&&b.reads[12]==3);}
    {Backend b;b.ids.clear();assert(observeState(b,"test.fixture",state,live)==StateOutcome::Unobserved);
        assert(valid(state)&&!state.runningObserved&&state.pid==0&&b.registrations==2);}
    {Backend b;b.ids={12,12,0,-1,int64_t(INT32_MAX)+1};assert(observeState(b,"test.fixture",state,live)==StateOutcome::Observed&&b.reads.size()==1);}
    {Backend b;b.ids={12,13};assert(observeState(b,"test.fixture",state,live)==StateOutcome::Changed&&state.bundleId.empty());}
    {Backend b;b.processOK=false;assert(observeState(b,"test.fixture",state,live)==StateOutcome::Unobserved);}
    {Backend b;b.processHook=[](int64_t,unsigned,B::Process &p){p.path="/private/Other.app/Runner";};assert(observeState(b,"test.fixture",state,live)==StateOutcome::Unobserved);}
    {Backend b;b.processHook=[](int64_t,unsigned n,B::Process &p){if(n==2)++p.birth;};assert(observeState(b,"test.fixture",state,live)==StateOutcome::Changed);}
    {Backend b;b.processHook=[](int64_t,unsigned n,B::Process &p){if(n==3)++p.birth;};assert(observeState(b,"test.fixture",state,live)==StateOutcome::Changed);}
    {Backend b;b.processHook=[](int64_t,unsigned n,B::Process &p){if(n==2)++p.pid;};assert(observeState(b,"test.fixture",state,live)==StateOutcome::Changed);}
    {Backend b;b.registrationHook=[](unsigned n,B::Registration &r){if(n==2)++r.infoStamp.inode;};assert(observeState(b,"test.fixture",state,live)==StateOutcome::Changed);}
    {Backend b;b.registrationHook=[](unsigned,B::Registration &r){r.bundleId="test.other";};assert(observeState(b,"test.fixture",state,live)==StateOutcome::Unavailable);}
    {Backend b;b.ids.resize(Q::MaxCandidates+1,12);assert(observeState(b,"test.fixture",state,live)==StateOutcome::Unavailable&&b.reads.empty());}
    {Backend b;b.pidOK=false;assert(observeState(b,"test.fixture",state,live)==StateOutcome::Unavailable);}
    {Backend b;b.support=Q::Support::Unsupported;assert(observeState(b,"test.fixture",state,live)==StateOutcome::Unsupported&&b.pidReads==0);}
    {Backend b;b.support=Q::Support::Unavailable;assert(observeState(b,"test.fixture",state,live)==StateOutcome::Unavailable&&b.pidReads==0);}
    {Backend b;assert(observeState(b,"../fixture",state,live)==StateOutcome::Invalid&&b.registrations==0);}
    {Backend b;assert(observeState(b,"test.fixture",state,[]{return true;})==StateOutcome::Stopped&&b.registrations==0);}
    {Backend b;bool stopped=false;b.pidHook=[&]{stopped=true;};assert(observeState(b,"test.fixture",state,[&]{return stopped;})==StateOutcome::Stopped);}
}
struct Rig {
    Code licensed=Code::OK,stopped=Code::OK,supported=Code::OK;uint64_t clock=100;unsigned calls=0;
    State value{"test.fixture",true,12};
    std::function<void(const std::function<bool()> &)> hook;
    ProviderPtr provider;
    explicit Rig(Platform platform){
        Endpoint endpoint;endpoint.platform=platform;endpoint.authorizeState=[this]{return licensed;};
        endpoint.support=[this](Operation operation){assert(operation==Operation::AppState);return supported;};
        endpoint.state=[this](const std::string &,State &out,const std::function<bool()> &stop){++calls;if(hook)hook(stop);out=value;return Code::OK;};
        installEndpoint(std::move(endpoint));provider=nativeProvider(platform==Platform::Rootfull?"rootfull":"trollstore","native");assert(provider);
    }
    Result run(const std::string &bid="test.fixture"){return provider->state(bid,[this]{return stopped;},[this]{return clock;});}
};
int main(){
    observations();
    for(Platform platform:{Platform::Rootfull,Platform::TrollStore}){
        Rig rig(platform);assert(rig.provider->availability(Operation::AppState)==Code::OK);
        assert(rig.provider->availability(Operation::AppInfo)==Code::Unsupported&&rig.provider->availability()==Code::Unsupported);
        assert(!nativeProvider("rootfull","helper")&&!nativeProvider("trollstore","helper"));
        assert(rig.run().code==Code::OK&&rig.calls==1);
        rig.supported=Code::Unsupported;assert(rig.run().code==Code::Unsupported&&rig.calls==1);rig.supported=Code::OK;
        for(const auto &bid:{std::string(),std::string("test..fixture"),std::string("../fixture"),std::string(256,'x'),std::string("test\0fixture",12)})
            assert(rig.run(bid).code==Code::InvalidArgument);
        assert(rig.calls==1);rig.licensed=Code::LicenseRequired;assert(rig.run().code==Code::LicenseRequired&&rig.calls==1);rig.licensed=Code::OK;
        rig.stopped=Code::OwnerMismatch;assert(rig.run().code==Code::OwnerMismatch&&rig.calls==1);rig.stopped=Code::OK;
        {Q::BindingAdmission a,b;assert(rig.run().code==Code::Busy&&rig.calls==1);}
        {Q::Admission a,b;assert(rig.run().code==Code::Busy&&rig.calls==1);}
        rig.value.pid=0;assert(rig.run().code==Code::BackendUnavailable);rig.value.runningObserved=false;assert(rig.run().code==Code::OK);
        rig.value.bundleId="test.other";assert(rig.run().code==Code::ContextChanged);rig.value.bundleId="test.fixture";
        rig.hook=[&](const std::function<bool()> &stop){rig.licensed=Code::LicenseRequired;assert(stop());rig.licensed=Code::OK;};assert(rig.run().code==Code::LicenseRequired);
        rig.hook=[&](const std::function<bool()> &stop){rig.stopped=Code::Cancelled;assert(stop());rig.stopped=Code::OK;};assert(rig.run().code==Code::Cancelled);
        rig.hook=[&](const std::function<bool()> &stop){rig.supported=Code::Unsupported;assert(stop());rig.supported=Code::OK;};assert(rig.run().code==Code::Unsupported);
        rig.hook=[&](const std::function<bool()> &){rig.clock+=500;};assert(rig.run().code==Code::Timeout);
        rig.hook=[&](const std::function<bool()> &){--rig.clock;};assert(rig.run().code==Code::BackendUnavailable);
        rig.hook=[](const std::function<bool()> &){throw std::runtime_error("fixture");};assert(rig.run().code==Code::BackendUnavailable);
        assert(!Q::pending()&&!Q::bindingPending());
        rig.hook=[&](const std::function<bool()> &){rig.provider->close();};assert(rig.run().code==Code::Cancelled);
        const auto old=rig.calls;assert(rig.run().code==Code::Cancelled&&rig.calls==old);
    }
    {Rig old(Platform::Rootfull);Rig replacement(Platform::Rootfull);assert(old.run().code==Code::ContextChanged&&old.calls==0);}
    assert(!Q::pending()&&!Q::bindingPending());
    puts("SDK v2 app.state registered-process/PID-birth rechecks, unknown-not-absence, admission and run lifecycle PASS; device unqualified.");
}
