#include "../shared/jsruntime/TLinkJSWaitAppProbe.h"
#include <cassert>
#include <cstdio>
#include <climits>
using namespace TLinkJSSDK::App;
namespace Q=TLinkAppQueries;
static const std::string Requested="com.example.target";
struct Fixture {
    Code stateGate=Code::OK,frontGate=Code::OK,caller=Code::OK,stateResult=Code::OK,frontResult=Code::OK;
    Code stateSupport=Code::OK,frontSupport=Code::OK;
    State state{Requested,true,101};FrontmostSample first{FrontmostSource::RootSpringBoard,true,Requested},last=first;
    unsigned stateCalls=0,frontCalls=0,otherCalls=0;uint64_t clockMs=100;
    std::function<void()> onState,onFront;
    ProviderPtr provider;
    void install(){
        Endpoint endpoint;endpoint.platform=Platform::Rootfull;
        endpoint.authorizeState=[this]{return stateGate;};endpoint.authorizeFrontmost=[this]{return frontGate;};
        endpoint.frontmostSupport=[this]{return frontSupport;};
        endpoint.support=[this](TLinkJSSDK::Operation operation){assert(operation==TLinkJSSDK::Operation::AppState);return stateSupport;};
        endpoint.state=[this](const std::string &bid,State &out,const std::function<bool()> &stop){
            assert(bid==Requested&&!stop());++stateCalls;if(onState)onState();if(stop())return Code::Cancelled;
            if(stateResult==Code::OK)out=state;
            return stateResult;
        };
        endpoint.frontmost=[this](FrontmostSample &out,const std::function<bool()> &stop){
            assert(!stop());++frontCalls;if(onFront)onFront();if(stop())return Code::Cancelled;
            if(frontResult==Code::OK)out=(frontCalls%2)?first:last;
            return frontResult;
        };
        endpoint.running=[this](Q::RunningObservation &,const std::function<bool()> &){++otherCalls;};
        endpoint.info=[this](const std::string &,Info &,const std::function<bool()> &){++otherCalls;return Code::BackendUnavailable;};
        installEndpoint(std::move(endpoint));provider=std::make_shared<Provider>(endpointSnapshot());
    }
    Fixture(){install();}
    WaitAppResult run(WaitAppMode mode,const std::string &bid=Requested){
        stateCalls=frontCalls=otherCalls=0;clockMs=100;
        Q::BindingAdmission binding;
        const auto r=observeWaitAppUnderBinding(*provider,bid,mode,[this]{return caller;},binding,[this]{return clockMs;});
        assert(!otherCalls);return r;
    }
};
static void result(const WaitAppResult &r,Code expected,bool matched=false){assert(r.code==expected&&r.matched==matched);}
static void deadlines(){
    constexpr uint64_t limit=uint64_t(INT64_MAX);
    const uint64_t n=1000000000ULL;
    assert(appWaitProbeDeadline(0,n).ceilingNs==n+500000000ULL);
    assert(appWaitProbeDeadline(1350,n).ceilingNs==1350000000ULL);
    assert(appWaitProbeDeadline(2000,n).ceilingNs==n+500000000ULL);
    assert(appWaitProbeDeadline(1000,n).code==Code::Timeout);
    assert(appWaitProbeDeadline(301000,n).code==Code::OK);
    assert(appWaitProbeDeadline(301001,n).code==Code::InvalidArgument);
    assert(appWaitProbeDeadline(limit/1000000+1,n).code==Code::InvalidArgument);
    assert(appWaitProbeDeadline(0,limit).code==Code::BackendUnavailable);
    assert(appWaitProbeDeadline(0,limit-1).ceilingNs==limit);
    // Deterministic independent comparison oracle, including near-expiry and far limits.
    uint64_t seed=0x7d9ac0563ULL;
    for(unsigned i=0;i<100000;++i){
        seed=seed*6364136223846793005ULL+1;
        uint64_t now=seed%limit;
        uint64_t deadline=0;
        switch(i%5){
            case 0:deadline=0;break;
            case 1:deadline=now/1000000;break;
            case 2:deadline=now/1000000+1+seed%300000;break;
            case 3:deadline=now/1000000+300002;break;
            default:deadline=limit/1000000+1+seed%100000;break;
        }
        const auto output=appWaitProbeDeadline(deadline,now);
        if(deadline&&deadline>limit/1000000){assert(output.code==Code::InvalidArgument);continue;}
        const uint64_t requested=deadline*1000000;
        if(deadline&&requested<=now){assert(output.code==Code::Timeout);continue;}
        if(deadline&&requested-now>300000000000ULL){assert(output.code==Code::InvalidArgument);continue;}
        uint64_t oracle=limit-now<500000000ULL?limit:now+500000000ULL;
        if(deadline&&requested<oracle)oracle=requested;
        assert(output.code==Code::OK&&output.ceilingNs==oracle);
    }
}
int main(){
    deadlines();Fixture f;
    result(f.run(WaitAppMode::Running),Code::OK,true);assert(f.stateCalls==1&&!f.frontCalls);
    f.state={Requested,false,0};result(f.run(WaitAppMode::Running),Code::OK);assert(f.stateCalls==1&&!f.frontCalls);
    f.state={"com.example.other",true,101};result(f.run(WaitAppMode::Running),Code::ContextChanged);f.state={Requested,true,101};
    f.state={Requested,false,99};result(f.run(WaitAppMode::Running),Code::BackendUnavailable);f.state={Requested,true,101};
    result(f.run(WaitAppMode::Foreground),Code::OK,true);assert(!f.stateCalls&&f.frontCalls==2);
    f.first.bundleId=f.last.bundleId="com.example.other";
    result(f.run(WaitAppMode::Foreground),Code::OK);assert(!f.stateCalls&&f.frontCalls==2);
    f.first.observed=f.last.observed=false;f.first.bundleId.clear();f.last.bundleId.clear();
    result(f.run(WaitAppMode::Foreground),Code::OK);assert(!f.stateCalls&&f.frontCalls==2);
    f.first.observed=true;f.first.bundleId=Requested;result(f.run(WaitAppMode::Foreground),Code::ContextChanged);
    f.last=f.first;f.last.bundleId="com.example.other";result(f.run(WaitAppMode::Foreground),Code::ContextChanged);f.last=f.first;
    f.last.source=FrontmostSource::TrollSBSMainDisplay;result(f.run(WaitAppMode::Foreground),Code::BackendUnavailable);f.last=f.first;
    for(const Code error:{Code::Busy,Code::Timeout,Code::Unsupported,Code::BackendUnavailable,Code::PermissionDenied,Code::LicenseRequired,Code::OwnerMismatch,Code::ContextChanged,Code::OutputLimit}){
        f.stateResult=error;result(f.run(WaitAppMode::Running),error);assert(f.stateCalls==1&&!f.frontCalls);
        f.frontResult=error;result(f.run(WaitAppMode::Foreground),error);assert(!f.stateCalls&&f.frontCalls==1);
    }
    f.stateResult=f.frontResult=Code::OK;
    f.stateGate=Code::LicenseRequired;result(f.run(WaitAppMode::Running),f.stateGate);assert(!f.stateCalls);
    result(f.run(WaitAppMode::Foreground),Code::OK,true);assert(!f.stateCalls);f.stateGate=Code::OK;
    f.frontGate=Code::PermissionDenied;result(f.run(WaitAppMode::Foreground),f.frontGate);assert(!f.frontCalls);
    result(f.run(WaitAppMode::Running),Code::OK,true);f.frontGate=Code::OK;
    f.frontSupport=Code::Unsupported;result(f.run(WaitAppMode::Foreground),Code::Unsupported);assert(!f.frontCalls);f.frontSupport=Code::OK;
    f.stateSupport=Code::Unsupported;result(f.run(WaitAppMode::Running),Code::Unsupported);assert(!f.stateCalls);f.stateSupport=Code::OK;
    f.caller=Code::Cancelled;result(f.run(WaitAppMode::Running),Code::Cancelled);assert(!f.stateCalls);f.caller=Code::OK;
    f.onState=[&]{f.caller=Code::Cancelled;};result(f.run(WaitAppMode::Running),Code::Cancelled);f.onState={};f.caller=Code::OK;
    f.onFront=[&]{f.frontGate=Code::LicenseRequired;};result(f.run(WaitAppMode::Foreground),Code::LicenseRequired);f.onFront={};f.frontGate=Code::OK;
    f.onState=[&]{f.clockMs+=500;};result(f.run(WaitAppMode::Running),Code::Timeout);f.onState={};
    f.onFront=[&]{installEndpoint(Endpoint{});};result(f.run(WaitAppMode::Foreground),Code::ContextChanged);f.onFront={};f.install();
    {Q::BindingAdmission one,two;assert(one&&two);result(f.run(WaitAppMode::Running),Code::Busy);assert(!f.stateCalls);}
    {Q::Admission one,two;assert(one&&two);result(f.run(WaitAppMode::Foreground),Code::Busy);assert(!f.frontCalls);}
    result(f.run(WaitAppMode::Running,"../bad"),Code::InvalidArgument);assert(!f.stateCalls&&!f.frontCalls);
    result(f.run(static_cast<WaitAppMode>(99)),Code::InvalidArgument);
    f.provider->close();result(f.run(WaitAppMode::Foreground),Code::Cancelled);assert(!f.frontCalls);
    assert(Q::pending()==0&&Q::bindingPending()==0);installEndpoint(Endpoint{});
    std::puts("SDK v2 wait.app core PASS: 100k absolute deadlines, separate state/foreground routing, match/miss/unknown, drift, all errors and admission/cancellation.");
}
