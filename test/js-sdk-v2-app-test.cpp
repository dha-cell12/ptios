#include "../shared/jsruntime/TLinkJSAppCore.h"
#include "../shared/jsruntime/TLinkJSWaitAppProbe.h"
#include <cassert>
#include <cstdio>
#include <array>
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
// Direct endpoint workload oracle: the same observations and safe points as
// the legacy full-check fixture, but no repeated provider discovery or
// blocking authorization in its inner read loop.
struct LiveRig {
    using Operation=TLinkJSSDK::Operation;
    Code authority=Code::OK,cached=Code::OK,support=Code::OK,caller=Code::OK;
    uint64_t time=10;
    unsigned fullCalls=0,cachedCalls=0,liveCalls=0,supportCalls=0,bindCalls=0,callerCalls=0,reads=0,callbacks=0;
    unsigned workload=4096;
    std::string bound;
    ProviderPtr provider;
    std::function<bool(unsigned,const std::function<bool()> &)> action;
    std::function<void()> afterRead;
    bool walk(const std::function<bool()> &stop){
        ++reads;
        for(unsigned i=0;i<workload;++i){
            ++callbacks;
            if(action&&action(i,stop))return false;
            if(stop())return false;
        }
        if(afterRead)afterRead();
        return true;
    }
    void install(Platform platform,bool fast,const std::string &run="native-owner",bool partial=false){
        Endpoint endpoint;endpoint.platform=platform;
        const Stop full=[this]{++fullCalls;return authority;};
        endpoint.authorize=full;endpoint.authorizeInfo=full;endpoint.authorizeState=full;endpoint.authorizeList=full;
        endpoint.support=[this](Operation op){assert(liveObservation(op));++supportCalls;return support;};
        endpoint.running=[this](Q::RunningObservation &out,const std::function<bool()> &stop){
            if(walk(stop)){assert(out.rows.add(row("test.a")));assert(out.rows.add(row("test.b",13)));}
        };
        endpoint.info=[this](const std::string &bid,Info &out,const std::function<bool()> &stop){
            if(!walk(stop))return Code::Cancelled;
            out.bundleId=bid;out.name={true,"Fixture"};return Code::OK;
        };
        endpoint.state=[this](const std::string &bid,State &out,const std::function<bool()> &stop){
            if(!walk(stop))return Code::Cancelled;
            out={bid,true,12};return Code::OK;
        };
        endpoint.list=[this](size_t,Catalog &out,const std::function<bool()> &stop){
            if(!walk(stop))return Code::Cancelled;
            out.bundles={"test.a","test.b"};return Code::OK;
        };
        if(fast){
            endpoint.activateLiveAuthorization=[this](Operation op){
                assert(liveObservation(op));++cachedCalls;
                return cached!=Code::OK?cached:authority;
            };
            if(!partial)endpoint.bindLiveAuthorization=[this](const std::string &owner)->Stop{
                ++bindCalls;bound=owner;
                return [this,owner]{++liveCalls;return owner==bound?authority:Code::OwnerMismatch;};
            };
        }
        installEndpoint(std::move(endpoint));
        provider=nativeProvider(platform==Platform::Rootfull?"rootfull":"trollstore","native",run);assert(provider);
    }
    Result run(Operation op){
        const Stop stop=[this]{++callerCalls;return caller;};
        const Clock clock=[this]{return time;};
        switch(op){
            case Operation::AppRunning:return provider->running(64,stop,clock);
            case Operation::AppList:return provider->list(64,stop,clock);
            case Operation::AppInfo:return provider->info("test.fixture",stop,clock);
            case Operation::AppState:return provider->state("test.fixture",stop,clock);
            default:assert(false);return {};
        }
    }
};
static void liveAuthorizationCases(){
    namespace P=TLinkAppQueryProfile;
    using Op=TLinkJSSDK::Operation;
    const std::array<Op,4> operations{{Op::AppRunning,Op::AppList,Op::AppInfo,Op::AppState}};
    assert(validObservationOwner("8C73311B-1234-4567-89AB-0123456789AB")&&validObservationOwner("42:1"));
    for(const auto &invalid:{std::string(""),std::string(":1"),std::string("1:"),std::string("1:2:3"),
        std::string("a:1"),std::string("owner/path"),std::string("1\0:2",4),std::string(129,'x')})
        assert(!validObservationOwner(invalid));
    for(Platform platform:{Platform::Rootfull,Platform::TrollStore}){
        for(Op operation:operations){
            LiveRig legacy;legacy.workload=(operation==Op::AppRunning||operation==Op::AppList)?4096:512;
            legacy.install(platform,false);const auto expected=legacy.run(operation);
            assert(expected.code==Code::OK&&legacy.reads==1&&legacy.callbacks==legacy.workload);
            assert(legacy.fullCalls==legacy.workload+2&&legacy.supportCalls==legacy.workload+2&&legacy.liveCalls==0&&legacy.cachedCalls==0);
            const std::string actualOwner=platform==Platform::Rootfull?"native-owner":"42:1";
            LiveRig direct;direct.workload=legacy.workload;direct.install(platform,true,actualOwner);
            assert(direct.bindCalls==1&&direct.bound==actualOwner);
            P::Scope profile;const auto received=direct.run(operation);const auto snapshot=profile.finish();
            assert(received.code==Code::OK&&received.startedMs==expected.startedMs&&received.completedMs==expected.completedMs);
            assert(direct.reads==legacy.reads&&direct.callbacks==legacy.callbacks&&direct.callerCalls==legacy.callerCalls);
            assert(direct.supportCalls==2&&direct.cachedCalls==2&&direct.fullCalls==0&&direct.liveCalls==direct.workload+2);
            assert(snapshot.stages[size_t(P::Stage::SupportDiscovery)].calls==2&&
                snapshot.stages[size_t(P::Stage::CachedAuthority)].calls==2&&
                snapshot.stages[size_t(P::Stage::LiveAuthority)].calls==direct.workload+2&&
                snapshot.stages[size_t(P::Stage::FullAuthority)].calls==0);
            if(operation==Op::AppRunning){
                assert(received.inventory.apps.size()==expected.inventory.apps.size());
                for(size_t i=0;i<received.inventory.apps.size();++i){
                    assert(received.inventory.apps[i].bundleId==expected.inventory.apps[i].bundleId&&
                        received.inventory.apps[i].pid==expected.inventory.apps[i].pid);
                }
                assert(received.inventory.rejected==expected.inventory.rejected&&
                    received.inventory.ambiguous==expected.inventory.ambiguous&&received.inventory.truncated==expected.inventory.truncated);
            }else if(operation==Op::AppList){
                assert(received.catalog.bundles==expected.catalog.bundles&&received.catalog.rejected==expected.catalog.rejected&&
                    received.catalog.ambiguous==expected.catalog.ambiguous&&received.catalog.truncated==expected.catalog.truncated);
            }else if(operation==Op::AppInfo){
                assert(received.info.bundleId==expected.info.bundleId&&received.info.name.known==expected.info.name.known&&
                    received.info.name.value==expected.info.name.value&&received.info.shortVersion.known==expected.info.shortVersion.known);
            }else{
                assert(received.state.bundleId==expected.state.bundleId&&received.state.runningObserved==expected.state.runningObserved&&
                    received.state.pid==expected.state.pid);
            }
            // Cache expiry/revocation, caller stop, endpoint replacement and
            // deadlines are still latched at the same original safe points.
            for(Code fault:{Code::LicenseRequired,Code::Cancelled,Code::ContextChanged,Code::Timeout}){
                LiveRig failed;failed.install(platform,true);failed.workload=8;
                failed.action=[&](unsigned i,const std::function<bool()> &stop){
                    if(i!=3)return false;
                    if(fault==Code::LicenseRequired)failed.authority=fault;
                    else if(fault==Code::Cancelled)failed.caller=fault;
                    else if(fault==Code::ContextChanged){
                        Endpoint other;other.platform=platform;installEndpoint(std::move(other));
                    }else failed.time+=observationCeilingMs(operation);
                    assert(stop());
                    failed.authority=Code::OK;failed.caller=Code::OK;failed.time=10;
                    assert(stop()); // Restoration cannot revive a failed operation.
                    return true;
                };
                assert(failed.run(operation).code==fault&&failed.reads==1&&failed.callbacks==4);
            }
            LiveRig denied;denied.install(platform,true);denied.cached=Code::LicenseRequired;
            assert(denied.run(operation).code==Code::LicenseRequired&&denied.reads==0&&denied.liveCalls==0);
            LiveRig supportLost;supportLost.install(platform,true);supportLost.workload=4;
            supportLost.afterRead=[&]{supportLost.support=Code::Unsupported;};
            assert(supportLost.run(operation).code==Code::Unsupported&&supportLost.supportCalls==2);
            LiveRig ownerLost;ownerLost.install(platform,true);ownerLost.bound="other-run";
            assert(ownerLost.run(operation).code==Code::OwnerMismatch&&ownerLost.reads==0);
            LiveRig missing;missing.install(platform,true,"");
            assert(missing.provider->availability(operation)==Code::OK); // Backend capability only, no read.
            assert(missing.run(operation).code==Code::OwnerMismatch&&missing.reads==0&&missing.bindCalls==0);
            LiveRig partial;partial.install(platform,true,"native-owner",true);
            assert(partial.run(operation).code==Code::BackendUnavailable&&partial.reads==0);
        }
        // device.wait.app running mode must use the same targeted engine;
        // its extra boolean-probe publication rejoin is also bounded/live.
        for(bool revoked:{false,true}){
            LiveRig wait;wait.workload=512;wait.install(platform,true,platform==Platform::Rootfull?"wait-owner":"43:2");
            if(revoked)wait.action=[&](unsigned i,const std::function<bool()> &stopped){
                if(i!=20)return false;
                wait.authority=Code::LicenseRequired;assert(stopped());wait.authority=Code::OK;
                assert(stopped());return true;
            };
            Q::BindingAdmission binding;
            const auto result=observeWaitAppUnderBinding(*wait.provider,"test.fixture",WaitAppMode::Running,
                [&]{++wait.callerCalls;return wait.caller;},binding,[&]{return wait.time;});
            if(revoked)assert(result.code==Code::LicenseRequired&&!result.matched);
            else{
                assert(result.code==Code::OK&&result.matched&&wait.callbacks==512);
                assert(wait.supportCalls==3&&wait.cachedCalls==3&&wait.fullCalls==0&&wait.liveCalls==515);
            }
        }
    }
    assert(!Q::pending()&&!Q::bindingPending());
    puts("P2b workload oracle: 4096 bulk / 512 targeted per Root and Troll, exact equivalent results and stop counts; full discovery/authority reduced 4098/514 to two boundary checks, live guard on every safe point.");
}
int main(){
    assert(!nativeProvider("rootfull","native"));
    liveAuthorizationCases();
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
