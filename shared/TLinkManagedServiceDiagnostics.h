#ifndef TLINK_MANAGED_SERVICE_DIAGNOSTICS_H
#define TLINK_MANAGED_SERVICE_DIAGNOSTICS_H
#include <atomic>
#include <cstdint>
#include <mutex>

namespace TLinkManagedServiceDiagnostics {
constexpr uint64_t FreshObservationMs=30000;
enum class Phase {Unknown,Starting,Restarting,Stopping,Healthy,Stale,Stopped,Failed};
enum class Cause {None,Ensure,ExplicitRestart,StopRequested,Respawn,NoResponse,VersionMismatch,PathMismatch,IdentityUnverified,VersionUnverified,ProbeMatched,DirectSpawn,MissingBinary,OccupiedPort,ChildIdentityUnavailable,SpawnFailed,ChildExited,ChildSignalled,WaitFailed,RespawnUnavailable,EnsureProbeFailed,StopUnverified,ObservationFailed};
enum class Action {None,Ensure,Restart,Stop,Respawn};
enum class Identity {Unknown,OwnedSpawn,KernelPath,ReportedPath,MismatchedPath};
inline const char *name(Phase v){switch(v){case Phase::Starting:return "starting";case Phase::Restarting:return "restarting";case Phase::Stopping:return "stopping";case Phase::Healthy:return "healthy";case Phase::Stale:return "stale";case Phase::Stopped:return "stopped";case Phase::Failed:return "failed";default:return "unknown";}}
inline const char *name(Cause v){switch(v){case Cause::Ensure:return "ensure";case Cause::ExplicitRestart:return "explicit_restart";case Cause::StopRequested:return "stop_requested";case Cause::Respawn:return "unexpected_child_exit";case Cause::NoResponse:return "no_response";case Cause::VersionMismatch:return "version_mismatch";case Cause::PathMismatch:return "path_mismatch";case Cause::IdentityUnverified:return "identity_unverified";case Cause::VersionUnverified:return "version_unverified";case Cause::ProbeMatched:return "probe_matched";case Cause::DirectSpawn:return "direct_spawn";case Cause::MissingBinary:return "missing_binary";case Cause::OccupiedPort:return "port_occupied";case Cause::ChildIdentityUnavailable:return "child_identity_unavailable";case Cause::SpawnFailed:return "spawn_failed";case Cause::ChildExited:return "child_exited";case Cause::ChildSignalled:return "child_signalled";case Cause::WaitFailed:return "wait_failed";case Cause::RespawnUnavailable:return "respawn_unavailable";case Cause::EnsureProbeFailed:return "ensure_probe_failed";case Cause::StopUnverified:return "stop_unverified";case Cause::ObservationFailed:return "observation_failed";default:return "not_observed";}}
inline const char *name(Action v){switch(v){case Action::Ensure:return "ensure";case Action::Restart:return "restart";case Action::Stop:return "stop";case Action::Respawn:return "respawn";default:return "none";}}
inline const char *name(Identity v){switch(v){case Identity::OwnedSpawn:return "owned_spawn";case Identity::KernelPath:return "kernel_path_match";case Identity::ReportedPath:return "reported_path_only";case Identity::MismatchedPath:return "path_mismatch";default:return "unknown";}}
struct Observation {
    Phase phase=Phase::Unknown;Cause cause=Cause::None,actionFailure=Cause::None;Action action=Action::None;Identity identity=Identity::Unknown;
    bool observed=false,versionKnown=false,uptimeKnown=false;
    int32_t pid=0;uint32_t version=0;
    uint64_t observedMs=0,uptimeMs=0;
};
struct Probe {
    bool response=false,statusValid=false,identityDeclared=false,legacyVersionMatches=false,pathMatches=false,kernelPath=false,reportedPath=false,versionKnown=false,exactVersionMarkers=false;
    int32_t pid=0;uint32_t version=0;
};
inline bool fresh(const Observation &v,uint64_t now){return v.observed&&now>=v.observedMs&&now-v.observedMs<=FreshObservationMs;}
inline std::atomic<unsigned> &activeSnapshots(){static std::atomic<unsigned> count{0};return count;}
class Admission {
    bool held_=false;
public:
    Admission(){unsigned count=activeSnapshots().load();while(count<2)if(activeSnapshots().compare_exchange_weak(count,count+1)){held_=true;break;}}
    ~Admission(){if(held_)activeSnapshots().fetch_sub(1);}
    explicit operator bool()const{return held_;}
    Admission(const Admission &)=delete;Admission &operator=(const Admission &)=delete;
};
class Store {
    mutable std::mutex mutex_;Observation current_;int32_t directPid_=0;uint64_t directStart_=0;
    mutable std::atomic_bool invalid_{false};
    void record(Observation v,uint64_t now){v.observed=true;v.observedMs=now;v.action=current_.action;v.actionFailure=current_.actionFailure;
        if(v.phase==Phase::Failed&&(v.actionFailure==Cause::None||v.cause!=Cause::EnsureProbeFailed))v.actionFailure=v.cause;
        current_=v;
    }
    template<class Work>void mutate(Work work) noexcept {
        try{std::lock_guard<std::mutex> guard(mutex_);work();invalid_.store(false);}catch(...){invalid_.store(true);}
    }
public:
    bool snapshot(Observation &out) const noexcept {
        try{std::unique_lock<std::mutex> guard(mutex_,std::try_to_lock);if(!guard.owns_lock()||invalid_.load())return false;out=current_;return true;}catch(...){return false;}
    }
    void action(Action action,uint64_t now) noexcept {mutate([&]{
        current_.action=action;current_.actionFailure=Cause::None;Observation v;
        switch(action){
            case Action::Ensure:v.phase=Phase::Starting;v.cause=Cause::Ensure;break;
            case Action::Restart:v.phase=Phase::Restarting;v.cause=Cause::ExplicitRestart;directPid_=0;break;
            case Action::Stop:v.phase=Phase::Stopping;v.cause=Cause::StopRequested;directPid_=0;break;
            case Action::Respawn:v.phase=Phase::Restarting;v.cause=Cause::Respawn;directPid_=0;break;
            default:break;
        }record(v,now);
    });}
    void forgetDirect() noexcept {mutate([&]{directPid_=0;});}
    void directSpawn(int32_t pid,uint64_t now) noexcept {mutate([&]{
        Observation v;v.phase=Phase::Starting;v.cause=Cause::DirectSpawn;
        directPid_=pid>1?pid:0;directStart_=now;
        if(directPid_){v.pid=directPid_;v.identity=Identity::OwnedSpawn;v.uptimeKnown=true;}
        record(v,now);
    });}
    void failure(Cause cause,uint64_t now) noexcept {mutate([&]{Observation v;v.phase=Phase::Failed;v.cause=cause;record(v,now);});}
    void unknown(Cause cause,uint64_t now) noexcept {mutate([&]{Observation v;v.cause=cause;record(v,now);});}
    void directExit(Cause cause,uint64_t now) noexcept {mutate([&]{
        directPid_=0;Observation v;v.phase=cause==Cause::WaitFailed?Phase::Unknown:Phase::Stopped;v.cause=cause;record(v,now);
    });}
    void probe(const Probe &p,uint32_t required,uint64_t now) noexcept {mutate([&]{
        Observation v;
        if(!p.response){v.cause=Cause::NoResponse;record(v,now);return;}
        if(!p.statusValid){v.cause=Cause::ObservationFailed;record(v,now);return;}
        if(!p.pathMatches){v.phase=p.kernelPath?Phase::Stale:Phase::Unknown;v.cause=Cause::PathMismatch;v.identity=Identity::MismatchedPath;record(v,now);return;}
        if(p.identityDeclared&&p.pid>1){
            v.identity=p.kernelPath?Identity::KernelPath:(p.reportedPath?Identity::ReportedPath:Identity::Unknown);
            if(p.kernelPath){v.pid=p.pid;v.versionKnown=p.versionKnown;v.version=p.version;}
        }
        if(!p.legacyVersionMatches||(required&&v.versionKnown&&v.version!=required)){
            v.phase=v.identity==Identity::KernelPath?Phase::Stale:Phase::Unknown;v.cause=Cause::VersionMismatch;
        }else if(v.identity!=Identity::KernelPath){v.cause=Cause::IdentityUnverified;}
        else if(!required||!v.versionKnown||!p.exactVersionMarkers){v.cause=Cause::VersionUnverified;}
        else{
            v.phase=Phase::Healthy;v.cause=Cause::ProbeMatched;
            if(v.pid==directPid_&&now>=directStart_){v.uptimeKnown=true;v.uptimeMs=now-directStart_;}
        }
        record(v,now);
    });}
};
}
#endif
