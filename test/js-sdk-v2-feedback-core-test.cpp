#include "../shared/jsruntime/TLinkJSFeedbackCore.h"
#include <cassert>
#include <cstdio>
#include <limits>
#include <thread>
#include <atomic>
using namespace TLinkJSSDK::Feedback;
extern bool otherFeedbackEndpointIs(const EndpointPtr &endpoint);
struct Fixture {
    uint64_t now=100;Code authorization=Code::OK,caller=Code::OK,supported=Code::OK;
    unsigned enqueues=0,supportChecks=0,authChecks=0;Owner lastOwner;Plan lastPlan;Stop savedStop;
    enum Mode {Success,Busy,CancelBefore,CancelAfter,ExpireBefore,ExpireAfter,RevokeAfter,ThrowAfter,Malformed,Uncertain,ReplaceAfter,SaveStop} mode=Success;
    Endpoint endpoint(){
        Endpoint value;value.platform=Platform::Rootfull;
        value.support=[&]{++supportChecks;return supported;};
        value.authorize=[&]{++authChecks;return authorization;};
        value.enqueue=[&](const Owner &owner,const Plan &plan,const Stop &check)->DispatchResult{
            assert(owner.valid()&&valid(plan)&&check()==Code::OK);
            ++enqueues;lastOwner=owner;lastPlan=plan;
            switch(mode){
                case Success:return {Code::OK,true};
                case Busy:return {Code::Busy,false};
                case CancelBefore:caller=Code::Cancelled;assert(check()==Code::Cancelled);return {Code::Cancelled,false};
                case CancelAfter:caller=Code::Cancelled;return {Code::OK,true};
                case ExpireBefore:now+=DispatchCeilingMs;assert(check()==Code::Timeout);return {Code::Timeout,false};
                case ExpireAfter:now+=DispatchCeilingMs;return {Code::OK,true};
                case RevokeAfter:authorization=Code::LicenseRequired;return {Code::OK,true};
                case ThrowAfter:throw 1;
                case Malformed:return {Code::OK,false};
                case Uncertain:return {Code::OutcomeUncertain,true};
                case ReplaceAfter:installEndpoint(endpoint());return {Code::OK,true};
                case SaveStop:savedStop=check;return {Code::Busy,false};
            }
            return {Code::BackendUnavailable,false};
        };
        return value;
    }
    void reset(){caller=Code::OK;authorization=Code::OK;supported=Code::OK;mode=Success;now=100;}
    Stop stop(){return [&]{return caller;};}
    Clock clock(){return [&]{return now;};}
};
static void validation(){
    Plan base;base.text="PTIOS Toast";assert(valid(base));
    Plan p=base;p.text="";assert(!valid(p));
    p=base;p.text=std::string(128,'x');assert(valid(p));p.text.push_back('x');assert(!valid(p));
    p=base;p.text.clear();for(unsigned i=0;i<128;++i)p.text+="\xf0\x9f\x8c\x9f";
    assert(p.text.size()==512&&valid(p));p.text+="\xf0\x9f\x8c\x9f";assert(!valid(p));
    for(const auto &bad:{std::string("a\0b",3),std::string("\n"),std::string("\x7f"),std::string("\xc2\x80"),std::string("\xc0\xaf"),
        std::string("\xe0\x80\x80"),std::string("\xed\xa0\x80"),std::string("\xf4\x90\x80\x80"),std::string("\xe2\x82"),std::string("\x80")}) {
        p=base;p.text=bad;assert(!valid(p));
    }
    p=base;p.text="\xc4\x90i\xe1\xbb\x81u";assert(valid(p));
    for(uint32_t duration:{0u,249u,5001u,UINT32_MAX}){p=base;p.durationMs=duration;assert(!valid(p));}
    for(uint32_t font:{1u,11u,33u,UINT32_MAX}){p=base;p.fontSize=font;assert(!valid(p));}
    p=base;p.durationMs=250;p.fontSize=12;p.style=Style::Warning;p.placement=Placement::Bottom;assert(valid(p));
    p.durationMs=5000;p.fontSize=32;assert(valid(p));p.style=static_cast<Style>(99);assert(!valid(p));
    p=base;p.placement=static_cast<Placement>(99);assert(!valid(p));
    assert(validRun("A-9_.test")&&!validRun("")&&!validRun("a/b")&&!validRun(std::string(97,'a')));
    Owner owner{"run",1};assert(owner.valid());owner.sequence=0;assert(!owner.valid());owner.sequence=9;assert(!owner.valid());
}
int main(){
    validation();Fixture f;installEndpoint(f.endpoint());assert(otherFeedbackEndpointIs(endpointSnapshot()));
    assert(availability("rootfull","native")==Code::OK&&f.enqueues==0);
    assert(availability("rootfull","helper")==Code::Unsupported&&availability("trollstore","native")==Code::Unsupported);
    assert(!nativeProvider("rootfull","helper","run")&&!nativeProvider("trollstore","native","run"));
    Plan plan;plan.text="PTIOS";
    auto run=[&]{auto p=nativeProvider("rootfull","native","run-A");assert(p);return p;};
    auto p=run();Plan bad=plan;bad.durationMs=0;
    assert(p->invoke(bad,f.stop(),f.clock()).code==Code::InvalidArgument&&f.enqueues==0);
    f.authorization=Code::LicenseRequired;assert(p->invoke(plan,f.stop(),f.clock()).code==Code::LicenseRequired&&f.enqueues==0);
    f.authorization=Code::OK;f.caller=Code::Cancelled;assert(p->invoke(plan,f.stop(),f.clock()).code==Code::Cancelled&&f.enqueues==0);
    f.caller=Code::OK;auto r=p->invoke(plan,f.stop(),f.clock());assert(r.code==Code::OK&&r.accepted&&f.enqueues==1&&f.lastOwner.sequence==1&&f.lastOwner.runId=="run-A"&&f.lastPlan.text==plan.text);
    for(unsigned i=2;i<=MaxAttempts;++i){r=p->invoke(plan,f.stop(),f.clock());assert(r.code==Code::OK&&f.lastOwner.sequence==i);}
    assert(p->invoke(plan,f.stop(),f.clock()).code==Code::OutputLimit&&f.enqueues==MaxAttempts);
    p->close();assert(p->invoke(plan,f.stop(),f.clock()).code==Code::Cancelled);
    for(const auto mode:{Fixture::Busy,Fixture::CancelBefore,Fixture::ExpireBefore,Fixture::CancelAfter,Fixture::ExpireAfter,
        Fixture::RevokeAfter,Fixture::ThrowAfter,Fixture::Malformed,Fixture::Uncertain,Fixture::ReplaceAfter}){
        f.reset();f.mode=mode;auto fresh=run();const unsigned prior=f.enqueues;
        r=fresh->invoke(plan,f.stop(),f.clock());assert(f.enqueues==prior+1);
        if(mode==Fixture::Busy)assert(r.code==Code::Busy&&!r.accepted);
        else if(mode==Fixture::CancelBefore)assert(r.code==Code::Cancelled&&!r.accepted);
        else if(mode==Fixture::ExpireBefore)assert(r.code==Code::Timeout&&!r.accepted);
        else assert(r.code==Code::OutcomeUncertain&&r.accepted);
    }
    f.reset();auto stale=run();installEndpoint(f.endpoint());const unsigned before=f.enqueues;
    assert(stale->invoke(plan,f.stop(),f.clock()).code==Code::ContextChanged&&f.enqueues==before);
    auto invalid=nativeProvider("rootfull","native","bad/run");assert(invalid->invoke(plan,f.stop(),f.clock()).code==Code::OwnerMismatch&&f.enqueues==before);
    auto overflow=run();f.now=UINT64_MAX-DispatchCeilingMs+1;
    assert(overflow->invoke(plan,f.stop(),f.clock()).code==Code::BackendUnavailable&&f.enqueues==before);
    f.reset();f.mode=Fixture::SaveStop;auto late=run();r=late->invoke(plan,f.stop(),f.clock());assert(r.code==Code::Busy&&!r.accepted&&f.savedStop);
    late->close();late.reset();assert(f.savedStop()==Code::Cancelled);f.savedStop={};
    // A different invocation cannot create a second queue entry while this run is waiting.
    std::atomic<bool> entered{false},unblock{false};Endpoint endpoint;endpoint.platform=Platform::Rootfull;
    endpoint.support=[] {return Code::OK;};endpoint.authorize=[] {return Code::OK;};
    endpoint.enqueue=[&](const Owner &,const Plan &,const Stop &check){
        entered.store(true,std::memory_order_release);
        while(!unblock.load(std::memory_order_acquire)){if(check()!=Code::OK)return DispatchResult{check(),false};std::this_thread::yield();}
        return DispatchResult{Code::OK,true};
    };
    installEndpoint(std::move(endpoint));auto concurrent=run();DispatchResult first;
    std::thread worker([&]{first=concurrent->invoke(plan,[]{return Code::OK;});});
    const auto deadline=nowMs()+1000;while(!entered.load(std::memory_order_acquire)&&nowMs()<deadline)std::this_thread::yield();
    assert(entered.load(std::memory_order_acquire));assert(concurrent->invoke(plan,[]{return Code::OK;}).code==Code::Busy);
    unblock.store(true,std::memory_order_release);worker.join();assert(first.code==Code::OK&&first.accepted);
    puts("SDK v2 Toast core PASS: bounded UTF-8/owner/quota, endpoint/profile, pre-commit stop, deadline/revocation, uncertain commit, retained stop, no retries, per-run queue admission.");
}

