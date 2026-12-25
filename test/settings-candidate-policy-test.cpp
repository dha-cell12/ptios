#include "../test-host/settings-candidate/THSettingsCandidatePolicy.h"
#include <cassert>
#include <cstdio>
#include <limits>
#include <thread>
#include <vector>
namespace Candidate=THSettingsCandidate;
static Candidate::Facts matched(double before,double after){Candidate::Facts facts;facts.valid=facts.attempted=facts.accepted=facts.matched=true;facts.before=before;facts.after=after;return facts;}
static void capture(Candidate::Policy &policy){policy.activate();policy.authorize(true);assert(policy.capture(0.25,0.25));}
static void cycle(){
    Candidate::Policy policy;assert(!policy.canCapture()&&!policy.prepare(false,0.5).epoch);capture(policy);
    auto set=policy.prepare(false,0.5);assert(policy.valid(set));
    assert(!policy.begin(set,0.25,0.25,false)&&policy.phase==Candidate::Phase::Captured);
    assert(policy.begin(set,0.25,0.25,true)&&policy.executing(set));assert(!policy.begin(set,0.25,0.25,true));
    policy.finish(set,matched(0.25,0.5),0.5,0.5);assert(policy.phase==Candidate::Phase::Owned&&policy.attention);
    assert(!policy.valid(set)&&!policy.canCapture()&&!policy.prepare(false,0.6).epoch);
    auto restore=policy.prepare(true,0);assert(policy.begin(restore,0.5,0.5,true));
    policy.finish(restore,matched(0.5,0.25),0.25,0.25);assert(policy.phase==Candidate::Phase::Done&&!policy.attention);
}
static void faults(){
    for(double n:{std::numeric_limits<double>::quiet_NaN(),-0.1,1.1}){Candidate::Policy p;p.activate();p.authorize(true);assert(!p.capture(n,n));}
    {Candidate::Policy p;p.activate();p.authorize(true);assert(!p.capture(0.2,0.3));}
    {Candidate::Policy a,b;capture(a);capture(b);auto plan=a.prepare(false,0.5);assert(!b.valid(plan)&&!b.begin(plan,0.25,0.25,true));}
    for(unsigned action=0;action<5;++action){Candidate::Policy p;capture(p);const auto plan=p.prepare(false,0.5);
        if(action==0)p.authorize(false);if(action==1)p.revoke();if(action==2)p.close();if(action==3){p.revoke();p.activate();p.authorize(true);}if(action==4){p.close();p.authorize(true);assert(p.capture(0.25,0.25));}
        assert(!p.valid(plan)&&!p.begin(plan,0.25,0.25,true));}
    {Candidate::Policy p;capture(p);for(double target:{0.0,1.0,0.25,0.26,std::numeric_limits<double>::infinity()})assert(!p.prepare(false,target).epoch);}
    {Candidate::Policy p;capture(p);auto plan=p.prepare(false,0.5);assert(!p.currentMatches(plan,0.25,0.35));p.preserveExternal();assert(!p.valid(plan)&&p.phase==Candidate::Phase::External);}
    for(unsigned fault=0;fault<7;++fault){Candidate::Policy p;capture(p);auto plan=p.prepare(false,0.5);assert(p.begin(plan,0.25,0.25,true));
        auto facts=matched(0.25,0.5);double observed=0.5;
        if(fault==0)facts.valid=false;if(fault==1)facts.accepted=false;if(fault==2)facts.matched=false;
        if(fault==3)facts.after=0.7;if(fault==4)observed=0.9;if(fault==5)p.revoke();if(fault==6)facts.attempted=false;
        p.finish(plan,facts,observed,observed);assert(p.phase==Candidate::Phase::Uncertain&&p.attention&&!p.prepare(true,0).epoch);
        p.close();assert(p.attention&&p.phase==Candidate::Phase::Closed);}
    {Candidate::Policy p;capture(p);auto plan=p.prepare(false,0.5);assert(p.begin(plan,0.25,0.25,true));Candidate::Facts denied;denied.valid=true;
        p.finish(plan,denied,0.25,0.25);assert(p.phase==Candidate::Phase::Captured&&!p.attention);}
    {Candidate::Policy p;capture(p);auto set=p.prepare(false,0.5);assert(p.begin(set,0.25,0.25,true));p.finish(set,matched(0.25,0.5),0.5,0.5);
        auto stale=p.prepare(true,0);p.revoke();p.activate();assert(!p.prepare(true,0).epoch);p.authorize(true);assert(!p.valid(stale));
        auto restore=p.prepare(true,0);assert(p.valid(restore)&&!p.currentMatches(restore,0.9,0.9));
        p.preserveExternal();assert(!p.prepare(true,0).epoch);p.activate();p.authorize(true);assert(!p.prepare(true,0).epoch);}
    {Candidate::Policy p;capture(p);p.epoch=UINT64_MAX;p.authorize(true);assert(!p.authorized&&!p.prepare(false,0.5).epoch);}
    const auto owner=Candidate::owners().load();Candidate::owners().store(UINT64_MAX);
    {Candidate::Policy p;p.activate();p.authorize(true);assert(!p.owner&&!p.canCapture());}Candidate::owners().store(owner);
}
int main(){for(unsigned i=0;i<100000;++i)cycle();faults();
    std::vector<std::thread> workers;for(unsigned n=0;n<8;++n)workers.emplace_back([]{for(unsigned i=0;i<10000;++i)cycle();});
    for(auto &worker:workers)worker.join();
    puts("S2b2 policy passed: 100k consent/journal/set/restore lifecycles, owner/epoch isolation, stale confirmations, foreground revocation, no effect without saved intent, uncertainty/external-change refusal, counter faults and 80k independent concurrent controller lifecycles. No device actions.");
}
