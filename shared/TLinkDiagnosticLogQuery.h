#ifndef TLINK_DIAGNOSTIC_LOG_QUERY_H
#define TLINK_DIAGNOSTIC_LOG_QUERY_H
#include <atomic>
#include <cstddef>
#include <cstdint>
namespace TLinkDiagnosticLogQuery {
constexpr uint64_t MaxEpoch=9007199254740991ULL;
constexpr size_t EnvelopeBytes=2048,MaxLineUnits=1024;
enum class Severity {Any,Unknown,Debug,Info,Notice,Warning,Error,Fault};
struct Options {
    size_t maxLines=100,maxBytes=16384,maxScanLines=256;
    uint64_t sinceMs=0,untilMs=MaxEpoch,timeoutMs=100;
    Severity severity=Severity::Any;
    bool valid()const{return maxLines>=1&&maxLines<=200&&maxBytes>=EnvelopeBytes&&maxBytes<=65536&&
        maxScanLines>=1&&maxScanLines<=512&&timeoutMs>=1&&timeoutMs<=250&&sinceMs<=untilMs&&untilMs<=MaxEpoch&&unsigned(severity)<=unsigned(Severity::Fault);}
};
inline bool match(const Options &o,Severity severity,bool timeKnown,uint64_t time){
    if(o.severity!=Severity::Any&&o.severity!=severity)return false;
    if(!timeKnown)return o.sinceMs==0&&o.untilMs==MaxEpoch;
    return time>=o.sinceMs&&time<=o.untilMs;
}
inline void add(uint64_t &value,uint64_t count=1){value=count>UINT64_MAX-value?UINT64_MAX:value+count;}
class Output {
    size_t used_=EnvelopeBytes,rows_=0;Options options_;
public:
    explicit Output(const Options &o):options_(o){}
    bool admit(size_t encoded){
        if(!options_.valid()||rows_>=options_.maxLines||used_>options_.maxBytes||encoded>=options_.maxBytes-used_)return false;
        used_+=encoded+1;++rows_;return true;
    }
    size_t rows()const{return rows_;}
    size_t used()const{return used_;}
};
inline std::atomic<unsigned> &pending(){static std::atomic<unsigned> value{0};return value;}
class Admission {
    bool active_=false;
public:
    Admission(){unsigned n=pending().load();while(n<2)if(pending().compare_exchange_weak(n,n+1)){active_=true;break;}}
    ~Admission(){if(active_)pending().fetch_sub(1);}
    explicit operator bool()const{return active_;}
    Admission(const Admission &)=delete;Admission &operator=(const Admission &)=delete;
};
}
#endif
