#ifndef TLINK_DIAGNOSTIC_CRASH_POLICY_H
#define TLINK_DIAGNOSTIC_CRASH_POLICY_H
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <initializer_list>
namespace TLinkDiagnosticCrash {
constexpr size_t MaxInput=262144,MaxOutput=32768,MaxReports=32,MaxScan=512,MaxRead=1048576;
constexpr uint64_t CatalogMs=60000;
struct Options {
    size_t reports=16,scan=128,input=131072,read=524288,output=16384;
    uint64_t timeout=500;
    bool valid()const{return reports>=1&&reports<=MaxReports&&scan>=1&&scan<=MaxScan&&input>=4096&&input<=MaxInput&&
        read>=MaxInput&&read<=MaxRead&&output>=4096&&output<=MaxOutput&&timeout>=50&&timeout<=2000;}
};
inline const char *process(const char *name){
    if(!name)return nullptr;
    const size_t n=std::strlen(name);if(n>180)return nullptr;
    for(size_t i=0;i<n;++i){const unsigned char c=name[i];if(!((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='-'||c=='_'||c=='.'))return nullptr;}
    if(n<5||std::strcmp(name+n-4,".ips")!=0)return nullptr;
    for(const char *p:{"StreamControl","streamd","TLinkTestHost"}){const size_t k=std::strlen(p);
        if(n>k+5&&std::strncmp(name,p,k)==0&&name[k]=='-')return p;}
    return nullptr;
}
inline bool identifier(const char *s){
    if(!s||std::strlen(s)!=36)return false;
    for(size_t i=0;i<36;++i){if(i==8||i==13||i==18||i==23){if(s[i]!='-')return false;}
        else if(!((s[i]>='0'&&s[i]<='9')||(s[i]>='a'&&s[i]<='f')||(s[i]>='A'&&s[i]<='F')))return false;}
    return true;
}
inline bool fresh(uint64_t created,uint64_t now){return now>=created&&now-created<CatalogMs;}
struct Work {
    size_t visited=0,bytes=0;
    bool visit(size_t limit){if(visited>=limit)return false;++visited;return true;}
    bool admit(size_t n,size_t limit){if(n>limit||bytes>limit-n)return false;bytes+=n;return true;}
};
// A pre-parse structural bound, not a replacement JSON parser. Foundation
// validates syntax/UTF-8. Up to two JSON roots supports Apple's IPS header/body.
inline bool boundedJSON(const uint8_t *p,size_t n){
    if(!p||!n||n>MaxInput)return false;
    size_t depth=0,tokens=0,roots=0;bool quoted=false,escaped=false;
    for(size_t i=0;i<n;++i){const uint8_t c=p[i];
        if(quoted){if(escaped)escaped=false;else if(c=='\\')escaped=true;else if(c=='"')quoted=false;continue;}
        if(c=='"'){quoted=true;if(++tokens>16384)return false;}
        else if(c=='{'||c=='['){if(!depth&&++roots>2)return false;if(++depth>32||++tokens>16384)return false;}
        else if(c=='}'||c==']'){if(!depth)return false;--depth;}
        else if(c==','||c==':'){if(++tokens>16384)return false;}
    }
    return roots&&!depth&&!quoted;
}
inline std::atomic<unsigned> &pending(){static std::atomic<unsigned> n{0};return n;}
class Admission {
    bool held_=false;
public:
    Admission(){unsigned n=pending().load();while(n<2)if(pending().compare_exchange_weak(n,n+1)){held_=true;break;}}
    ~Admission(){if(held_)pending().fetch_sub(1);}
    explicit operator bool()const{return held_;}
    Admission(const Admission &)=delete;Admission &operator=(const Admission &)=delete;
};
}
#endif
