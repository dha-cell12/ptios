#include "../shared/TLinkSettingMutation.h"
#include <cassert>
#include <cstdio>
#include <limits>
#include <stdexcept>
#include <thread>
#include <vector>
namespace Mutation=TLinkSettingMutation;
struct Backend {
    bool allowed=true,present=true,ignore=false;
    double current=0.25;unsigned reads=0,writes=0,fault=0,drift=0;
    bool qualified(){return allowed;}
    bool available(){if(fault==1)throw 1;return present;}
    double read(){++reads;if((fault==2&&reads==1)||(fault==5&&reads==3))throw 2;
        if((drift==1&&reads==2)||(drift==2&&reads==4))return current+0.1;
        return current;}
    void write(double value){++writes;if(fault==3)throw 3;if(!ignore)current=value;if(fault==4)throw 4;}
};
static Mutation::Request request(){Mutation::Request value;value.setting=Mutation::Setting::Brightness;value.action=Mutation::Action::Set;
    value.value=0.5;value.expected=0.25;return value;}
static Mutation::Stop open(){return Mutation::Stop::None;}
static void policy(){
    for(unsigned n=0;n<100000;++n){Backend backend;backend.current=double(n)/100000;auto value=request();value.expected=backend.current;value.value=1-backend.current;
        auto result=Mutation::run(value,backend,open);assert(result.status==Mutation::Status::Matched&&result.attempted&&result.accepted&&result.readbackMatched);
        const double original=result.before;value.action=Mutation::Action::Restore;value.expected=result.after;value.value=original;backend.reads=0;
        result=Mutation::run(value,backend,open);assert(result.status==Mutation::Status::Matched&&backend.current==original&&backend.writes==2);}
    for(double bad:{std::numeric_limits<double>::quiet_NaN(),std::numeric_limits<double>::infinity(),-1.0,1.0001}){
        Backend backend;auto value=request();value.value=bad;assert(Mutation::run(value,backend,open).status==Mutation::Status::Invalid&&!backend.reads&&!backend.writes);
        value=request();value.expected=bad;assert(Mutation::run(value,backend,open).status==Mutation::Status::Invalid&&!backend.writes);
    }
    {Backend b;b.allowed=false;assert(Mutation::run(request(),b,open).status==Mutation::Status::Unqualified&&!b.reads&&!b.writes);}
    for(auto setting:{Mutation::Setting::AbsoluteVolume,Mutation::Setting::RotationLock,Mutation::Setting::LowPower,Mutation::Setting::Timezone}){
        Backend b;auto value=request();value.setting=setting;value.value=1;value.expected=0;
        const auto result=Mutation::run(value,b,open);assert(result.status==((setting==Mutation::Setting::LowPower||setting==Mutation::Setting::Timezone)?Mutation::Status::ReadOnly:Mutation::Status::Unsupported)&&!b.reads&&!b.writes);
    }
    {Backend b;b.present=false;assert(Mutation::run(request(),b,open).status==Mutation::Status::Unavailable&&!b.writes);}
    {Backend b;b.current=0.7;assert(Mutation::run(request(),b,open).status==Mutation::Status::PreconditionFailed&&!b.writes);}
    {Backend b;b.drift=1;assert(Mutation::run(request(),b,open).status==Mutation::Status::ExternalChange&&!b.writes);}
    {Backend b;b.drift=2;const auto r=Mutation::run(request(),b,open);assert(r.status==Mutation::Status::ReadbackChanged&&r.accepted&&!r.readbackMatched&&b.writes==1);}
    {Backend b;b.ignore=true;const auto r=Mutation::run(request(),b,open);assert(r.status==Mutation::Status::ReadbackMismatch&&r.attempted&&r.accepted&&!r.readbackMatched&&b.writes==1);}
    for(unsigned fault=1;fault<=5;++fault){Backend b;b.fault=fault;const auto r=Mutation::run(request(),b,open);
        assert(r.status==(fault<3?Mutation::Status::ProviderFailed:fault<5?Mutation::Status::WriteUncertain:Mutation::Status::ReadbackUnavailable));
        assert(r.attempted==(fault>=3)&&r.accepted==(fault==5)&&!Mutation::pending());}
    // External changes after the first request must defeat a conditional restore.
    {Backend b;const auto applied=Mutation::run(request(),b,open);assert(applied.readbackMatched);b.current=0.9;b.reads=0;
        auto restore=request();restore.action=Mutation::Action::Restore;restore.value=applied.before;restore.expected=applied.after;
        const auto r=Mutation::run(restore,b,open);assert(r.status==Mutation::Status::PreconditionFailed&&b.current==0.9&&b.writes==1);}
    for(auto reason:{Mutation::Stop::Cancelled,Mutation::Stop::Deadline,Mutation::Stop::OutputLimit})for(unsigned stopAt=1;stopAt<=8;++stopAt){
        Backend b;unsigned checks=0;const auto r=Mutation::run(request(),b,[&]{return ++checks==stopAt?reason:Mutation::Stop::None;});
        assert(r.status==Mutation::stopped(reason,stopAt>=6)&&b.writes==(stopAt>=6?1u:0u)&&r.attempted==(stopAt>=6));
    }
    {Backend b;unsigned calls=0;const auto r=Mutation::run(request(),b,[&]{if(++calls==6)throw 6;return Mutation::Stop::None;});
        assert(r.accepted&&r.attempted&&r.status==Mutation::Status::ReadbackUnavailable&&b.writes==1);}
}
static void concurrency(){
    {Mutation::Admission held;Backend b;assert(held&&Mutation::run(request(),b,open).status==Mutation::Status::Busy&&!b.reads&&!b.writes);}
    std::vector<std::thread> workers;
    for(unsigned n=0;n<8;++n)workers.emplace_back([]{for(unsigned i=0;i<10000;++i){Backend b;auto r=Mutation::run(request(),b,open);
        assert(r.status==Mutation::Status::Matched||r.status==Mutation::Status::Busy);assert(Mutation::pending()<=1);}});
    for(auto &worker:workers)worker.join();assert(!Mutation::pending());
}
int main(){policy();concurrency();puts("S2b1 portable passed: 100k conditional set/restore cycles, invalid/unqualified/unsupported denial, pre/post external changes, accepted vs readback mismatch, setter/provider faults, pre/post-attempt cancel/deadline/output and 80k concurrent admissions; zero final admissions. Simulated backend only.");}
