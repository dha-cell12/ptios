#ifndef TLINK_APP_QUERIES_H
#define TLINK_APP_QUERIES_H
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <string>
#include <vector>
#include <map>
#include <functional>
#include "TLinkAppQueriesProfile.h"

// A2a normalization boundary. Runtime providers are deliberately not activated
// here. Private executable identities are compared, never returned to callers.
namespace TLinkAppQueries {
constexpr size_t MaxCandidates=1024,MaxItems=64,MaxURL=2048,MaxScheme=63,MaxBundle=255,MaxIdentity=4096,MaxExecutable=128;
enum class Support {Unsupported,Unavailable,Reported};
enum class Kind {Unknown,Application,Extension,Helper,Service};
enum class Visibility {Unknown,Foreground,Background};
inline bool alpha(unsigned char c){return (c>='A'&&c<='Z')||(c>='a'&&c<='z');}
inline bool digit(unsigned char c){return c>='0'&&c<='9';}
inline bool hex(unsigned char c){return digit(c)||(c>='A'&&c<='F')||(c>='a'&&c<='f');}
inline bool bundle(const std::string &s){
    if(s.empty()||s.size()>MaxBundle||s.front()=='.'||s.back()=='.')return false;
    bool dot=false;for(unsigned char c:s){if(!(alpha(c)||digit(c)||c=='.'||c=='_'||c=='-')||(dot&&c=='.'))return false;dot=c=='.';}return true;
}
inline bool executable(const std::string &s){
    if(s.empty()||s.size()>MaxExecutable||s=="."||s=="..")return false;
    for(unsigned char c:s)if(c<0x21||c>0x7e||c=='/'||c=='\\')return false;return true;
}
inline bool identity(const std::string &s,const std::string &name){
    if(s.empty()||s.size()>MaxIdentity||s[0]!='/'||!executable(name))return false;
    for(unsigned char c:s)if(c<0x20||c==0x7f)return false;
    const auto slash=s.rfind('/');return slash!=std::string::npos&&s.substr(slash+1)==name;
}
// Strict ASCII absolute URI, not a network request. Only its lower-case scheme
// leaves this parser. There is no universal-link/path/launchability inference.
inline bool scheme(const std::string &url,std::string &out){
    out.clear();if(url.empty()||url.size()>MaxURL||!alpha(static_cast<unsigned char>(url[0])))return false;
    const auto colon=url.find(':');if(colon==std::string::npos||colon==0||colon>MaxScheme)return false;
    for(size_t i=0;i<url.size();++i){const unsigned char c=static_cast<unsigned char>(url[i]);
        if(c<0x21||c>0x7e||c=='\\'||c=='"'||c=='<'||c=='>'||c=='^'||c=='`'||c=='{'||c=='}'||c=='|')return false;
        if(i<colon&&!(alpha(c)||digit(c)||c=='+'||c=='-'||c=='.'))return false;
        if(c=='%'){if(i+2>=url.size()||!hex(url[i+1])||!hex(url[i+2]))return false;i+=2;}
    }
    out=url.substr(0,colon);for(char &c:out)if(c>='A'&&c<='Z')c=char(c-'A'+'a');return true;
}
struct Stamp {
    std::string bundleId;int64_t pid=0;uint64_t birth=0;
    bool valid()const{return bundle(bundleId)&&pid>0&&pid<=INT32_MAX&&birth!=0;}
};
inline bool equal(const Stamp &a,const Stamp &b){return a.valid()&&b.valid()&&a.bundleId==b.bundleId&&a.pid==b.pid&&a.birth==b.birth;}
struct Running {
    Kind kind=Kind::Unknown;Stamp before,after;
    std::string executableName,registeredBefore,registeredAfter,observedBefore,observedAfter;
};
struct Handler {
    Kind kind=Kind::Unknown;std::string bundleBefore,bundleAfter,schemeBefore,schemeAfter;
    bool installedBefore=false,installedAfter=false,associatedBefore=false,associatedAfter=false;
};
inline bool bounded(const Running &r){return r.before.bundleId.size()<=MaxBundle&&r.after.bundleId.size()<=MaxBundle&&r.executableName.size()<=MaxExecutable&&
    r.registeredBefore.size()<=MaxIdentity&&r.registeredAfter.size()<=MaxIdentity&&r.observedBefore.size()<=MaxIdentity&&r.observedAfter.size()<=MaxIdentity;}
inline bool bounded(const Handler &r){return r.bundleBefore.size()<=MaxBundle&&r.bundleAfter.size()<=MaxBundle&&r.schemeBefore.size()<=MaxScheme&&r.schemeAfter.size()<=MaxScheme;}
template<class T>class BoundedRows {
    std::vector<T> values_;size_t attempts_=0,rejected_=0;bool overflow_=false;
public:
    bool add(const T &value){if(attempts_>=MaxCandidates){overflow_=true;return false;}++attempts_;
        if(!bounded(value)){++rejected_;return true;}values_.push_back(value);return true;}
    bool overflow()const{return overflow_;}
    size_t rejected()const{return rejected_;}
    const std::vector<T> &values()const{return values_;}
};
struct RunningObservation {BoundedRows<Running> rows;Stamp foregroundBefore,foregroundAfter;Support support=Support::Reported;};
struct HandlerObservation {BoundedRows<Handler> rows;Support support=Support::Reported;};
struct App {std::string bundleId,executableName;int64_t pid=0;Visibility visibility=Visibility::Unknown;};
struct Inventory {std::vector<App> apps;size_t rejected=0,ambiguous=0;bool truncated=false,foregroundStable=false;};
// Per-observation index only. Owners and pointer keys refer to immutable
// rows that outlive the index; compare pointed-to strings by exact value.
struct StringPointerLess {
    bool operator()(const std::string *a,const std::string *b)const{return *a<*b;}
};
template<class Key,class Less=std::less<Key>>class CrossOwnerIndex {
    struct Entry {const std::string *first=nullptr;bool cross=false;};
    std::map<Key,Entry,Less> entries_;
public:
    void add(const Key &key,const std::string &owner){
        auto &entry=entries_[key];
        if(!entry.first)entry.first=&owner;
        else if(*entry.first!=owner)entry.cross=true;
    }
    bool conflict(const Key &key)const{
        const auto found=entries_.find(key);return found!=entries_.end()&&found->second.cross;
    }
};
inline Inventory running(const RunningObservation &raw,size_t limit){
    Inventory out;if(limit<1||limit>MaxItems||raw.support!=Support::Reported)return out;
    TLinkAppQueryProfile::Span indexProfile(TLinkAppQueryProfile::Stage::Index);
    out.rejected=raw.rows.rejected();
    CrossOwnerIndex<int64_t> pidOwners;
    const bool foregroundAgrees=equal(raw.foregroundBefore,raw.foregroundAfter);
    std::vector<const Running *> accepted;accepted.reserve(raw.rows.values().size());
    for(const auto &r:raw.rows.values()){
        if(r.kind!=Kind::Application||!equal(r.before,r.after)||!identity(r.registeredBefore,r.executableName)||
            r.registeredBefore!=r.registeredAfter||r.registeredBefore!=r.observedBefore||r.observedBefore!=r.observedAfter){++out.rejected;continue;}
        accepted.push_back(&r);
        pidOwners.add(r.before.pid,r.before.bundleId);
    }
    TLinkAppQueryProfile::add(TLinkAppQueryProfile::Counter::AcceptedRows,accepted.size());
    TLinkAppQueryProfile::add(TLinkAppQueryProfile::Counter::RejectedRows,out.rejected);
    std::sort(accepted.begin(),accepted.end(),[](const Running *left,const Running *right){const auto &a=*left,&b=*right;
        if(a.before.bundleId!=b.before.bundleId)return a.before.bundleId<b.before.bundleId;
        if(a.before.pid!=b.before.pid)return a.before.pid<b.before.pid;return a.before.birth<b.before.birth;});
    for(size_t i=0;i<accepted.size();){size_t end=i+1;while(end<accepted.size()&&accepted[end]->before.bundleId==accepted[i]->before.bundleId)++end;
        const auto &r=*accepted[i];bool conflict=false;
        for(size_t j=i+1;j<end;++j)if(!equal(r.before,accepted[j]->before)||r.registeredBefore!=accepted[j]->registeredBefore){conflict=true;break;}
        // One PID claiming two bundles cannot establish either identity.
        if(pidOwners.conflict(r.before.pid))conflict=true;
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
struct Handlers {std::vector<std::string> bundles;size_t rejected=0;bool truncated=false;};
inline Handlers handlers(const HandlerObservation &raw,const std::string &query,size_t limit){
    Handlers out;if(limit<1||limit>MaxItems||raw.support!=Support::Reported)return out;std::string normalized;
    out.rejected=raw.rows.rejected();
    if(!scheme(query+":",normalized)||normalized!=query)return out;
    for(const auto &r:raw.rows.values()){
        if(r.kind!=Kind::Application||!bundle(r.bundleBefore)||r.bundleBefore!=r.bundleAfter||!r.installedBefore||!r.installedAfter||
            !r.associatedBefore||!r.associatedAfter||r.schemeBefore!=query||r.schemeAfter!=query){++out.rejected;continue;}
        out.bundles.push_back(r.bundleBefore);
    }
    std::sort(out.bundles.begin(),out.bundles.end());out.bundles.erase(std::unique(out.bundles.begin(),out.bundles.end()),out.bundles.end());
    if(out.bundles.size()>limit){out.bundles.resize(limit);out.truncated=true;}out.truncated=out.truncated||raw.rows.overflow();return out;
}
struct ProviderAdmissionDomain {};struct BindingAdmissionDomain {};
template<class Domain>inline std::atomic<unsigned> &domainPending(){static std::atomic<unsigned> n{0};return n;}
inline std::atomic<unsigned> &pending(){return domainPending<ProviderAdmissionDomain>();}
inline std::atomic<unsigned> &bindingPending(){return domainPending<BindingAdmissionDomain>();}
template<class Domain>class GateAdmission {
    bool held_=false;
public:
    GateAdmission(){unsigned n=domainPending<Domain>().load();while(n<2)if(domainPending<Domain>().compare_exchange_weak(n,n+1)){held_=true;break;}}
    ~GateAdmission(){if(held_)domainPending<Domain>().fetch_sub(1);}
    explicit operator bool()const{return held_;}
    GateAdmission(const GateAdmission &)=delete;GateAdmission &operator=(const GateAdmission &)=delete;
};
using Admission=GateAdmission<ProviderAdmissionDomain>;
using BindingAdmission=GateAdmission<BindingAdmissionDomain>;
}
#endif
