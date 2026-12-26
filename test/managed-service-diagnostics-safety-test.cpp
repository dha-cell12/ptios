#include "../shared/TLinkManagedServiceDiagnostics.h"
#include <cassert>
#include <cstdio>
#include <thread>
#include <vector>
using namespace TLinkManagedServiceDiagnostics;
static Observation read(Store &store){Observation v;assert(store.snapshot(v));return v;}
static Probe matching(int32_t pid=42){Probe p;p.response=true;p.statusValid=true;p.identityDeclared=true;p.legacyVersionMatches=true;p.pathMatches=true;p.kernelPath=true;p.versionKnown=true;p.exactVersionMarkers=true;p.pid=pid;p.version=23;return p;}
int main(){
    Store store;auto v=read(store);assert(!v.observed&&v.phase==Phase::Unknown&&!fresh(v,0));
    store.action(Action::Ensure,100);v=read(store);assert(v.phase==Phase::Starting&&v.cause==Cause::Ensure&&v.action==Action::Ensure);
    store.failure(Cause::SpawnFailed,101);store.probe(Probe{},23,102);store.failure(Cause::EnsureProbeFailed,103);
    v=read(store);assert(v.phase==Phase::Failed&&v.actionFailure==Cause::SpawnFailed&&v.cause==Cause::EnsureProbeFailed);
    store.action(Action::Restart,104);v=read(store);assert(v.phase==Phase::Restarting&&v.actionFailure==Cause::None);
    store.directSpawn(42,105);v=read(store);assert(v.phase==Phase::Starting&&v.identity==Identity::OwnedSpawn&&v.pid==42&&v.uptimeKnown&&!v.uptimeMs);
    store.probe(matching(),23,150);v=read(store);assert(v.phase==Phase::Healthy&&v.identity==Identity::KernelPath&&v.pid==42&&v.version==23&&v.uptimeKnown&&v.uptimeMs==45);
    assert(fresh(v,150)&&fresh(v,30150)&&!fresh(v,30151)&&!fresh(v,149));
    store.probe(matching(43),23,160);assert(!read(store).uptimeKnown);
    store.forgetDirect();store.probe(matching(),23,170);assert(!read(store).uptimeKnown);
    auto p=matching();p.kernelPath=false;p.reportedPath=true;store.probe(p,23,180);v=read(store);assert(v.phase==Phase::Unknown&&v.identity==Identity::ReportedPath&&!v.pid&&!v.versionKnown);
    p=matching();p.pathMatches=false;store.probe(p,23,190);v=read(store);assert(v.phase==Phase::Stale&&v.cause==Cause::PathMismatch&&!v.pid);
    p=matching();p.pathMatches=false;p.kernelPath=false;p.reportedPath=true;store.probe(p,23,195);assert(read(store).phase==Phase::Unknown&&read(store).cause==Cause::PathMismatch);
    p=matching();p.statusValid=false;store.probe(p,23,196);assert(read(store).phase==Phase::Unknown&&read(store).cause==Cause::ObservationFailed);
    p=matching();p.version=22;store.probe(p,23,200);v=read(store);assert(v.phase==Phase::Stale&&v.cause==Cause::VersionMismatch);
    p=matching();p.exactVersionMarkers=false;store.probe(p,23,210);assert(read(store).phase==Phase::Unknown&&read(store).cause==Cause::VersionUnverified);
    store.action(Action::Stop,220);store.unknown(Cause::StopUnverified,221);assert(read(store).phase==Phase::Unknown&&read(store).cause==Cause::StopUnverified);
    store.directExit(Cause::ChildExited,230);assert(read(store).phase==Phase::Stopped);
    store.action(Action::Respawn,231);assert(read(store).phase==Phase::Restarting&&read(store).action==Action::Respawn);
    store.directExit(Cause::WaitFailed,240);assert(read(store).phase==Phase::Unknown);
    {Admission a,b,c;assert(a&&b&&!c&&activeSnapshots()==2);}assert(!activeSnapshots());
    Store concurrent;std::atomic<bool> done{false};std::atomic<unsigned> successes{0},ready{0};
    std::vector<std::thread> readers;for(unsigned i=0;i<4;++i)readers.emplace_back([&]{
        Observation initial;while(!concurrent.snapshot(initial))std::this_thread::yield();++successes;++ready;
        while(!done.load()){Observation s;if(!concurrent.snapshot(s))continue;++successes;
            if(!s.observed)continue;
            if(s.phase==Phase::Healthy)assert(s.pid==42&&s.versionKnown&&s.version==23&&s.identity==Identity::KernelPath);
            else assert(s.phase==Phase::Unknown&&!s.pid&&!s.versionKnown);
        }
    });
    while(ready.load()!=4)std::this_thread::yield();
    for(uint64_t n=1;n<=100000;++n){if(n&1)concurrent.probe(matching(),23,n);else concurrent.probe(Probe{},23,n);}
    done=true;for(auto &reader:readers)reader.join();assert(successes>0&&read(concurrent).observedMs==100000);
    puts("M1a portable passed: passive observation, verified identity boundaries, restart/failure/age/uptime, two admissions and 100k publications with concurrent readers.");
}
