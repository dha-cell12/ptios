#include "../shared/jsruntime/TLinkJSStorageRemovalCore.h"
#include <cassert>
#include <cstdio>
#include <stdexcept>

namespace R=TLinkJSSDK::StorageRemoval;
static const R::Owner owner{"session-1","run-1",7};
static R::Expected object(uint64_t key=1){
    R::Expected out;
    out.objectKey=key;out.parentDevice=8;out.parentInode=9;out.parentGeneration=17;out.providerGeneration=23;
    out.uid=501;out.mode=0600;
    out.stamp.device=8;out.stamp.inode=100+key;out.stamp.size=12;
    out.stamp.mtimeSec=5;out.stamp.ctimeSec=6;out.stamp.mtimeNs=123;out.stamp.ctimeNs=456;
    out.stamp.regular=true;out.stamp.singleLink=true;out.stamp.nonnegativeSize=true;
    assert(out.valid());return out;
}
static uint64_t issue(R::Run &run,uint64_t now=100,R::Expected expected=object()){
    uint64_t token=0;
    assert(run.recordPublished(owner,{expected,true},now,token)==R::Code::OK&&token);
    return token;
}
static void expect(R::Result result,R::Code code,R::Effect effect=R::Effect::None){
    assert(result.code==code&&result.effect==effect&&!result.retryable);
}
// This is a deterministic stand-in for a FUTURE independent atomic store.
// The comparison and mutation are one primitive; replacement is injected
// immediately before that primitive, not a path/fstatat/unlink simulation.
struct AtomicFixture {
    R::Expected present=object(),removedObject{};
    R::Code stopCode=R::Code::OK;
    uint64_t now=100,generation=23;
    unsigned attempts=0,removed=0;
    bool exists=true;
    std::function<void()> beforeCommit,atAtomicBoundary,afterEffect;
    R::Commit retained;
    R::Provider provider(){
        R::Provider out;out.guarantee=R::Guarantee::AtomicExpectedObject;
        out.currentGeneration=[this]{return generation;};
        out.atomicCompareAndDelete=[this](const R::Expected &expected,const R::Commit &commit){
            ++attempts;retained=commit;
            if(beforeCommit)beforeCommit();
            if(commit()!=R::Code::OK)return R::ProviderOutcome::Refused;
            if(atAtomicBoundary)atAtomicBoundary();
            if(!exists||!R::sameExpected(expected,present)||generation!=expected.providerGeneration)
                return R::ProviderOutcome::Mismatch;
            // Exact expected identity and stamp are still current.
            removedObject=present;exists=false;++removed;
            if(afterEffect)afterEffect();
            return R::ProviderOutcome::Removed;
        };
        return out;
    }
    R::Result invoke(R::Run &run,uint64_t token,const R::Provider &provider,const R::Owner &who=owner){
        return run.remove(who,token,provider,[this]{return stopCode;},[this]{return now;});
    }
};
static void admission(){
    R::Run run(owner);uint64_t token=99;
    auto value=object();
    assert(run.recordPublished(owner,{value,false},100,token)==R::Code::Invalid&&!token);
    value.mode=0644;assert(run.recordPublished(owner,{value,true},100,token)==R::Code::Invalid&&!token);
    value=object();value.stamp.singleLink=false;
    assert(run.recordPublished(owner,{value,true},100,token)==R::Code::Invalid&&!token);
    value=object();value.parentGeneration=0;
    assert(run.recordPublished(owner,{value,true},100,token)==R::Code::Invalid&&!token);
    R::Owner foreign=owner;++foreign.generation;
    assert(run.recordPublished(foreign,{object(),true},100,token)==R::Code::OwnerMismatch&&!token);
    token=issue(run);
    uint64_t duplicate=0;assert(run.recordPublished(owner,{object(),true},101,duplicate)==R::Code::Invalid&&!duplicate);
    AtomicFixture store;store.now=101;
    auto provider=store.provider();
    provider.guarantee=R::Guarantee::None;
    expect(store.invoke(run,token,provider),R::Code::Unsupported);
    assert(store.attempts==0&&store.removed==0&&store.exists);
    provider=store.provider();
    expect(store.invoke(run,token,provider,foreign),R::Code::OwnerMismatch);
    R::Run other(owner);
    assert(issue(other,101)!=token);
    expect(store.invoke(other,token,provider),R::Code::OwnerMismatch);
    std::thread thread([&]{expect(store.invoke(run,token,provider),R::Code::OwnerMismatch);});thread.join();
    expect(store.invoke(run,token,provider),R::Code::OK,R::Effect::Removed);
    assert(store.attempts==1&&store.removed==1&&!store.exists&&R::sameExpected(store.removedObject,object()));
    expect(store.invoke(run,token,provider),R::Code::Consumed);assert(store.attempts==1);
    assert(store.retained()==R::Code::OwnerMismatch);
}
static void attacks(){
    // Replacement after the last owner check must survive, not even move.
    for(unsigned mode=0;mode<6;++mode){
        R::Run run(owner);const auto token=issue(run);
        AtomicFixture store;
        store.atAtomicBoundary=[&]{
            if(mode==0)store.present=object(2);
            if(mode==1)++store.present.parentGeneration;
            if(mode==2)++store.present.stamp.ctimeNs;
            if(mode==3)store.present.stamp.singleLink=false;
            if(mode==4)store.present.stamp.regular=false;
            if(mode==5)++store.present.parentInode;
        };
        expect(store.invoke(run,token,store.provider()),R::Code::Stale);
        assert(store.exists&&store.attempts==1&&store.removed==0);
        expect(store.invoke(run,token,store.provider()),R::Code::Consumed);
    }
    {
        R::Run run(owner);const auto token=issue(run);
        AtomicFixture store;store.generation=24;
        expect(store.invoke(run,token,store.provider()),R::Code::Stale);
        store.generation=23;
        expect(store.invoke(run,token,store.provider()),R::Code::Stale);assert(store.attempts==0);
    }
    {
        R::Run run(owner);const auto token=issue(run);
        AtomicFixture store;store.exists=false;
        expect(store.invoke(run,token,store.provider()),R::Code::Stale);assert(store.removed==0);
    }
}
static void lifecycle(){
    {
        R::Run run(owner);const auto token=issue(run);
        AtomicFixture store;store.stopCode=R::Code::Cancelled;
        expect(store.invoke(run,token,store.provider()),R::Code::Cancelled);assert(store.attempts==0);
        store.stopCode=R::Code::OK;
        store.beforeCommit=[&]{store.stopCode=R::Code::Revoked;};
        expect(store.invoke(run,token,store.provider()),R::Code::Revoked);
        assert(store.exists&&store.attempts==1&&!store.removed);
        expect(store.invoke(run,token,store.provider()),R::Code::Consumed);
    }
    {
        R::Run run(owner);const auto token=issue(run);
        AtomicFixture store;
        store.beforeCommit=[&]{store.now+=R::OperationBudget;};
        expect(store.invoke(run,token,store.provider()),R::Code::Timeout);
        assert(store.exists&&!store.removed);
    }
    {
        R::Run run(owner);const auto token=issue(run);
        AtomicFixture store;store.afterEffect=[&]{store.stopCode=R::Code::Revoked;};
        expect(store.invoke(run,token,store.provider()),R::Code::OutcomeUncertain,R::Effect::MaybeRemoved);
        assert(store.removed==1);expect(store.invoke(run,token,store.provider()),R::Code::Consumed);
    }
    {
        R::Run run(owner);const auto token=issue(run);
        AtomicFixture store;
        store.beforeCommit=[&]{run.close();};
        expect(store.invoke(run,token,store.provider()),R::Code::Cancelled);
        assert(store.exists&&!store.removed);
    }
    {
        R::Run run(owner);const auto token=issue(run);
        AtomicFixture store;store.now+=R::ReceiptTTL;
        expect(store.invoke(run,token,store.provider()),R::Code::Expired);
        expect(store.invoke(run,token,store.provider()),R::Code::Expired);
        assert(!store.attempts);
    }
    {
        R::Run run(owner);
        for(size_t i=0;i<R::MaxReceipts;++i)issue(run,100,object(i+1));
        uint64_t token=0;
        assert(run.recordPublished(owner,{object(R::MaxReceipts+1),true},100,token)==R::Code::Busy&&!token);
    }
}
static void contractFaults(){
    R::Commit retained;
    {
        R::Run run(owner);const auto token=issue(run);
        AtomicFixture store;auto provider=store.provider();
        provider.atomicCompareAndDelete=[&](const R::Expected &,const R::Commit &commit){
            retained=commit;return R::ProviderOutcome::Removed; // Claimed effect without authorization.
        };
        expect(store.invoke(run,token,provider),R::Code::OutcomeUncertain,R::Effect::MaybeRemoved);
        expect(store.invoke(run,token,provider),R::Code::Consumed);
    }
    // Retained guard cannot dereference a dead owner/run.
    assert(retained()==R::Code::OwnerMismatch);
    {
        R::Run run(owner);const auto token=issue(run);
        AtomicFixture store;auto provider=store.provider();
        provider.atomicCompareAndDelete=[](const R::Expected &,const R::Commit &commit){
            assert(commit()==R::Code::OK&&commit()==R::Code::Consumed);
            return R::ProviderOutcome::Removed;
        };
        expect(store.invoke(run,token,provider),R::Code::OutcomeUncertain,R::Effect::MaybeRemoved);
    }
    {
        R::Run run(owner);const auto token=issue(run);
        AtomicFixture store;auto provider=store.provider();
        provider.atomicCompareAndDelete=[](const R::Expected &,const R::Commit &commit)->R::ProviderOutcome{
            assert(commit()==R::Code::OK);throw std::runtime_error("ambiguous outcome");
        };
        expect(store.invoke(run,token,provider),R::Code::OutcomeUncertain,R::Effect::MaybeRemoved);
    }
}
int main(){
    admission();attacks();lifecycle();contractFaults();
    puts("SDK v2 removal prerequisite: owned one-use receipts, exact atomic provider only, replacement preserved, stale/stop/uncertain fail closed.");
}
