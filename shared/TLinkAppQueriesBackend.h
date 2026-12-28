#ifndef TLINK_APP_QUERIES_BACKEND_H
#define TLINK_APP_QUERIES_BACKEND_H
#include "TLinkAppQueries.h"
#include <map>
#include <limits>
#include <set>

// Bounded joining of existing registry/process observations. There is no
// activation, public route, arbitrary-path input or foreground inference here.
namespace TLinkAppQueriesBackend {
using namespace TLinkAppQueries;
constexpr size_t MaxInfoBytes=65536;
inline bool birthToken(int64_t seconds,int64_t micros,uint64_t &out){
    out=0;if(seconds<0||micros<0||micros>=1000000||uint64_t(seconds)>(std::numeric_limits<uint64_t>::max()-uint64_t(micros))/1000000)return false;
    out=uint64_t(seconds)*1000000+uint64_t(micros);return out!=0;
}
struct FileStamp {
    uint64_t device=0,inode=0,size=0,mtimeSec=0,mtimeNs=0,ctimeSec=0,ctimeNs=0;
    bool valid()const{return inode!=0&&mtimeNs<1000000000&&ctimeNs<1000000000;}
};
inline bool equal(const FileStamp &a,const FileStamp &b){return a.valid()&&b.valid()&&a.device==b.device&&a.inode==b.inode&&a.size==b.size&&
    a.mtimeSec==b.mtimeSec&&a.mtimeNs==b.mtimeNs&&a.ctimeSec==b.ctimeSec&&a.ctimeNs==b.ctimeNs;}
inline bool appDirectory(const std::string &path){
    if(path.size()<6||path.size()>MaxIdentity||path[0]!='/'||path.compare(path.size()-4,4,".app")!=0||path.find("//")!=std::string::npos)return false;
    if(path.find("/../")!=std::string::npos||path.find("/./")!=std::string::npos)return false;
    // A nested .app, extension or embedded service is not the primary app.
    std::string lower=path;for(char &c:lower)if(c>='A'&&c<='Z')c=char(c-'A'+'a');
    if(lower.find(".app/")!=std::string::npos||lower.find(".appex/")!=std::string::npos||lower.find("/plugins/")!=std::string::npos||
        lower.find("/xpcservices/")!=std::string::npos||lower.find("/helpers/")!=std::string::npos||lower.find("/frameworks/")!=std::string::npos)return false;
    for(unsigned char c:path)if(c<0x20||c==0x7f)return false;return true;
}
struct Registration {
    std::string bundleId,directory,executableName;bool primary=false;
    FileStamp directoryStamp,infoStamp;
    std::string executablePath()const{return directory+"/"+executableName;}
    bool valid()const{return primary&&bundle(bundleId)&&appDirectory(directory)&&executable(executableName)&&
        directory.size()+1+executableName.size()<=MaxIdentity&&directoryStamp.valid()&&infoStamp.valid()&&infoStamp.size>0&&infoStamp.size<=MaxInfoBytes;}
};
inline bool sameRegistration(const Registration &a,const Registration &b){return a.valid()&&b.valid()&&a.bundleId==b.bundleId&&a.directory==b.directory&&
    a.executableName==b.executableName&&equal(a.directoryStamp,b.directoryStamp)&&equal(a.infoStamp,b.infoStamp);}
struct Process {
    int64_t pid=0;uint64_t birth=0;std::string path;
    bool valid()const{return pid>0&&pid<=INT32_MAX&&birth&&path.size()>1&&path.size()<=MaxIdentity&&path[0]=='/';}
};
// Backend contract: every operation is synchronous, bounds its own transient
// input/storage and checks stop. No callbacks or output references may escape.
template<class Backend,class Stop>void collect(Backend &backend,RunningObservation &out,Stop stop){
    out={};
    if(stop())return;
    namespace P=TLinkAppQueryProfile;
    std::vector<Registration> registry;
    {P::Span span(P::Stage::Registry);out.support=backend.registry(registry,stop);}
    P::add(P::Counter::RegistryRows,registry.size());
    if(stop()||out.support!=Support::Reported)return;
    if(registry.size()>MaxCandidates){out.support=Support::Unavailable;return;}
    // Keep the immutable registry vector alive until every lookup completes.
    // Only the canonical map keys own executable path strings; row and bundle
    // references, including ambiguous keys, never outlive this observation.
    std::map<std::string,const Registration *> paths;
    std::map<const std::string *,const std::string *,StringPointerLess> bundles;
    std::set<const std::string *,StringPointerLess> ambiguousPaths,ambiguousBundles;
    {P::Span span(P::Stage::Index);
    for(const auto &registration:registry){
        if(stop())return;if(!registration.valid())continue;
        auto path=registration.executablePath();auto prior=paths.find(path);
        if(prior==paths.end())prior=paths.emplace(std::move(path),&registration).first;
        else if(!sameRegistration(*prior->second,registration))ambiguousPaths.insert(&prior->first);
        const auto bid=bundles.find(&registration.bundleId);
        if(bid!=bundles.end()&&*bid->second!=prior->first)ambiguousBundles.insert(&registration.bundleId);
        else if(bid==bundles.end())bundles.emplace(&registration.bundleId,&prior->first);
    }}
    if(paths.empty())return; // Empty partial registry does not establish absence.
    std::vector<int64_t> pids;
    if(stop())return;
    bool pidsRead;
    {P::Span span(P::Stage::PIDEnumeration);pidsRead=backend.pids(pids,stop);}
    P::add(P::Counter::PIDRows,pids.size());
    if(!pidsRead||pids.size()>MaxCandidates){out.support=Support::Unavailable;return;}
    {P::Span span(P::Stage::Index);std::sort(pids.begin(),pids.end());pids.erase(std::unique(pids.begin(),pids.end()),pids.end());}
    P::add(P::Counter::PIDUnique,pids.size());
    for(int64_t pid:pids){
        if(stop())return;if(pid<=0||pid>INT32_MAX)continue;
        Process before;bool beforeRead;
        {P::Span span(P::Stage::ProcessBefore);P::add(P::Counter::ProcessBefore);beforeRead=backend.process(pid,before,stop);}
        if(!beforeRead||!before.valid()||before.pid!=pid)continue;
        if(stop())return;
        decltype(paths)::const_iterator match;
        {P::Span span(P::Stage::PathJoin);match=paths.find(before.path);
        if(match==paths.end()||ambiguousPaths.count(&match->first)||ambiguousBundles.count(&match->second->bundleId))continue;}
        P::add(P::Counter::PathMatches);
        const auto &registered=*match->second;
        Registration fresh;Process after;Running row;row.kind=Kind::Unknown;
        row.before={registered.bundleId,before.pid,before.birth};row.executableName=registered.executableName;
        row.registeredBefore=match->first;row.observedBefore=before.path;
        if(stop())return;
        bool registryRead,processRead;
        {P::Span span(P::Stage::RegistrationRecheck);P::add(P::Counter::RegistrationRechecks);registryRead=backend.registration(registered.bundleId,fresh,stop);}
        if(stop())return;
        {P::Span span(P::Stage::ProcessAfter);P::add(P::Counter::ProcessAfter);processRead=backend.process(pid,after,stop);}
        if(stop())return;
        if(registryRead&&processRead&&sameRegistration(registered,fresh)&&after.valid()){
            row.kind=Kind::Application;row.after={fresh.bundleId,after.pid,after.birth};row.registeredAfter=fresh.executablePath();row.observedAfter=after.path;
        }
        if(!out.rows.add(row))return;
    }
}
}
#endif
