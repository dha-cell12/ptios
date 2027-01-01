#include "../shared/jsruntime/TLinkJSAXProbeCore.h"
#include <cassert>
#include <cstdio>
#include <thread>
#include "../shared/TLinkAXExistingReadLane.h"

namespace X=TLinkJSSDK::AXProbe;
using X::Code;
int main(){
    const std::string target="com.apple.calculator";
    X::Identity before{42,123,10},after=before;
    Code stopped=Code::OK,contextCode=Code::OK;
    int contexts=0,requests=0;
    X::Read read=X::Read::Observed;
    auto stop=[&]{return stopped;};
    auto context=[&](const std::string &id,X::Identity &value){
        assert(id==target);value=++contexts==1?before:after;return contextCode;
    };
    auto request=[&](const X::Identity &id){assert(X::equal(id,before));++requests;return read;};
    auto run=[&]{contexts=requests=0;return X::probe(target,stop,context,request);};
    for(auto status:{X::Read::NotLoaded,X::Read::MissingSymbols,X::Read::Busy,X::Read::LegacyPrepared,X::Read::RootUnavailable,X::Read::Rejected,X::Read::InvalidReply,X::Read::Observed}){
        read=status;auto result=run();assert(result.code==Code::OK&&result.read==status&&contexts==2&&requests==1);
    }
    assert(X::supportedTarget("com.apple.mobiletimer"));assert(!X::supportedTarget("com.apple.springboard"));
    contexts=requests=0;
    assert(X::probe("com.apple.Preferences",stop,context,request).code==Code::InvalidArgument&&contexts==0&&requests==0);
    for(Code denied:{Code::PermissionDenied,Code::Cancelled,Code::Timeout,Code::LicenseRequired,Code::ContextChanged}){
        stopped=denied;assert(run().code==denied&&contexts==0&&requests==0);
        stopped=Code::OK;contextCode=denied;assert(run().code==denied&&contexts==1&&requests==0);
    }
    contextCode=Code::OK;
    after={42,124,10};assert(run().code==Code::ContextChanged&&contexts==2&&requests==1);
    after={43,123,10};assert(run().code==Code::ContextChanged);
    after=before;before.microseconds=1000000;assert(run().code==Code::BackendUnavailable&&requests==0);
    before=after;
    auto late=[&](const X::Identity &){++requests;stopped=Code::Cancelled;return X::Read::Observed;};
    contexts=requests=0;assert(X::probe(target,stop,context,late).code==Code::Cancelled&&requests==1&&contexts==1);
    stopped=Code::OK;contexts=requests=0;
    auto changed=[&](const X::Identity &){++requests;contextCode=Code::ContextChanged;return X::Read::Observed;};
    assert(X::probe(target,stop,context,changed).code==Code::ContextChanged&&requests==1&&contexts==2);
    namespace L=TLinkAXExistingReadLane;
    L::PreparationGate local;
    auto competing=[&]{
        std::thread other([&]{L::ReadLease lease(local);assert(lease.admission()==L::ReadAdmission::Busy);});
        other.join();
    };
    {L::ReadLease lease(local);assert(lease.admission()==L::ReadAdmission::Ready);competing();}
    {auto legacy=local.enterLegacy();assert(legacy.owns_lock());competing();}
    {L::ReadLease lease(local);assert(lease.admission()==L::ReadAdmission::LegacyPrepared);}
    std::puts("AX root probe: approved targets, one request, before/after identity, exclusive legacy preparation and stop/fault coverage PASS.");
}
