#include "../shared/jsruntime/TLinkJSAXProbeCore.h"
#include <cassert>
#include <cstdio>
#include <thread>
#include "../shared/TLinkAXExistingReadLane.h"
#include "../shared/TLinkNativeBudget.h"
#include "../shared/TLinkAXSnapshotOutput.h"

namespace X=TLinkJSSDK::AXProbe;
using X::Code;
int main(){
    const std::string target="com.apple.calculator";
    X::Identity before{42,123,10},after=before;
    Code stopped=Code::OK,contextCode=Code::OK,authorityCode=Code::OK;
    int contexts=0,requests=0,authorityCalls=0;
    X::Read read=X::Read::Observed;
    auto stop=[&]{return stopped;};
    auto authority=[&]{++authorityCalls;return authorityCode;};
    auto invoke=[&](const std::string &id,const X::Context &observe,const X::Request &readRoot){
        X::Guard guard(stop,authority);return X::probe(id,guard,observe,readRoot);
    };
    auto context=[&](const std::string &id,X::Identity &value,const TLinkJSSDK::App::Stop &poll){
        const auto n=authorityCalls;
        for(int i=0;i<800;++i)assert(poll()==Code::OK);
        assert(authorityCalls==n);
        assert(id==target);value=++contexts==1?before:after;return contextCode;
    };
    auto request=[&](const X::Identity &id,const TLinkJSSDK::App::Stop &checkpoint){
        assert(X::equal(id,before));++requests;
        const auto n=authorityCalls;assert(checkpoint()==Code::OK&&authorityCalls==n+1);
        return read;
    };
    auto run=[&]{contexts=requests=authorityCalls=0;return invoke(target,context,request);};
    for(auto status:{X::Read::NotLoaded,X::Read::MissingSymbols,X::Read::Busy,X::Read::LegacyPrepared,X::Read::RootUnavailable,X::Read::Rejected,X::Read::InvalidReply,X::Read::Observed}){
        read=status;auto result=run();assert(result.code==Code::OK&&result.read==status&&contexts==2&&requests==1&&authorityCalls==5&&result.phase==X::Phase::Publish);
    }
    assert(X::supportedTarget("com.apple.mobiletimer"));assert(!X::supportedTarget("com.apple.springboard"));
    contexts=requests=0;
    assert(invoke("com.apple.Preferences",context,request).code==Code::InvalidArgument&&contexts==0&&requests==0);
    for(Code denied:{Code::PermissionDenied,Code::Cancelled,Code::Timeout,Code::LicenseRequired,Code::ContextChanged}){
        stopped=denied;assert(run().code==denied&&contexts==0&&requests==0);
        stopped=Code::OK;contextCode=denied;assert(run().code==denied&&contexts==1&&requests==0);
        contextCode=Code::OK;authorityCode=denied;
        assert(run().code==denied&&contexts==0&&requests==0);
        authorityCode=Code::OK;
    }
    contextCode=Code::OK;
    after={42,124,10};assert(run().code==Code::ContextChanged&&contexts==2&&requests==1);
    after={43,123,10};assert(run().code==Code::ContextChanged);
    after=before;before.microseconds=1000000;assert(run().code==Code::BackendUnavailable&&requests==0);
    before=after;
    auto late=[&](const X::Identity &,const TLinkJSSDK::App::Stop &){++requests;stopped=Code::Cancelled;return X::Read::Observed;};
    contexts=requests=0;assert(invoke(target,context,late).code==Code::Cancelled&&requests==1&&contexts==1);
    stopped=Code::OK;contexts=requests=0;
    auto changed=[&](const X::Identity &,const TLinkJSSDK::App::Stop &){++requests;contextCode=Code::ContextChanged;return X::Read::Observed;};
    assert(invoke(target,context,changed).code==Code::ContextChanged&&requests==1&&contexts==2);
    // Model the device's nested AppState budget: old full authority
    // discovery at every stop would spend >500ms before completing.
    contextCode=Code::OK;
    unsigned simulated=0,checks=0,ownProviderStops=0;
    X::Guard paced([&]{return Code::OK;},[&]{++checks;simulated+=2;return Code::OK;});
    const X::Context expensive=[&](const std::string &,X::Identity &id,const TLinkJSSDK::App::Stop &poll){
        const auto start=simulated;
        for(int i=0;i<800;++i){
            ++ownProviderStops;
            if(poll()!=Code::OK)return Code::Cancelled;
            if(simulated-start>=500)return Code::Timeout;
        }
        simulated+=69;id=before;return Code::OK;
    };
    const X::Request onlyRead=[&](const X::Identity &,const TLinkJSSDK::App::Stop &check){
        assert(check()==Code::OK);return X::Read::Observed;
    };
    assert(X::probe(target,paced,expensive,onlyRead).code==Code::OK);
    assert(checks==5&&ownProviderStops==1600&&simulated==148);
    // Every full-authority boundary and a transient denial inside root
    // preparation must prevent publication, not be lost on a later allow.
    for(int denyAt=1;denyAt<=5;++denyAt){
        int calls=0,readCalls=0;
        X::Guard revoked([]{return Code::OK;},[&]{return ++calls==denyAt?Code::PermissionDenied:Code::OK;});
        const X::Request attempt=[&](const X::Identity &,const TLinkJSSDK::App::Stop &check){
            ++readCalls;return check()==Code::OK?X::Read::Observed:X::Read::InvalidReply;
        };
        const auto rejected=X::probe(target,revoked,expensive,attempt);
        assert(rejected.code==Code::PermissionDenied&&rejected.read==X::Read::InvalidReply);
        assert(readCalls==(denyAt>2?1:0)&&calls==denyAt);
        assert(revoked.checkpoint()==Code::PermissionDenied&&calls==denyAt);
    }
    // Deadline during an expensive authority callback is checked again
    // before the caller can use that decision for a native read.
    Code deadline=Code::OK;
    X::Guard expired([&]{return deadline;},[&]{deadline=Code::Timeout;return Code::OK;});
    assert(X::probe(target,expired,expensive,onlyRead).code==Code::Timeout);
    assert(expired.poll()==Code::Timeout);
    // Keep the native step and code exact; missing calls cannot be
    // represented as zero, and a rejected timeout never reads the root.
    for(int timeoutCode:{0,-25201,-25202,7}){
        for(int copyCode:{0,-25201,-25205,9}){
            for(bool array:{false,true}){
                for(int stopAt:{0,1,2}){
                    int checksMade=0,timeoutCalls=0,copyCalls=0;
                    X::NativeReport initial;
                    initial.application=X::Switch::On;
                    initial.automation=X::Switch::Unknown;
                    auto report=X::readOnce(initial,[&]{return ++checksMade!=stopAt;},[&]{
                        ++timeoutCalls;return timeoutCode;
                    },[&]{++copyCalls;return X::CopyReceipt{copyCode,array};});
                    assert(report.application==X::Switch::On&&report.automation==X::Switch::Unknown);
                    assert(timeoutCalls==(stopAt==1?0:1));
                    assert(copyCalls==(timeoutCalls&&timeoutCode==0&&stopAt!=2?1:0));
                    assert(report.timeoutAttempted==(timeoutCalls!=0));
                    assert(report.copyAttempted==(copyCalls!=0));
                    if(timeoutCalls)assert(report.timeoutCode==timeoutCode);
                    if(copyCalls)assert(report.copyCode==copyCode);
                    if(!timeoutCalls)assert(report.step==X::NativeStep::TimeoutSetting&&report.status==X::Read::InvalidReply);
                    else if(timeoutCode)assert(report.step==X::NativeStep::TimeoutSetting&&report.status==X::Read::Rejected);
                    else if(!copyCalls)assert(report.step==X::NativeStep::RootList&&report.status==X::Read::InvalidReply);
                    else if(copyCode)assert(report.step==X::NativeStep::RootList&&report.status==X::Read::Rejected);
                    else if(!array)assert(report.step==X::NativeStep::RootList&&report.status==X::Read::InvalidReply);
                    else assert(report.step==X::NativeStep::Complete&&report.status==X::Read::Observed);
                }
            }
        }
    }
    // Native evidence is returned only after the full context/policy
    // rejoin; stale identity cannot publish an earlier native result.
    X::Guard evidenceGuard([]{return Code::OK;},[]{return Code::OK;});
    auto reportResult=X::probe(target,evidenceGuard,expensive,[](const X::Identity &,const TLinkJSSDK::App::Stop &){
        X::NativeReport report(X::Read::Rejected);
        report.step=X::NativeStep::TimeoutSetting;
        report.timeoutAttempted=true;report.timeoutCode=-25205;
        return report;
    });
    assert(reportResult.code==Code::OK&&reportResult.native.timeoutAttempted&&reportResult.native.timeoutCode==-25205);
    X::Guard staleGuard([]{return Code::OK;},[]{return Code::OK;});
    unsigned joined=0;
    const auto staleContext=[&](const std::string &,X::Identity &id,const TLinkJSSDK::App::Stop &){
        id=before;if(++joined==2)++id.seconds;return Code::OK;
    };
    auto stale=X::probe(target,staleGuard,staleContext,[](const X::Identity &,const TLinkJSSDK::App::Stop &){
        X::NativeReport report(X::Read::Rejected);
        report.timeoutAttempted=true;report.timeoutCode=-25205;return report;
    });
    assert(stale.code==Code::ContextChanged&&!stale.native.timeoutAttempted&&!stale.native.copyAttempted);
    namespace L=TLinkAXExistingReadLane;
    L::PreparationGate local;
    auto competing=[&]{
        std::thread other([&]{L::ReadLease lease(local);assert(lease.admission()==L::ReadAdmission::Busy);});
        other.join();
    };
    {L::ReadLease lease(local);assert(lease.admission()==L::ReadAdmission::Ready);competing();}
    {auto legacy=local.enterLegacy();assert(legacy.owns_lock());competing();}
    {L::ReadLease lease(local);assert(lease.admission()==L::ReadAdmission::LegacyPrepared);}
    using B=L::PreparedButtonResult;
    assert(L::calculatorTarget(target)&&!L::calculatorTarget("com.apple.mobiletimer")&&!L::calculatorTarget("com.apple.Preferences"));
    for(char digit='0';digit<='9';++digit)assert(L::calculatorDigit(std::string(1,digit)));
    for(const std::string &bad:{std::string(),std::string("7\n"),std::string("70"),std::string("seven"),std::string("7\0",2)})
        assert(!L::calculatorDigit(bad));
    assert(L::buttonDecision(false,true,1,true)==B::Incomplete);
    assert(L::buttonDecision(true,true,2,true)==B::Ambiguous);
    assert(L::buttonDecision(true,false,0,false)==B::Absent);
    assert(L::buttonDecision(true,true,1,true)==B::Found);
    assert(L::buttonDecision(true,true,1,false)==B::Failed);
    assert(L::buttonDecision(true,false,1,false)==B::Failed);
    for(int value=-2;value<=10;++value){
        auto decoded=L::preparedButtonResult(value);
        if(value>=1&&value<=9)assert(static_cast<int>(decoded)==value);
        else assert(decoded==B::Failed);
    }
    assert(X::buttonCode(B::NotPrepared)==Code::Unsupported&&X::buttonCode(B::Busy)==Code::Busy);
    assert(X::buttonCode(B::Found)==Code::OK&&X::buttonCode(B::Absent)==Code::OK);
    assert(X::buttonCode(B::ContextChanged)==Code::ContextChanged&&X::buttonCode(B::Incomplete)==Code::BackendUnavailable);
    assert(X::buttonCode(B::OutputLimit)==Code::OutputLimit);
    // Device regression: legacy accounting reserves 32 KiB before a single
    // row, while the typed parent only needs a 2 KiB result envelope.
    auto cancel=std::make_shared<TLinkNativeCancellation>();
    auto parent=std::make_shared<TLinkNativeBudget>(cancel,TLinkNativeDeadline(2),2048);
    TLinkNativeBudgetScope parentScope(parent);
    auto scratch=std::make_shared<TLinkNativeBudget>(TLinkNativeBudget::AXSnapshotScratch{},parent);
    assert(scratch->deadline()==parent->deadline()&&!scratch->capturesResponse());
    {
        TLinkNativeBudgetScope scoped(scratch);
        size_t total=0,wire=0;
        for(size_t row=0;row<128;++row){
            size_t next=0;
            assert(TLinkAXSnapshotOutput::AppendRow(800,total,next,wire));
            assert(TLinkNativeOutputAllowed(wire));
            total=next;
        }
        assert(wire>2048&&parent->reason()==TLinkNativeStop::None);
        assert(scratch->appendCString(reinterpret_cast<const uint8_t *>("not a reply"))==-1);
        assert(scratch->response().empty());
        assert(TLinkNativeOutputAllowed(TLinkNativeBudget::AXSnapshotScratchLimit));
        assert(!TLinkNativeOutputAllowed(TLinkNativeBudget::AXSnapshotScratchLimit+1));
        assert(scratch->reason()==TLinkNativeStop::OutputLimit);
    }
    assert(TLinkCurrentNativeBudget()==parent&&!parent->stopped()&&parent->outputAllowed(2048));
    auto second=std::make_shared<TLinkNativeBudget>(TLinkNativeBudget::AXSnapshotScratch{},parent);
    cancel->cancel();
    assert(second->reason()==TLinkNativeStop::Cancelled);
    auto expiredBudget=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeNowNs(),2048);
    auto elapsed=std::make_shared<TLinkNativeBudget>(TLinkNativeBudget::AXSnapshotScratch{},expiredBudget);
    assert(elapsed->reason()==TLinkNativeStop::Deadline);
    auto limited=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(2),2048);
    auto inherited=std::make_shared<TLinkNativeBudget>(TLinkNativeBudget::AXSnapshotScratch{},limited);
    assert(!limited->outputAllowed(2049)&&inherited->reason()==TLinkNativeStop::OutputLimit);
    auto orphan=std::make_shared<TLinkNativeBudget>(TLinkNativeBudget::AXSnapshotScratch{},nullptr);
    assert(orphan->stopped()&&!orphan->capturesResponse());
    joined=0;
    X::Guard staleButtonGuard([]{return Code::OK;},[]{return Code::OK;});
    const auto staleButton=X::probe(target,staleButtonGuard,staleContext,[](const X::Identity &,const TLinkJSSDK::App::Stop &){
        X::NativeReport report(X::Read::LegacyPrepared);report.legacyButton=B::Found;return report;
    });
    assert(staleButton.code==Code::ContextChanged&&staleButton.native.legacyButton==B::NotAttempted);
    std::puts("AX root probe: approved targets, one request, before/after identity, exclusive legacy preparation, bounded nested polls, full authority boundaries and stop/fault coverage PASS.");
}
