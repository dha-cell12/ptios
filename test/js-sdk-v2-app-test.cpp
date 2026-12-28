#include "../shared/jsruntime/TLinkJSAppCore.h"
#include <cassert>
#include <cstdio>
#include <stdexcept>
using namespace TLinkJSSDK::App;
namespace Q=TLinkAppQueries;
EndpointPtr TLinkAppEndpointFromOtherTranslationUnit();
static Q::Running row(const char *bundle="test.fixture",int64_t pid=12){
    Q::Running r;r.kind=Q::Kind::Application;r.before={bundle,pid,100};r.after=r.before;
    r.executableName="Runner";r.registeredBefore=r.registeredAfter=r.observedBefore=r.observedAfter="/private/Fixture.app/Runner";return r;
}
struct Rig {
    uint64_t time=10;Code licensed=Code::OK,stopped=Code::OK;unsigned queries=0,authorizations=0;
    std::function<void(Q::RunningObservation &,const std::function<bool()> &)> hook;
    std::function<void()> authorizeHook;
    ProviderPtr provider;
    explicit Rig(Platform platform=Platform::Rootfull){
        Endpoint endpoint;endpoint.platform=platform;
        endpoint.authorize=[this]{++authorizations;if(authorizeHook)authorizeHook();return licensed;};
        endpoint.running=[this](Q::RunningObservation &out,const std::function<bool()> &stop){++queries;
            if(hook)hook(out,stop);else {assert(!stop());assert(out.rows.add(row()));}};
        installEndpoint(std::move(endpoint));provider=nativeProvider(platform==Platform::Rootfull?"rootfull":"trollstore","native");assert(provider);
    }
    Result run(size_t limit=64){return provider->running(limit,[this]{return stopped;},[this]{return time;});}
};
int main(){
    assert(!nativeProvider("rootfull","native"));
    assert(observationCeilingMs(TLinkJSSDK::Operation::AppRunning)==2000);
    assert(observationCeilingMs(TLinkJSSDK::Operation::AppList)==2000);
    for(const auto operation:{TLinkJSSDK::Operation::AppInfo,TLinkJSSDK::Operation::AppState,TLinkJSSDK::Operation::AppFrontmost,TLinkJSSDK::Operation::WaitApp})
        assert(observationCeilingMs(operation)==500);
    for(Platform platform:{Platform::Rootfull,Platform::TrollStore}){
        Rig rig(platform);assert(endpointSnapshot()==TLinkAppEndpointFromOtherTranslationUnit());
        assert(!nativeProvider("rootfull","helper")&&!nativeProvider("trollstore","helper")&&!nativeProvider("unknown","native"));
        assert(!nativeProvider(platform==Platform::Rootfull?"trollstore":"rootfull","native"));
        auto result=rig.run();assert(result.code==Code::OK&&rig.queries==1&&result.inventory.apps.size()==1);
        assert(result.inventory.apps[0].bundleId=="test.fixture"&&result.inventory.apps[0].visibility==Q::Visibility::Unknown);
        for(size_t limit:{size_t(0),size_t(65),size_t(-1)})assert(rig.run(limit).code==Code::InvalidArgument);
        assert(rig.provider->running(1,Stop{}).code==Code::Cancelled&&rig.queries==1);
        assert(rig.provider->running(1,[]{return Code::OK;},[]{return uint64_t(9007199254740992ULL);}).code==Code::BackendUnavailable&&rig.queries==1);
        assert(rig.queries==1);rig.licensed=Code::LicenseRequired;
        assert(rig.run().code==Code::LicenseRequired&&rig.queries==1);rig.licensed=Code::OK;
        rig.stopped=Code::Cancelled;assert(rig.run().code==Code::Cancelled&&rig.queries==1);rig.stopped=Code::OK;
        rig.stopped=Code::OwnerMismatch;assert(rig.run().code==Code::OwnerMismatch&&rig.queries==1);rig.stopped=Code::OK;
        {Q::BindingAdmission a,b;const auto before=rig.authorizations;assert(rig.run().code==Code::Busy&&rig.authorizations==before);}
        {Q::Admission a,b;assert(rig.run().code==Code::Busy&&rig.queries==1);}
        rig.authorizeHook=[&]{rig.stopped=Code::Timeout;};assert(rig.run().code==Code::Timeout&&rig.queries==1);
        rig.authorizeHook={};rig.stopped=Code::OK;
        rig.authorizeHook=[&]{rig.time+=2000;};assert(rig.run().code==Code::Timeout&&rig.queries==1);rig.authorizeHook={};
        rig.hook=[](Q::RunningObservation &,const std::function<bool()> &){};
        result=rig.run();assert(result.code==Code::OK&&result.inventory.apps.empty()); // Never proof of absence.
        rig.hook=[](Q::RunningObservation &out,const std::function<bool()> &){auto r=row();++r.after.birth;assert(out.rows.add(r));};
        result=rig.run();assert(result.code==Code::OK&&result.inventory.apps.empty()&&result.inventory.rejected==1);
        rig.hook=[](Q::RunningObservation &out,const std::function<bool()> &){assert(out.rows.add(row()));assert(out.rows.add(row("test.fixture",13)));};
        result=rig.run();assert(result.code==Code::OK&&result.inventory.apps.empty()&&result.inventory.ambiguous==2);
        rig.hook=[](Q::RunningObservation &out,const std::function<bool()> &){assert(out.rows.add(row("test.a")));assert(out.rows.add(row("test.b",13)));};
        result=rig.run(1);assert(result.code==Code::OK&&result.inventory.apps.size()==1&&result.inventory.truncated);
        rig.hook=[&](Q::RunningObservation &,const std::function<bool()> &stop){rig.stopped=Code::Cancelled;assert(stop());rig.stopped=Code::OK;assert(stop());};
        assert(rig.run().code==Code::Cancelled);
        rig.hook=[&](Q::RunningObservation &,const std::function<bool()> &stop){rig.licensed=Code::LicenseRequired;assert(stop());rig.licensed=Code::OK;};
        assert(rig.run().code==Code::LicenseRequired);
        rig.hook=[&](Q::RunningObservation &,const std::function<bool()> &){rig.time+=1999;};result=rig.run();
        assert(result.code==Code::OK&&result.completedMs-result.startedMs==1999);
        rig.hook=[&](Q::RunningObservation &,const std::function<bool()> &stop){rig.time+=2000;assert(stop());};assert(rig.run().code==Code::Timeout);
        rig.hook=[&](Q::RunningObservation &,const std::function<bool()> &){--rig.time;};assert(rig.run().code==Code::BackendUnavailable);
        rig.hook=[](Q::RunningObservation &out,const std::function<bool()> &){out.support=Q::Support::Unsupported;};assert(rig.run().code==Code::Unsupported);
        rig.hook=[](Q::RunningObservation &out,const std::function<bool()> &){out.support=Q::Support::Unavailable;};assert(rig.run().code==Code::BackendUnavailable);
        rig.hook=[](Q::RunningObservation &,const std::function<bool()> &){throw std::runtime_error("fixture");};assert(rig.run().code==Code::BackendUnavailable);
        assert(!Q::pending()&&!Q::bindingPending());
        rig.hook=[&](Q::RunningObservation &,const std::function<bool()> &){rig.provider->close();};assert(rig.run().code==Code::Cancelled);
        const unsigned closed=rig.queries;assert(rig.run().code==Code::Cancelled&&rig.queries==closed);
    }
    {Rig old;Rig replacement;assert(old.run().code==Code::ContextChanged&&old.queries==0);}
    {Rig rig;rig.hook=[](Q::RunningObservation &,const std::function<bool()> &){Endpoint replaced;replaced.platform=Platform::Rootfull;installEndpoint(std::move(replaced));};
        assert(rig.run().code==Code::ContextChanged);}
    assert(!Q::pending()&&!Q::bindingPending());
    puts("SDK v2 app observation native admission/ownership/revoke/deadline/partial fixtures PASS; device not qualified.");
}
