#pragma once
#include "../TLinkAppQueriesBackend.h"
#include <functional>

namespace TLinkJSSDK { namespace App {
struct State {std::string bundleId;bool runningObserved=false;int64_t pid=0;};
inline bool valid(const State &value){return TLinkAppQueries::bundle(value.bundleId)&&
    (value.runningObserved?(value.pid>0&&value.pid<=INT32_MAX):value.pid==0);}
enum class StateOutcome {Observed,Unobserved,Invalid,Unsupported,Unavailable,Changed,Stopped};
inline bool sameProcess(const TLinkAppQueriesBackend::Process &a,const TLinkAppQueriesBackend::Process &b){
    return a.valid()&&b.valid()&&a.pid==b.pid&&a.birth==b.birth&&a.path==b.path;
}
// Only the requested primary registration is read. PID observations are bounded
// and never establish absence or foreground state. All callbacks are synchronous.
template<class Backend>StateOutcome observeState(Backend &backend,const std::string &bundleId,State &out,const std::function<bool()> &stop){
    namespace B=TLinkAppQueriesBackend;namespace Q=TLinkAppQueries;
    out={};if(!Q::bundle(bundleId))return StateOutcome::Invalid;
    if(!stop||stop())return StateOutcome::Stopped;
    const auto reject=[&](StateOutcome reason){return stop()?StateOutcome::Stopped:reason;};
    B::Registration before,after;
    const auto support=backend.registration(bundleId,before,stop);
    if(stop())return StateOutcome::Stopped;
    if(support==Q::Support::Unsupported)return StateOutcome::Unsupported;
    if(support!=Q::Support::Reported||!before.valid()||before.bundleId!=bundleId)return StateOutcome::Unavailable;
    std::vector<int64_t> pids;
    if(!backend.pids(pids,stop)||pids.size()>Q::MaxCandidates)return reject(StateOutcome::Unavailable);
    if(stop())return StateOutcome::Stopped;
    std::sort(pids.begin(),pids.end());pids.erase(std::unique(pids.begin(),pids.end()),pids.end());
    const auto path=before.executablePath();B::Process observed;bool found=false;
    for(int64_t pid:pids){
        if(stop())return StateOutcome::Stopped;
        if(pid<=0||pid>INT32_MAX)continue;
        B::Process first,second;
        if(!backend.process(pid,first,stop)||!first.valid()||first.pid!=pid||first.path!=path)continue;
        if(stop())return StateOutcome::Stopped;
        if(!backend.process(pid,second,stop)||!sameProcess(first,second))return reject(StateOutcome::Changed);
        if(found)return reject(StateOutcome::Changed); // No arbitrary choice between two primary processes.
        observed=std::move(second);found=true;
    }
    if(stop())return StateOutcome::Stopped;
    if(backend.registration(bundleId,after,stop)!=Q::Support::Reported||!B::sameRegistration(before,after))return reject(StateOutcome::Changed);
    if(found){
        B::Process final;
        if(stop())return StateOutcome::Stopped;
        if(!backend.process(observed.pid,final,stop)||!sameProcess(observed,final))return reject(StateOutcome::Changed);
    }
    if(stop())return StateOutcome::Stopped;
    State value;value.bundleId=bundleId;value.runningObserved=found;value.pid=found?observed.pid:0;out=std::move(value);
    return found?StateOutcome::Observed:StateOutcome::Unobserved;
}
}}
