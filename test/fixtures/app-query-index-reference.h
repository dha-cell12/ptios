#pragma once
// Frozen pre-P2 normalization and registry/process join oracle from dede9b6d.
// Only function names changed. Do not optimize this test-only reference.
#include "../../shared/jsruntime/TLinkJSAppList.h"
namespace TLinkAppQueries {
inline Inventory runningReference(const RunningObservation &raw,size_t limit){
    Inventory out;if(limit<1||limit>MaxItems||raw.support!=Support::Reported)return out;
    out.rejected=raw.rows.rejected();
    const bool foregroundAgrees=equal(raw.foregroundBefore,raw.foregroundAfter);
    std::vector<const Running *> accepted;accepted.reserve(raw.rows.values().size());
    for(const auto &r:raw.rows.values()){
        if(r.kind!=Kind::Application||!equal(r.before,r.after)||!identity(r.registeredBefore,r.executableName)||
            r.registeredBefore!=r.registeredAfter||r.registeredBefore!=r.observedBefore||r.observedBefore!=r.observedAfter){++out.rejected;continue;}
        accepted.push_back(&r);
    }
    std::sort(accepted.begin(),accepted.end(),[](const Running *left,const Running *right){const auto &a=*left,&b=*right;
        if(a.before.bundleId!=b.before.bundleId)return a.before.bundleId<b.before.bundleId;
        if(a.before.pid!=b.before.pid)return a.before.pid<b.before.pid;return a.before.birth<b.before.birth;});
    for(size_t i=0;i<accepted.size();){size_t end=i+1;while(end<accepted.size()&&accepted[end]->before.bundleId==accepted[i]->before.bundleId)++end;
        const auto &r=*accepted[i];bool conflict=false;
        for(size_t j=i+1;j<end;++j)if(!equal(r.before,accepted[j]->before)||r.registeredBefore!=accepted[j]->registeredBefore){conflict=true;break;}
        // One PID claiming two bundles cannot establish either identity.
        for(const auto *other:accepted)if(other->before.pid==r.before.pid&&other->before.bundleId!=r.before.bundleId){conflict=true;break;}
        if(conflict)out.ambiguous+=end-i;
        else {
            // A matching pair of foreground stamps must also describe a
            // corroborated, non-conflicting primary app in this observation.
            if(foregroundAgrees&&equal(r.before,raw.foregroundBefore))out.foregroundStable=true;
            if(out.apps.size()==limit)out.truncated=true;
            else out.apps.push_back({r.before.bundleId,r.executableName,r.before.pid,Visibility::Unknown});
        }
        i=end;
    }
    if(out.foregroundStable)for(auto &app:out.apps)app.visibility=
        app.bundleId==raw.foregroundBefore.bundleId&&app.pid==raw.foregroundBefore.pid?Visibility::Foreground:Visibility::Background;
    out.truncated=out.truncated||raw.rows.overflow();return out;
}
}
namespace TLinkJSSDK { namespace App {
template<class Backend>CatalogOutcome observeCatalogReference(Backend &backend,size_t limit,Catalog &out,const std::function<bool()> &stop){
    namespace Q=TLinkAppQueries;namespace B=TLinkAppQueriesBackend;
    out={};if(limit<1||limit>Q::MaxItems)return CatalogOutcome::Invalid;
    if(!stop||stop())return CatalogOutcome::Stopped;
    const auto reject=[&](CatalogOutcome code){return stop()?CatalogOutcome::Stopped:code;};
    std::vector<B::Registration> raw;const auto support=backend.registry(raw,stop);
    if(stop())return CatalogOutcome::Stopped;
    if(support==Q::Support::Unsupported)return CatalogOutcome::Unsupported;
    if(support!=Q::Support::Reported||raw.size()>Q::MaxCandidates)return CatalogOutcome::Unavailable;
    Catalog result;std::vector<const B::Registration *> rows;
    for(const auto &row:raw){if(stop())return CatalogOutcome::Stopped;if(row.valid())rows.push_back(&row);else ++result.rejected;}
    std::sort(rows.begin(),rows.end(),[](const B::Registration *a,const B::Registration *b){return a->bundleId<b->bundleId;});
    for(size_t i=0;i<rows.size();){
        if(stop())return CatalogOutcome::Stopped;
        const auto &row=*rows[i];size_t end=i+1;bool conflict=false;
        while(end<rows.size()&&rows[end]->bundleId==row.bundleId){if(!B::sameRegistration(row,*rows[end]))conflict=true;++end;}
        for(const auto *other:rows)if(other->bundleId!=row.bundleId&&other->directory==row.directory){conflict=true;break;}
        if(conflict)result.ambiguous+=end-i;
        else if(result.bundles.size()==limit)result.truncated=true;
        else {
            B::Registration fresh;
            // Registry discovery reports support; an individual identity recheck
            // is a boolean read (the same Darwin backend used by running apps).
            if(!backend.registration(row.bundleId,fresh,stop)||!B::sameRegistration(row,fresh))return reject(CatalogOutcome::Changed);
            if(stop())return CatalogOutcome::Stopped;
            result.bundles.push_back(row.bundleId);
        }
        i=end;
    }
    if(stop())return CatalogOutcome::Stopped;
    out=std::move(result);return CatalogOutcome::Reported;
}
}}
namespace TLinkAppQueriesBackend {
template<class Backend,class Stop>void collectReference(Backend &backend,RunningObservation &out,Stop stop){
    out={};
    if(stop())return;
    std::vector<Registration> registry;out.support=backend.registry(registry,stop);
    if(stop()||out.support!=Support::Reported)return;
    if(registry.size()>MaxCandidates){out.support=Support::Unavailable;return;}
    std::map<std::string,Registration> paths;std::map<std::string,std::string> bundles;
    std::set<std::string> ambiguousPaths,ambiguousBundles;
    for(const auto &registration:registry){
        if(stop())return;if(!registration.valid())continue;
        const auto path=registration.executablePath();const auto prior=paths.find(path);
        if(prior!=paths.end()&&!sameRegistration(prior->second,registration))ambiguousPaths.insert(path);else paths.emplace(path,registration);
        const auto bid=bundles.find(registration.bundleId);
        if(bid!=bundles.end()&&bid->second!=path)ambiguousBundles.insert(registration.bundleId);else bundles.emplace(registration.bundleId,path);
    }
    registry.clear();
    if(paths.empty())return; // Empty partial registry does not establish absence.
    std::vector<int64_t> pids;
    if(stop())return;
    if(!backend.pids(pids,stop)||pids.size()>MaxCandidates){out.support=Support::Unavailable;return;}
    std::sort(pids.begin(),pids.end());pids.erase(std::unique(pids.begin(),pids.end()),pids.end());
    for(int64_t pid:pids){
        if(stop())return;if(pid<=0||pid>INT32_MAX)continue;
        Process before;if(!backend.process(pid,before,stop)||!before.valid()||before.pid!=pid)continue;
        if(stop())return;
        const auto match=paths.find(before.path);
        if(match==paths.end()||ambiguousPaths.count(before.path)||ambiguousBundles.count(match->second.bundleId))continue;
        const auto &registered=match->second;
        Registration fresh;Process after;Running row;row.kind=Kind::Unknown;
        row.before={registered.bundleId,before.pid,before.birth};row.executableName=registered.executableName;
        row.registeredBefore=registered.executablePath();row.observedBefore=before.path;
        if(stop())return;
        const bool registryRead=backend.registration(registered.bundleId,fresh,stop);
        if(stop())return;
        const bool processRead=backend.process(pid,after,stop);
        if(stop())return;
        if(registryRead&&processRead&&sameRegistration(registered,fresh)&&after.valid()){
            row.kind=Kind::Application;row.after={fresh.bundleId,after.pid,after.birth};row.registeredAfter=fresh.executablePath();row.observedAfter=after.path;
        }
        if(!out.rows.add(row))return;
    }
}}
