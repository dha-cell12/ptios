#include "../shared/jsruntime/TLinkJSAppURLCore.h"
#include <cassert>
#include <cstdio>
#include <thread>
#include <condition_variable>

namespace U=TLinkJSSDK::AppURL;
using U::Code;

static void grammar(){
    U::Plan result{"sentinel"};
    for(const auto &reference:{"http:","https:","mailto:","tel:","sms:"}){
        assert(U::parse(reference,result)==Code::OK&&result.reference==reference);
        assert(U::canonical(result)&&std::string(U::canonical(result))==reference);
    }
    for(const auto &reference:{std::string("HTTP:"),std::string("custom:"),std::string("s:"),std::string("a+.-9:"),
        std::string(32,'a')+":"}){
        assert(U::referenceSyntax(reference)&&U::parse(reference,result)==Code::Unsupported);
        assert(!U::canonical(U::Plan{reference}));
    }
    for(const auto &reference:{std::string{},std::string(":"),std::string("9tel:"),std::string("https"),
        std::string("https://example.test/path"),std::string("mailto:user@example.test"),
        std::string("tel:123"),std::string("http:?x"),std::string("http:#x"),std::string("http::"),
        std::string("https: "),std::string(" http:"),std::string("http:\n"),std::string("http\0:",6),
        std::string("\xc3\xa9:"),std::string("https%3a:"),std::string("foo_bar:"),std::string(33,'a')+":"}){
        assert(!U::referenceSyntax(reference)&&U::parse(reference,result)==Code::InvalidArgument);
    }
    assert(result.reference=="sms:"); // Refusals never publish a plan.
    assert((U::Owner{"abc-1.A_2"}.valid()));assert(!U::Owner{""}.valid());
    assert(!U::Owner{"bad/run"}.valid()&&!U::Owner{"123:1"}.valid()&&!U::Owner{std::string(97,'a')}.valid());
}
struct Fixture {
    enum Mode {Positive,Unknown,CancelAfter,TimeoutAfter,RevokeAfter,ReplaceAfter,Throw,FailedPositive} mode=Positive;
    unsigned reads=0,supportReads=0,authorizations=0;
    Code support=Code::OK,auth=Code::OK,caller=Code::OK;
    uint64_t now=1000;
    U::Endpoint endpoint(U::Platform platform=U::Platform::Rootfull){
        U::Endpoint e;e.platform=platform;
        e.support=[&]{++supportReads;return support;};
        e.authorize=[&]{++authorizations;return auth;};
        e.observe=[&](const U::Owner &owner,const U::Plan &plan,const U::Stop &current)->U::Result{
            ++reads;assert(owner.valid()&&owner.runId=="fixture-1"&&plan.reference=="https:"&&current()==Code::OK);
            switch(mode){
                case Positive:return {Code::OK,true};
                case Unknown:return {Code::OK,false};
                case CancelAfter:caller=Code::Cancelled;return {Code::OK,true};
                case TimeoutAfter:now+=U::ObservationCeilingMs;return {Code::OK,true};
                case RevokeAfter:auth=Code::LicenseRequired;return {Code::OK,true};
                case ReplaceAfter:U::installEndpoint(endpoint());return {Code::OK,true};
                case Throw:throw 1;
                case FailedPositive:return {Code::BackendUnavailable,true};
            }
            return {};
        };
        return e;
    }
    void reset(){now=1000;support=auth=caller=Code::OK;mode=Positive;}
    U::Stop stop(){return [&]{return caller;};}
    U::Clock clock(){return [&]{return now;};}
};
static U::ProviderPtr provider(){auto p=U::nativeProvider("rootfull","native","fixture-1");assert(p);return p;}
static void denied(const U::Result &result,Code expected){assert(result.code==expected&&!result.observedPositive);}
static void authorizationAndObservation(){
    Fixture f;U::installEndpoint(f.endpoint());
    const U::Plan plan{"https:"};
    assert(U::availability("rootfull","native")==Code::OK&&!f.reads);
    assert(U::availability("rootfull","helper")==Code::Unsupported&&!U::nativeProvider("rootfull","helper","fixture-1"));
    assert(U::availability("trollstore","native")==Code::Unsupported&&!U::nativeProvider("trollstore","native","fixture-1"));
    auto p=provider();assert(p->ownerValid()&&U::availability(p)==Code::OK&&!f.reads);
    denied(p->invoke({"https://host.test"},f.stop(),f.clock()),Code::InvalidArgument);
    denied(p->invoke({"HTTP:"},f.stop(),f.clock()),Code::Unsupported);
    f.support=Code::Unsupported;denied(p->invoke(plan,f.stop(),f.clock()),Code::Unsupported);f.support=Code::OK;
    f.auth=Code::LicenseRequired;denied(p->invoke(plan,f.stop(),f.clock()),Code::LicenseRequired);f.auth=Code::OK;
    f.caller=Code::Cancelled;denied(p->invoke(plan,f.stop(),f.clock()),Code::Cancelled);f.caller=Code::OK;
    f.now=UINT64_MAX-U::ObservationCeilingMs+1;
    denied(p->invoke(plan,f.stop(),f.clock()),Code::BackendUnavailable);f.now=1000;
    auto invalid=U::nativeProvider("rootfull","native","bad/run");
    assert(invalid&&!invalid->ownerValid());denied(invalid->invoke(plan,f.stop(),f.clock()),Code::OwnerMismatch);
    assert(!f.reads);
    unsigned prior=f.reads;
    auto r=p->invoke(plan,f.stop(),f.clock());assert(r.code==Code::OK&&r.observedPositive&&f.reads==prior+1);
    assert(p->publication(f.stop())==Code::OK&&f.reads==prior+1); // No second observation.
    prior=f.reads;f.mode=Fixture::Unknown;
    r=p->invoke(plan,f.stop(),f.clock());assert(r.code==Code::OK&&!r.observedPositive&&f.reads==prior+1);
    assert(p->publication(f.stop())==Code::OK&&f.reads==prior+1);
    f.auth=Code::LicenseRequired;assert(p->publication(f.stop())==Code::LicenseRequired&&f.reads==prior+1);f.auth=Code::OK;
    f.caller=Code::Cancelled;assert(p->publication(f.stop())==Code::Cancelled&&f.reads==prior+1);f.caller=Code::OK;
    p->close();denied(p->invoke(plan,f.stop(),f.clock()),Code::Cancelled);assert(p->publication(f.stop())==Code::Cancelled);
    for(auto mode:{Fixture::CancelAfter,Fixture::TimeoutAfter,Fixture::RevokeAfter,Fixture::ReplaceAfter,Fixture::Throw,Fixture::FailedPositive}){
        f.reset();f.mode=mode;U::installEndpoint(f.endpoint());auto one=provider();prior=f.reads;
        r=one->invoke(plan,f.stop(),f.clock());
        const Code code=mode==Fixture::CancelAfter?Code::Cancelled:mode==Fixture::TimeoutAfter?Code::Timeout:
            mode==Fixture::RevokeAfter?Code::LicenseRequired:mode==Fixture::ReplaceAfter?Code::ContextChanged:Code::BackendUnavailable;
        denied(r,code);assert(f.reads==prior+1);
    }
    f.reset();U::installEndpoint(f.endpoint());auto closing=provider();
    unsigned publicationChecks=0;
    assert(closing->publication([&]{if(++publicationChecks==2)closing->close();return Code::OK;})==Code::Cancelled);
    auto replacing=provider();publicationChecks=0;
    assert(replacing->publication([&]{if(++publicationChecks==2)U::installEndpoint(f.endpoint());return Code::OK;})==Code::ContextChanged);
    f.reset();U::installEndpoint(f.endpoint());auto stale=provider();prior=f.reads;
    U::installEndpoint(f.endpoint());denied(stale->invoke(plan,f.stop(),f.clock()),Code::ContextChanged);
    assert(stale->publication(f.stop())==Code::ContextChanged&&f.reads==prior);
    U::installEndpoint(f.endpoint(U::Platform::TrollStore));
    assert(U::availability("trollstore","native")==Code::Unsupported&&U::availability("rootfull","native")==Code::Unsupported);
    assert(!U::nativeProvider("rootfull","native","fixture-1"));
}
static void serializedOwner(){
    std::mutex mutex;std::condition_variable changed;bool entered=false,released=false;
    const U::Stop allowed=[] {return Code::OK;};
    U::Endpoint endpoint;endpoint.platform=U::Platform::Rootfull;endpoint.support=allowed;endpoint.authorize=allowed;
    endpoint.observe=[&](const U::Owner &,const U::Plan &,const U::Stop &check)->U::Result{
        std::unique_lock<std::mutex> lock(mutex);entered=true;changed.notify_all();
        changed.wait(lock,[&]{return released;});
        const auto code=check();return {code,code==Code::OK};
    };
    U::installEndpoint(std::move(endpoint));auto p=provider();U::Result result;
    const U::Plan plan{"https:"};const U::Clock clock=[] {return uint64_t(1000);};
    std::thread worker([&]{result=p->invoke(plan,allowed,clock);});
    {
        std::unique_lock<std::mutex> lock(mutex);assert(changed.wait_for(lock,std::chrono::seconds(3),[&]{return entered;}));
    }
    denied(p->invoke(plan,allowed,clock),Code::Busy);
    p->close();
    {
        std::lock_guard<std::mutex> lock(mutex);released=true;changed.notify_all();
    }
    worker.join();denied(result,Code::Cancelled);
}
int main(){
    grammar();authorizationAndObservation();serializedOwner();
    puts("SDK v2 AppURL core PASS: exact scheme grammar/allowlist, Root owner/authority, positive-only observation, final rejoin, no retries and no helper/TS.");
}
