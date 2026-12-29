#include "../shared/jsruntime/TLinkJSModalCore.h"
#include <cassert>
#include <cstdio>
#include <thread>
namespace M=TLinkJSSDK::Modal;
using namespace M;
extern bool otherModalEndpointIs(Kind,const EndpointPtr &);
static Plan alert(){Plan p;p.text="PTIOS fixed header";return p;}
static Plan dialog(){auto p=alert();p.kind=Kind::Dialog;p.choices={"One","Two"};return p;}
static void validation(){
    auto a=alert(),d=dialog();assert(M::valid(a)&&M::valid(d)&&a.timeoutMs==10000);
    for(uint32_t n:{0u,999u,30001u,UINT32_MAX}){auto p=a;p.timeoutMs=n;assert(!M::valid(p));}
    for(uint32_t n:{1000u,30000u}){auto p=d;p.timeoutMs=n;assert(M::valid(p));}
    auto p=a;p.choices={"Extra"};assert(!M::valid(p));
    p=d;p.kind=static_cast<Kind>(2);assert(!M::valid(p));
    p=d;p.choices.clear();assert(!M::valid(p));
    p=d;p.choices.push_back("Three");assert(!M::valid(p));
    p=d;p.choices[1]=p.choices[0];assert(!M::valid(p));
    p=d;p.choices[0]="Cancel";assert(M::valid(p)); // Native adds an ordinal.
    for(const auto &bad:{std::string(""),std::string("a\0b",3),std::string("\n"),std::string("\xc2\x80"),
        std::string("\xd8\x9c"),std::string("\xe2\x80\x8e"),std::string("\xe2\x80\x8f"),
        std::string("\xe2\x80\xae"),std::string("\xe2\x81\xa6"),std::string("\xe2\x81\xa9"),
        std::string("\xed\xa0\x80"),std::string("\xf4\x90\x80\x80"),std::string("\xf0\x90")}) {
        p=a;p.text=bad;assert(!M::valid(p));
        p=d;p.choices[0]=bad;assert(!M::valid(p));
    }
    p=a;p.text=std::string(128,'a');assert(M::valid(p));p.text+='a';assert(!M::valid(p));
    p=d;p.choices[1].clear();for(unsigned i=0;i<32;++i)p.choices[1]+="\xf0\x9f\x8c\x9f";
    assert(p.choices[1].size()==128&&M::valid(p));p.choices[1]+='a';assert(!M::valid(p));
    assert(validDecision(a,{Code::OK,true,Decision::Confirmed,0,true}));
    assert(!validDecision(d,{Code::OK,true,Decision::Confirmed,0,true}));
    assert(!validDecision(a,{Code::OK,true,Decision::Selected,0,true}));
    assert(validDecision(d,{Code::OK,true,Decision::Selected,1,true}));
    assert(!validDecision(d,{Code::OK,true,Decision::Selected,2,true}));
    assert(!validDecision(d,{Code::OK,true,Decision::Cancelled,2,true}));
    static_assert(MaxChoices==2&&PresentationContractVersion==2,"CF ordinary-button contract");
    // Exact CF unit conversion, including subsecond create=invalid (zero
    // would disable expiry) and positive integer millisecond receive bounds.
    for(uint64_t ns=0;ns<31000000000ULL;ns+=999983){
        const auto ttl=serviceTTLSeconds(ns),poll=serviceReceiveMs(ns);
        assert(ttl==std::min<uint64_t>(ns/1000000000ULL,30));
        assert(poll==std::min<uint64_t>(ns/1000000ULL,50));
        assert(uint64_t(ttl)*1000000000ULL<=ns&&uint64_t(poll)*1000000ULL<=ns);
    }
    assert(serviceTTLSeconds(999999999)==0&&serviceTTLSeconds(1000000000)==1&&
        serviceTTLSeconds(17999999999ULL)==17&&serviceTTLSeconds(UINT64_MAX)==30);
    assert(serviceReceiveMs(999999)==0&&serviceReceiveMs(1000000)==1&&serviceReceiveMs(UINT64_MAX)==50);
    for(Kind kind:{Kind::Alert,Kind::Dialog}){
        const size_t n=kind==Kind::Alert?0:2;
        auto expired=serviceReceipt(kind,n,3,Code::OK);
        assert(expired.code==Code::Timeout&&expired.accepted&&expired.closed&&expired.decision==Decision::None);
        for(uint64_t flags:{0ULL,1ULL,2ULL,3ULL,256ULL}){
            for(Code local:{Code::Cancelled,Code::Timeout,Code::LicenseRequired,Code::ContextChanged,Code::OutputLimit}){
                auto stopped=serviceReceipt(kind,n,flags,local);
                assert(stopped.code==local&&stopped.accepted&&stopped.closed&&stopped.decision==Decision::None);
            }
        }
        const auto malformed=serviceReceipt(kind,n,256,Code::OK);
        assert(malformed.code==Code::OutcomeUncertain&&malformed.accepted&&malformed.closed&&malformed.decision==Decision::None);
    }
    for(Kind kind:{Kind::Alert,Kind::Dialog,static_cast<Kind>(99)}){
        for(size_t n=0;n<=4;++n){
            for(uint64_t flags:{uint64_t(0),uint64_t(1),uint64_t(2),uint64_t(3),uint64_t(4),uint64_t(256),uint64_t(UINT64_MAX)}){
                Decision decision=Decision::None;uint32_t index=99;
                const bool validAlert=kind==Kind::Alert&&n==0&&flags<=1;
                const bool validDialog=kind==Kind::Dialog&&n>=1&&n<=2&&flags<=n;
                const bool ok=decodeServiceButton(kind,n,flags,decision,index);
                assert(ok==(validAlert||validDialog));
                if(!ok){assert(decision==Decision::None&&index==99);continue;}
                if(validAlert)assert(decision==(flags==0?Decision::Confirmed:Decision::Cancelled)&&index==0);
                else if(flags==n)assert(decision==Decision::Cancelled&&index==0);
                else assert(decision==Decision::Selected&&index==flags);
            }
        }
    }
}
struct Fixture {
    uint64_t now=1000;Code caller=Code::OK,alertAuth=Code::OK,dialogAuth=Code::OK;
    unsigned calls=0;Owner owner;Plan plan;Stop saved;
    enum Mode{Normal,CancelChoice,Busy,BeforeStop,AfterStop,TimeBefore,TimeAfter,AfterUnclosed,WrongDecision,Malformed,
        RevokeAfter,ReplaceAfter,Throw,KeepStop,Unknown,NaturalExpiry,ClosedUnknown,PendingUnknown,Quarantined} mode=Normal;
    Endpoint endpoint(Kind kind){
        Endpoint value;value.platform=Platform::Rootfull;
        value.support=[] {return Code::OK;};
        value.authorize=[&,kind]{return kind==Kind::Alert?alertAuth:dialogAuth;};
        value.present=[&,kind](const Owner &own,const Plan &p,const Stop &check)->Response{
            assert(check()==Code::OK&&own.valid()&&M::valid(p)&&p.kind==kind);
            ++calls;owner=own;plan=p;
            switch(mode){
                case Normal:return {Code::OK,true,p.kind==Kind::Alert?Decision::Confirmed:Decision::Selected,0,true};
                case CancelChoice:return {Code::OK,true,Decision::Cancelled,0,true};
                case Busy:return {Code::Busy};
                case BeforeStop:caller=Code::Cancelled;assert(check()==Code::Cancelled);return {Code::Cancelled};
                case AfterStop:caller=Code::Cancelled;assert(check()==Code::Cancelled);return {Code::Cancelled,true,Decision::None,0,true};
                case TimeBefore:now+=p.timeoutMs;assert(check()==Code::Timeout);return {Code::Timeout};
                case TimeAfter:now+=p.timeoutMs;assert(check()==Code::Timeout);return {Code::Timeout,true,Decision::None,0,true};
                case AfterUnclosed:caller=Code::Cancelled;return {Code::Cancelled,true};
                case WrongDecision:return {Code::OK,true,Decision::Selected,99,true};
                case Malformed:return {Code::OK,false};
                case RevokeAfter:alertAuth=Code::LicenseRequired;dialogAuth=Code::LicenseRequired;return {Code::OK,true,Decision::Cancelled,0,true};
                case ReplaceAfter:M::installEndpoint(kind,endpoint(kind));return {Code::OK,true,Decision::Cancelled,0,true};
                case Throw:throw 7;
                case KeepStop:saved=check;return {Code::Busy};
                case Unknown:return {Code::OutcomeUncertain,false};
                case NaturalExpiry:case ClosedUnknown:{
                    auto response=serviceReceipt(p.kind,p.choices.size(),mode==NaturalExpiry?3:256,Code::OK);
                    response.transport.retirement=Retirement::Receipt;response.transport.serviceTTLSeconds=9;
                    response.transport.createReturned=true;response.transport.receiveReturned=true;
                    response.transport.responseFlagClass=mode==NaturalExpiry?3:4;
                    return response;
                }
                case PendingUnknown:case Quarantined:{
                    Response response{Code::OutcomeUncertain,true};
                    response.transport.retirement=mode==PendingUnknown?Retirement::Pending:Retirement::Quarantined;
                    if(mode==Quarantined)response.transport.serviceTTLSeconds=9;
                    return response;
                }
            }
            return {Code::BackendUnavailable};
        };
        return value;
    }
    void reset(){now=1000;alertAuth=dialogAuth=caller=Code::OK;mode=Normal;}
    Stop stop(){return [&]{return caller;};}
    Clock clock(){return [&]{return now;};}
    void install(){M::installEndpoint(Kind::Alert,endpoint(Kind::Alert));M::installEndpoint(Kind::Dialog,endpoint(Kind::Dialog));}
};
int main(){
    validation();Fixture f;f.install();
    assert(otherModalEndpointIs(Kind::Alert,endpointSnapshot(Kind::Alert))&&otherModalEndpointIs(Kind::Dialog,endpointSnapshot(Kind::Dialog)));
    assert(M::availability(Kind::Alert,"rootfull","native")==Code::OK);
    assert(M::availability(Kind::Dialog,"rootfull","helper")==Code::Unsupported);
    assert(M::availability(Kind::Alert,"trollstore","native")==Code::Unsupported);
    assert(!M::nativeProvider("rootfull","helper","run")&&!M::nativeProvider("trollstore","native","run"));
    const auto a=alert(),d=dialog();
    auto run=[] {auto r=M::nativeProvider("rootfull","native","modal-run");assert(r);return r;};
    auto p=run();auto bad=d;bad.choices.clear();
    assert(p->invoke(bad,f.stop(),f.clock()).code==Code::InvalidArgument&&f.calls==0);
    f.dialogAuth=Code::LicenseRequired;
    assert(p->invoke(d,f.stop(),f.clock()).code==Code::LicenseRequired&&f.calls==0);
    auto response=p->invoke(a,f.stop(),f.clock());
    assert(response.code==Code::OK&&response.accepted&&response.closed&&response.decision==Decision::Confirmed&&f.owner.runId=="modal-run"&&f.owner.sequence==1&&f.calls==1);
    f.dialogAuth=Code::OK;f.mode=Fixture::CancelChoice;
    response=p->invoke(d,f.stop(),f.clock());
    assert(response.code==Code::OK&&response.decision==Decision::Cancelled&&f.owner.sequence==2);
    f.reset();
    for(unsigned i=3;i<=MaxAttempts;++i){
        response=p->invoke(i%2?a:d,f.stop(),f.clock());
        assert(response.code==Code::OK&&f.owner.sequence==i);
    }
    assert(p->invoke(a,f.stop(),f.clock()).code==Code::OutputLimit&&f.calls==MaxAttempts);
    p->close();assert(p->invoke(a,f.stop(),f.clock()).code==Code::Cancelled);
    for(auto mode:{Fixture::Busy,Fixture::BeforeStop,Fixture::AfterStop,Fixture::TimeBefore,Fixture::TimeAfter,
        Fixture::AfterUnclosed,Fixture::WrongDecision,Fixture::Malformed,Fixture::RevokeAfter,Fixture::ReplaceAfter,Fixture::Throw,Fixture::Unknown,
        Fixture::NaturalExpiry,Fixture::ClosedUnknown,Fixture::PendingUnknown,Fixture::Quarantined}){
        f.reset();f.mode=mode;auto current=run();const unsigned prior=f.calls;
        response=current->invoke(d,f.stop(),f.clock());assert(f.calls==prior+1);
        assert(response.decision==Decision::None);
        if(mode==Fixture::Busy)assert(response.code==Code::Busy&&!response.accepted);
        else if(mode==Fixture::BeforeStop)assert(response.code==Code::Cancelled&&!response.accepted);
        else if(mode==Fixture::AfterStop)assert(response.code==Code::Cancelled&&response.accepted&&response.closed);
        else if(mode==Fixture::TimeBefore)assert(response.code==Code::Timeout&&!response.accepted);
        else if(mode==Fixture::TimeAfter)assert(response.code==Code::Timeout&&response.accepted&&response.closed);
        else if(mode==Fixture::NaturalExpiry)assert(response.code==Code::Timeout&&response.accepted&&response.closed&&
            response.transport.retirement==Retirement::Receipt&&response.transport.responseFlagClass==3&&transportConsistent(response));
        else if(mode==Fixture::ClosedUnknown)assert(response.code==Code::OutcomeUncertain&&response.accepted&&response.closed&&
            response.transport.retirement==Retirement::Receipt&&response.transport.responseFlagClass==4&&transportConsistent(response));
        else if(mode==Fixture::PendingUnknown||mode==Fixture::Quarantined)assert(response.code==Code::OutcomeUncertain&&response.accepted&&!response.closed&&
            response.transport.retirement==(mode==Fixture::PendingUnknown?Retirement::Pending:Retirement::Quarantined)&&transportConsistent(response));
        else assert(response.code==Code::OutcomeUncertain&&response.accepted);
    }
    f.reset();auto stale=run();M::installEndpoint(Kind::Alert,f.endpoint(Kind::Alert));const unsigned prior=f.calls;
    assert(stale->invoke(a,f.stop(),f.clock()).code==Code::ContextChanged&&f.calls==prior);
    assert(stale->invoke(d,f.stop(),f.clock()).code==Code::OK&&f.calls==prior+1);
    auto invalid=M::nativeProvider("rootfull","native","bad/run");
    assert(invalid->invoke(a,f.stop(),f.clock()).code==Code::OwnerMismatch&&f.calls==prior+1);
    auto overflow=run();f.now=UINT64_MAX-a.timeoutMs+1;
    assert(overflow->invoke(a,f.stop(),f.clock()).code==Code::BackendUnavailable&&f.calls==prior+1);
    f.reset();f.mode=Fixture::KeepStop;auto retained=run();
    assert(retained->invoke(a,f.stop(),f.clock()).code==Code::Busy&&f.saved);
    retained->close();retained.reset();assert(f.saved()==Code::Cancelled);f.saved={};
    // Cross-kind same-run admission cannot overlap a modal waiting for user.
    std::atomic<bool> entered{false},unblock{false};Endpoint endpoint;endpoint.platform=Platform::Rootfull;
    endpoint.support=[] {return Code::OK;};endpoint.authorize=[] {return Code::OK;};
    endpoint.present=[&](const Owner &,const Plan &,const Stop &check)->Response{
        entered.store(true,std::memory_order_release);
        while(!unblock.load(std::memory_order_acquire)){
            if(check()!=Code::OK)return {check()};
            std::this_thread::yield();
        }
        return {Code::OK,true,Decision::Confirmed,0,true};
    };
    M::installEndpoint(Kind::Alert,std::move(endpoint));auto concurrent=run();Response first;
    std::thread worker([&]{first=concurrent->invoke(a,[]{return Code::OK;});});
    const auto deadline=TLinkJSSDK::Feedback::nowMs()+1000;
    while(!entered.load(std::memory_order_acquire)&&TLinkJSSDK::Feedback::nowMs()<deadline)std::this_thread::yield();
    assert(entered.load(std::memory_order_acquire)&&concurrent->invoke(d,[]{return Code::OK;}).code==Code::Busy);
    unblock.store(true,std::memory_order_release);worker.join();assert(first.code==Code::OK&&first.closed);
    puts("SDK v2 modal core PASS: strict text/choice limits, split authority, shared owner quota, live endpoint, stop/timeout cleanup, closed user decision, faults, no retry.");
}
