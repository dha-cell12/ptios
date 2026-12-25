#ifndef TH_SETTINGS_CANDIDATE_POLICY_H
#define TH_SETTINGS_CANDIDATE_POLICY_H
#include <cmath>
#include <cstdint>
#include "../../shared/TLinkSettingMutation.h"

// Main-thread-owned TestHost state only. It is not a production permission or
// qualification record. A receipt is never used as independent device proof.
namespace THSettingsCandidate {
inline std::atomic<uint64_t> &owners(){static std::atomic<uint64_t> value{0};return value;}
inline uint64_t allocateOwner(){uint64_t n=owners().load();while(n<UINT64_MAX)if(owners().compare_exchange_weak(n,n+1))return n+1;return 0;}
enum class Phase {Idle,Captured,Applying,Owned,Restoring,Done,External,Uncertain,Closed};
inline const char *name(Phase phase){switch(phase){
    case Phase::Captured:return "captured";case Phase::Applying:return "applying";case Phase::Owned:return "restore_pending";
    case Phase::Restoring:return "restoring";case Phase::Done:return "restored_reported";case Phase::External:return "external_change_preserved";
    case Phase::Uncertain:return "uncertain_manual_review";case Phase::Closed:return "closed_without_further_write";default:return "not_started";
}}
inline bool same(double a,double b){return TLinkSettingMutation::level(a)&&TLinkSettingMutation::level(b)&&std::fabs(a-b)<=TLinkSettingMutation::GuardTolerance;}
struct Plan {uint64_t owner=0,epoch=0;bool restore=false;double value=NAN,expected=NAN;};
struct Facts {
    bool valid=false,attempted=false,accepted=false,matched=false,external=false;
    double before=NAN,after=NAN;
};
struct Policy {
    const uint64_t owner=allocateOwner();
    uint64_t epoch=1;
    Phase phase=Phase::Idle;
    bool authorized=false,foreground=false,attention=false;
    double original=NAN,ownedAfter=NAN;
    Plan active;
    Policy()=default;
    Policy(const Policy &)=delete;Policy &operator=(const Policy &)=delete;
    bool advance(){if(!owner||epoch==UINT64_MAX){authorized=false;attention=true;return false;}++epoch;return true;}
    void authorize(bool value){if(!advance())return;authorized=value&&foreground;}
    void activate(){foreground=true;}
    void revoke(){foreground=false;authorized=false;advance();}
    bool canCapture()const{return owner&&authorized&&foreground&&epoch<UINT64_MAX&&
        (phase==Phase::Idle||phase==Phase::Done||phase==Phase::External||phase==Phase::Closed);}
    bool capture(double first,double second){
        if(!canCapture()||!same(first,second))return false;
        if(!advance())return false;original=second;ownedAfter=NAN;attention=false;phase=Phase::Captured;return true;
    }
    Plan prepare(bool restore,double target)const{
        Plan plan;if(!owner||!authorized||!foreground||epoch==UINT64_MAX)return plan;
        if(restore){if(phase!=Phase::Owned||!TLinkSettingMutation::level(ownedAfter))return plan;
            plan.value=original;plan.expected=ownedAfter;}
        else {if(phase!=Phase::Captured||!std::isfinite(target)||target<0.1||target>0.9||std::fabs(target-original)<0.02)return plan;
            plan.value=target;plan.expected=original;}
        plan.owner=owner;plan.epoch=epoch;plan.restore=restore;return plan;
    }
    bool valid(const Plan &plan)const{
        if(!owner||plan.owner!=owner||!plan.epoch||plan.epoch!=epoch||!authorized||!foreground||epoch==UINT64_MAX)return false;
        if(plan.restore)return phase==Phase::Owned&&same(plan.value,original)&&same(plan.expected,ownedAfter);
        return phase==Phase::Captured&&plan.value>=0.1&&plan.value<=0.9&&std::fabs(plan.value-original)>=0.02&&same(plan.expected,original);
    }
    bool currentMatches(const Plan &plan,double first,double second)const{return valid(plan)&&same(first,second)&&same(second,plan.expected);}
    void preserveExternal(){phase=Phase::External;ownedAfter=NAN;attention=true;authorized=false;advance();}
    bool begin(const Plan &plan,double first,double second,bool intentSaved){
        if(!intentSaved||!currentMatches(plan,first,second))return false;
        active=plan;phase=plan.restore?Phase::Restoring:Phase::Applying;return true;
    }
    bool executing(const Plan &plan)const{return owner&&plan.owner==owner&&plan.owner==active.owner&&authorized&&foreground&&plan.epoch&&plan.epoch==epoch&&plan.epoch==active.epoch&&
        plan.restore==active.restore&&(phase==Phase::Applying||phase==Phase::Restoring);}
    void finish(const Plan &plan,const Facts &facts,double observedFirst,double observedSecond){
        if(!owner||plan.owner!=owner||plan.owner!=active.owner||plan.epoch!=active.epoch||plan.restore!=active.restore||
            (phase!=Phase::Applying&&phase!=Phase::Restoring))return;
        const bool live=executing(plan);
        if(!facts.valid||(facts.accepted&&!facts.attempted)||(facts.matched&&!facts.accepted)){phase=Phase::Uncertain;attention=true;ownedAfter=NAN;}
        else if(!facts.attempted){
            if(facts.external)preserveExternal();else phase=plan.restore?Phase::Owned:Phase::Captured;
        }else if(live&&facts.accepted&&facts.matched&&same(facts.before,plan.expected)&&
            TLinkSettingMutation::level(facts.after)&&std::fabs(facts.after-plan.value)<=0.01&&
            same(observedFirst,observedSecond)&&same(observedSecond,facts.after)){
            if(plan.restore){phase=Phase::Done;ownedAfter=NAN;attention=false;}
            else {phase=Phase::Owned;ownedAfter=observedSecond;attention=true;}
        }else {phase=Phase::Uncertain;attention=true;ownedAfter=NAN;}
        active={};advance();
    }
    void close(){
        attention=attention||phase==Phase::Owned||phase==Phase::Applying||phase==Phase::Restoring||phase==Phase::Uncertain;
        phase=Phase::Closed;ownedAfter=NAN;active={};authorized=false;advance();
    }
};
}
#endif
