#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

namespace TLinkJSSDK { namespace HelperQualification {
constexpr size_t CaseCount=5, MaxLogBytes=128*1024;
constexpr unsigned MaxRepeat=20;
constexpr int CaseTimeoutMs=15000, RequestTimeoutMs=2000;

inline const char *caseName(size_t index){
    static constexpr const char *cases[]={"Runtime","StorageRead","StorageHandle","SystemInfo","Wait"};
    return index<CaseCount?cases[index]:nullptr;
}
inline bool knownCase(const std::string &name){
    for(size_t i=0;i<CaseCount;++i)if(name==caseName(i))return true;
    return false;
}
inline bool uuid(const std::string &value){
    if(value.size()!=36)return false;
    for(size_t i=0;i<value.size();++i){
        const char c=value[i];
        if(i==8||i==13||i==18||i==23){if(c!='-')return false;}
        else if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')||(c>='A'&&c<='F')))return false;
    }
    return true;
}
inline bool repeatCount(const char *text,unsigned &value){
    if(!text||!*text||text[0]=='0')return false;
    unsigned n=0;
    for(size_t i=0;text[i];++i){
        if(i>=2||text[i]<'0'||text[i]>'9')return false;
        n=n*10+static_cast<unsigned>(text[i]-'0');
    }
    if(n==0||n>MaxRepeat)return false;
    value=n;return true;
}
struct Identity {
    std::string helper,session,run;
    bool valid()const{return uuid(helper)&&uuid(session)&&uuid(run);}
    bool equals(const Identity &other)const{return helper==other.helper&&session==other.session&&run==other.run;}
};
struct Snapshot {
    Identity identity;
    std::string state,exitReason,lastError;
    bool parsed=false,worker=false,pending=false,heartbeat=false;
    uint64_t rpc=0,rpcFailed=0,blocked=0,openHandles=0,revocations=0;
};
enum class Decision {Pending,Completed,Rejected};
inline bool terminal(const std::string &state){
    return state=="completed"||state=="failed"||state=="cancelled"||state=="crashed";
}
inline Decision observe(const Identity &expected,const Snapshot &sample,uint64_t revocationBaseline=0){
    if(!expected.valid()||!sample.parsed||!sample.identity.equals(expected)||
        sample.pending||sample.rpc||sample.rpcFailed||sample.blocked||sample.revocations!=revocationBaseline)return Decision::Rejected;
    if(terminal(sample.state)){
        if(sample.worker)return Decision::Pending; // terminal summary/log drain precede worker retirement
        if(sample.state!="completed"||sample.exitReason!="normal"||!sample.lastError.empty()||
            sample.openHandles||sample.heartbeat)return Decision::Rejected;
        return Decision::Completed;
    }
    if(sample.worker&&(sample.state=="starting"||sample.state=="running"||sample.state=="stopping"))
        return Decision::Pending;
    return Decision::Rejected;
}
inline std::string marker(const std::string &name,const std::string &run){
    return "[SDK_V2_TEST_PASS] "+name+" api=2 runtime=rootfull execution=helper run="+run;
}
// Match exact full helper console records, not a marker substring in an
// arbitrary/stale/latest file. The caller validates the summary JSON fields.
inline bool logEvidence(const std::string &name,const std::string &run,const std::string &log,std::string &summary){
    summary.clear();
    if(!knownCase(name)||!uuid(run)||log.empty()||log.size()>MaxLogBytes||log.back()!='\n'||
        log.find('\0')!=std::string::npos||log.find('\r')!=std::string::npos)return false;
    const std::string header=" helper run "+run+" started",expected=marker(name,run),runPrefix="["+run+"][";
    size_t at=0,lines=0,matches=0;
    while(at<log.size()){
        const size_t end=log.find('\n',at);
        if(end==std::string::npos||++lines>128)return false;
        const std::string line=log.substr(at,end-at);at=end+1;
        if(line.empty()||line.front()!='[')return false;
        const size_t dateEnd=line.find(']');
        if(dateEnd==std::string::npos||dateEnd<2||dateEnd>128)return false;
        const std::string content=line.substr(dateEnd+1);
        if(lines==1){if(content!=header)return false;continue;}
        if(content.compare(0,runPrefix.size(),runPrefix)!=0)return false;
        const size_t levelEnd=content.find(']',runPrefix.size());
        if(levelEnd==std::string::npos||levelEnd+1>=content.size()||content[levelEnd+1]!=' ')return false;
        const std::string level=content.substr(runPrefix.size(),levelEnd-runPrefix.size());
        const std::string body=content.substr(levelEnd+2);
        if(level=="summary"){
            if(at!=log.size()||matches!=1||body.empty()||body.size()>4096)return false;
            summary=body;return true;
        }
        if(level!="log"&&level!="info")return false;
        if(body.find("[SDK_V2_TEST_FAIL]")!=std::string::npos)return false;
        if(body.find("[SDK_V2_TEST_PASS]")!=std::string::npos){
            if(level!="log"||body!=expected||++matches!=1)return false;
        }else if(matches!=0)return false; // marker is emitted only at the end of the case
    }
    return false;
}
}}
