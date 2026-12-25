#include "../shared/TLinkAppQueriesBackend.h"
#include <cassert>
#include <cstdio>
#include <functional>
#include <stdexcept>
#include <thread>
namespace A=TLinkAppQueries;
namespace B=TLinkAppQueriesBackend;
static B::Registration registration(std::string bid="test.app",std::string directory="/registry/Test.app"){
    B::Registration r;r.bundleId=bid;r.directory=directory;r.executableName="App";r.primary=true;
    r.directoryStamp={1,2,100,10,1,10,1};r.infoStamp={1,3,200,10,1,10,1};return r;
}
struct Backend {
    unsigned mode=0,lookups=0,processReads=0,pidCalls=0;std::vector<B::Registration> registryRows{::registration()};
    A::Support registry(std::vector<B::Registration> &out,const std::function<bool()> &stop){
        if(stop())return A::Support::Unavailable;if(mode==1)return A::Support::Unsupported;if(mode==2)return A::Support::Unavailable;
        if(mode==3)throw std::runtime_error("registry");out=registryRows;return A::Support::Reported;
    }
    bool pids(std::vector<int64_t> &out,const std::function<bool()> &stop){
        ++pidCalls;if(stop()||mode==4)return false;out={12,12,0,-1,INT64_MAX};
        if(mode==5)out.resize(A::MaxCandidates+1,12);return true;
    }
    bool process(int64_t pid,B::Process &out,const std::function<bool()> &stop){
        ++processReads;if(stop()||mode==6)return false;out={pid,100,"/registry/Test.app/App"};
        if(mode==7)out.path="/registry/Test.app/Helper";
        if(mode==8&&processReads==2)++out.birth;
        if(mode==9&&processReads==2)out.path="/registry/Updated.app/App";
        if(mode==10&&processReads==2)++out.pid;
        if(mode==11)out.birth=0;return true;
    }
    bool registration(const std::string &bid,B::Registration &out,const std::function<bool()> &stop){
        ++lookups;assert(bid=="test.app");if(stop()||mode==12)return false;out=registryRows.front();
        if(mode==13)out.directory="/registry/Updated.app";
        if(mode==14)++out.infoStamp.inode;
        if(mode==15)++out.directoryStamp.ctimeNs;
        if(mode==16)out.bundleId="test.other";
        if(mode==17)out.primary=false;
        if(mode==18)out.executableName="Helper";
        if(mode==19)throw std::runtime_error("registry recheck");return true;
    }
};
static bool live(){return false;}
static void cycle(){Backend b;A::RunningObservation raw;B::collect(b,raw,live);auto result=A::running(raw,64);
    assert(raw.support==A::Support::Reported&&result.apps.size()==1&&result.apps[0].pid==12&&result.apps[0].visibility==A::Visibility::Unknown);
    assert(b.pidCalls==1&&b.processReads==2&&b.lookups==1);
}
static void faults(){
    uint64_t token=99;assert(!B::birthToken(0,0,token)&&token==0);
    assert(!B::birthToken(-1,0,token)&&!B::birthToken(1,-1,token)&&!B::birthToken(1,1000000,token));
    const uint64_t maximum=std::numeric_limits<uint64_t>::max();const int64_t lastSec=int64_t(maximum/1000000),lastMicro=int64_t(maximum%1000000);
    assert(B::birthToken(lastSec,lastMicro,token)&&token==maximum);assert(!B::birthToken(lastSec,lastMicro+1,token)&&token==0);
    assert(!B::birthToken(INT64_MAX,999999,token));
    for(uint64_t n=1;n<=100000;++n){const int64_t seconds=int64_t(n*137),micros=int64_t(n%1000000);
        assert(B::birthToken(seconds,micros,token)&&token==uint64_t(seconds)*1000000+uint64_t(micros));}
    for(unsigned mode=1;mode<=19;++mode){Backend b;b.mode=mode;A::RunningObservation raw;
        bool threw=false;try{B::collect(b,raw,live);}catch(const std::runtime_error &){threw=true;}
        if(mode==3||mode==19){assert(threw);continue;}assert(!threw&&A::running(raw,64).apps.empty());
        if(mode==1)assert(raw.support==A::Support::Unsupported);if(mode==2||mode==4||mode==5)assert(raw.support==A::Support::Unavailable);
    }
    for(unsigned mutation=0;mutation<9;++mutation){Backend b;auto &r=b.registryRows.front();
        switch(mutation){case 0:r.primary=false;break;case 1:r.directory="/registry/One.app/PlugIns/Two.app";break;case 2:r.directory="/registry/../Test.app";break;
            case 3:r.directory="/registry/Extension.appex";break;case 4:r.executableName="../App";break;case 5:r.infoStamp.inode=0;break;
            case 6:r.infoStamp.size=B::MaxInfoBytes+1;break;case 7:r.bundleId="bad/bundle";break;case 8:r.directoryStamp.mtimeNs=1000000000;break;}
        A::RunningObservation raw;B::collect(b,raw,live);assert(A::running(raw,64).apps.empty()&&!b.pidCalls);
    }
    {Backend b;b.registryRows.clear();A::RunningObservation raw;B::collect(b,raw,live);assert(raw.support==A::Support::Reported&&raw.rows.values().empty()&&!b.pidCalls);}
    {Backend b;b.registryRows.resize(A::MaxCandidates+1,registration());A::RunningObservation raw;B::collect(b,raw,live);assert(raw.support==A::Support::Unavailable&&!b.pidCalls);}
    for(unsigned conflict=0;conflict<3;++conflict){Backend b;auto other=registration();
        if(conflict==0)other.bundleId="test.other";if(conflict==1)other.directory="/registry/Other.app";if(conflict==2)++other.infoStamp.inode;
        b.registryRows.push_back(other);A::RunningObservation raw;B::collect(b,raw,live);assert(A::running(raw,64).apps.empty()&&!b.lookups);
    }
    {Backend b;b.registryRows.push_back(registration());A::RunningObservation raw;B::collect(b,raw,live);assert(A::running(raw,64).apps.size()==1);}
    {Backend b;A::RunningObservation raw;B::collect(b,raw,live);assert(A::running(raw,64).apps.size()==1);b.mode=2;B::collect(b,raw,live);assert(raw.support==A::Support::Unavailable&&raw.rows.values().empty()&&A::running(raw,64).apps.empty());}
    for(const std::string &path:{"/registry/PARENT.APP/Child.app","/registry/Helpers/Child.app","/registry/Frameworks/Child.app"})assert(!B::appDirectory(path));
    for(unsigned threshold=1;threshold<32;++threshold){Backend b;A::RunningObservation raw;unsigned checks=0;
        const auto stop=[&]{return ++checks>=threshold;};B::collect(b,raw,stop);assert(b.processReads<=2&&b.lookups<=1);
        if(threshold==1)assert(!b.pidCalls&&!b.lookups&&!b.processReads);
    }
}
int main(){faults();for(unsigned n=0;n<100000;++n)cycle();
    std::vector<std::thread> workers;for(unsigned n=0;n<8;++n)workers.emplace_back([]{for(unsigned i=0;i<10000;++i)cycle();});
    for(auto &worker:workers)worker.join();
    puts("A2b1 backend join passed: 100k registry/process rechecks and 80k independent concurrent queries; bounded source lists, no helper/prefix match, PID/birth/path/update/generation conflicts, registry ambiguity, stop/fault handling and foreground unknown. Portable test only; no device actions.");
}
