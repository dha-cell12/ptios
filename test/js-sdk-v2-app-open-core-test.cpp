#include "../shared/jsruntime/TLinkJSAppOpenCore.h"
#include <atomic>
#include <cassert>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <mutex>
#include <thread>

namespace O=TLinkJSSDK::AppOpen;
using O::Code;
using O::Endpoint;
using O::Plan;
using O::Result;
using O::Owner;
using O::Platform;

namespace {
const Plan target{"com.apple.calculator"};
const auto allowed=[] {return Code::OK;};

struct Fixture : std::enable_shared_from_this<Fixture> {
    enum Mode {Success,Refused,CancelledBefore,TimeoutBefore,AttemptFailed,Throw,ThrowBefore,
        EmptySuccess,FalseAttempt,RevokeBefore,RevokeAfter,ReplaceAfter,DoubleCommit};
    std::atomic<Mode> mode{Success};
    std::atomic<Code> support{Code::OK},authority{Code::OK};
    std::atomic<unsigned> calls{0},effects{0},sequence{0};
    std::atomic<uint64_t> now{1000};
    std::thread::id invokingThread=std::this_thread::get_id();
    std::shared_ptr<TLinkNativeBudget> expectedBudget;
    Endpoint endpoint(){
        const auto self=shared_from_this();
        Endpoint value;value.platform=Platform::Rootfull;
        value.support=[self]{return self->support.load();};
        value.authorize=[self]{return self->authority.load();};
        value.launch=[self](const Owner &owner,const Plan &plan,const O::Stop &check,const O::Stop &commit)->Result {
            assert(std::this_thread::get_id()!=self->invokingThread);
            assert(TLinkCurrentNativeBudget()==self->expectedBudget);
            assert(owner.valid()&&owner.runId=="app-open-test"&&plan.bundleId==target.bundleId);
            assert(check()==Code::OK);
            ++self->calls;self->sequence.store(owner.sequence);
            const auto mode=self->mode.load();
            if(mode==RevokeBefore){
                self->authority.store(Code::LicenseRequired);
                const auto gate=commit();assert(gate==Code::LicenseRequired);return {gate,false};
            }
            if(mode!=Refused&&mode!=CancelledBefore&&mode!=TimeoutBefore&&mode!=EmptySuccess&&mode!=FalseAttempt&&mode!=ThrowBefore){
                assert(commit()==Code::OK);++self->effects;
            }
            switch(mode){
                case Success:return {Code::OK,true};
                case Refused:return {Code::Busy,false};
                case CancelledBefore:return {Code::Cancelled,false};
                case TimeoutBefore:return {Code::Timeout,false};
                case AttemptFailed:return {Code::BackendUnavailable,true};
                case Throw:case ThrowBefore:throw 7;
                case EmptySuccess:return {Code::OK,false};
                case FalseAttempt:return {Code::OK,true};
                case RevokeBefore:return {Code::LicenseRequired,false};
                case RevokeAfter:self->authority.store(Code::LicenseRequired);return {Code::OK,true};
                case ReplaceAfter:O::installEndpoint(self->endpoint());return {Code::OK,true};
                case DoubleCommit:assert(commit()!=Code::OK);return {Code::OK,true};
            }
            return {Code::BackendUnavailable,false};
        };
        return value;
    }
    auto clock(){return [self=shared_from_this()]{return self->now.load();};}
};
static O::ProviderPtr newProvider(){
    auto p=O::nativeProvider("rootfull","native","app-open-test");
    assert(p&&p->ownerValid());return p;
}
static void knownRefusal(const Result &r,Code code){assert(r.code==code&&!r.attempted);}
static void unknown(const Result &r){assert(r.code==Code::OutcomeUncertain&&r.attempted);}

static void waitRetired(){
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(3);
    while(O::workerBusy().load(std::memory_order_acquire)&&std::chrono::steady_clock::now()<deadline)
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    assert(!O::workerBusy().load(std::memory_order_acquire));
}
static void validationAndQuota(){
    auto f=std::make_shared<Fixture>();O::installEndpoint(f->endpoint());
    assert(!O::nativeProvider("rootfull","helper","app-open-test"));
    assert(!O::nativeProvider("trollstore","native","app-open-test"));
    auto p=newProvider();
    assert(p->availability()==Code::OK&&f->calls.load()==0);
    assert(O::valid(target)&&O::valid(Plan{"com.Example-9_test"})&&O::valid(Plan{std::string(255,'a')}));
    assert(O::validRun("A-9_.run")&&!O::validRun("")&&!O::validRun("a/b")&&!O::validRun(std::string(97,'a')));
    for(const auto &bad:{std::string{},std::string(".com.app"),std::string("com.app."),
        std::string("com..app"),std::string("com/app"),std::string("com:app"),
        std::string("com.app?x"),std::string("com.app%FF"),std::string("com app"),
        std::string("com.\\app"),std::string("com.\0app",8),std::string("com.\xc3\xa9"),
        std::string("com.\napp"),std::string(256,'a')}){
        knownRefusal(p->invoke(Plan{bad},allowed,f->clock()),Code::InvalidArgument);
    }
    assert(f->calls.load()==0);
    f->support.store(Code::Unsupported);
    assert(p->availability()==Code::Unsupported);
    knownRefusal(p->invoke(target,allowed,f->clock()),Code::Unsupported);
    f->support.store(Code::OK);f->authority.store(Code::LicenseRequired);
    assert(p->availability()==Code::LicenseRequired);
    knownRefusal(p->invoke(target,allowed,f->clock()),Code::LicenseRequired);
    f->authority.store(Code::OK);
    knownRefusal(p->invoke(target,[]{return Code::Cancelled;},f->clock()),Code::Cancelled);
    std::atomic<unsigned> clockCalls{0};
    knownRefusal(p->invoke(target,allowed,[&]{return clockCalls.fetch_add(1)==0?uint64_t(1000):uint64_t(6000);}),Code::Timeout);
    assert(f->calls.load()==0);
    auto invalid=O::nativeProvider("rootfull","native","bad/run");
    assert(invalid&&!invalid->ownerValid());
    knownRefusal(invalid->invoke(target,allowed,f->clock()),Code::OwnerMismatch);
    assert(f->calls.load()==0);
    static_assert(O::MaxAttempts==8&&O::DispatchCeilingMs==5000,"bounded app-open quota/deadline");
    // A denied worker may consume an admission attempt, but never an effect.
    f->expectedBudget=std::make_shared<TLinkNativeBudget>(std::make_shared<TLinkNativeCancellation>(),0,1024);
    TLinkNativeBudgetScope scope(f->expectedBudget);
    p=newProvider();
    for(unsigned i=1;i<=O::MaxAttempts;++i){
        const auto r=p->invoke(target,allowed,f->clock());
        assert(r.code==Code::OK&&r.attempted&&f->calls.load()==i&&f->effects.load()==i&&f->sequence.load()==i);
    }
    knownRefusal(p->invoke(target,allowed,f->clock()),Code::OutputLimit);
    assert(f->calls.load()==O::MaxAttempts);
    p->close();
    knownRefusal(p->invoke(target,allowed,f->clock()),Code::Cancelled);
}

static void refusalsAndFaults(){
    auto f=std::make_shared<Fixture>();
    for(const auto mode:{Fixture::Refused,Fixture::CancelledBefore,Fixture::TimeoutBefore,Fixture::AttemptFailed,
        Fixture::Throw,Fixture::ThrowBefore,Fixture::EmptySuccess,Fixture::FalseAttempt,Fixture::RevokeBefore,Fixture::RevokeAfter,Fixture::ReplaceAfter,Fixture::DoubleCommit}){
        f->mode.store(mode);f->authority.store(Code::OK);O::installEndpoint(f->endpoint());auto p=newProvider();
        const unsigned prior=f->calls.load(),effects=f->effects.load();
        const auto r=p->invoke(target,allowed,f->clock());
        assert(f->calls.load()==prior+1&&f->sequence.load()==1);
        if(mode==Fixture::Refused)knownRefusal(r,Code::Busy);
        else if(mode==Fixture::CancelledBefore)knownRefusal(r,Code::Cancelled);
        else if(mode==Fixture::TimeoutBefore)knownRefusal(r,Code::Timeout);
        else if(mode==Fixture::ThrowBefore)knownRefusal(r,Code::BackendUnavailable);
        else if(mode==Fixture::RevokeBefore)knownRefusal(r,Code::LicenseRequired);
        else if(mode==Fixture::EmptySuccess||mode==Fixture::FalseAttempt)unknown(r);
        else if(mode==Fixture::DoubleCommit)assert(r.code==Code::OK&&r.attempted);
        else unknown(r);
        const bool attempted=mode!=Fixture::Refused&&mode!=Fixture::CancelledBefore&&mode!=Fixture::TimeoutBefore&&mode!=Fixture::EmptySuccess&&mode!=Fixture::FalseAttempt&&mode!=Fixture::ThrowBefore&&mode!=Fixture::RevokeBefore;
        assert(f->effects.load()==effects+unsigned(attempted));
        // An uncertain effect cannot be retried automatically.
        waitRetired();
        assert(f->calls.load()==prior+1);
    }
    f->mode.store(Fixture::Success);f->authority.store(Code::OK);O::installEndpoint(f->endpoint());auto stale=newProvider();
    O::installEndpoint(f->endpoint());const unsigned prior=f->calls.load();
    knownRefusal(stale->invoke(target,allowed,f->clock()),Code::ContextChanged);
    assert(f->calls.load()==prior);
}

struct Block {
    std::mutex mutex;
    std::condition_variable cv;
    bool entered=false,released=false,returned=false;
    std::atomic<unsigned> calls{0},effects{0};
    std::atomic<uint64_t> now{1000};
    std::atomic<Code> caller{Code::OK};
    Result result;
};
static void blockedWorker(bool expire,bool committed){
    auto block=std::make_shared<Block>();
    Endpoint endpoint;endpoint.platform=Platform::Rootfull;
    endpoint.support=allowed;endpoint.authorize=allowed;
    endpoint.launch=[block,committed](const Owner &owner,const Plan &plan,const O::Stop &check,const O::Stop &commit)->Result{
        assert(owner.valid()&&plan.bundleId==target.bundleId&&check()==Code::OK);
        const unsigned prior=block->calls.fetch_add(1);
        if(prior==0&&committed){assert(commit()==Code::OK);++block->effects;}
        if(prior==0){
            std::unique_lock<std::mutex> lock(block->mutex);
            block->entered=true;block->cv.notify_all();
            // Model a platform transport which ignores cancellation until it
            // returns, independently of whether the original caller survives.
            block->cv.wait(lock,[&]{return block->released;});
        }
        if(prior!=0||!committed){const auto gate=commit();if(gate!=Code::OK)return {gate,false};++block->effects;}
        return {Code::OK,true};
    };
    O::installEndpoint(std::move(endpoint));
    auto first=newProvider(),second=O::nativeProvider("rootfull","native","another-run");
    assert(second&&second->ownerValid());
    const auto clock=[block]{return block->now.load();};
    std::thread waiter([first,block,clock]{
        const auto r=first->invoke(target,[block]{return block->caller.load();},clock);
        std::lock_guard<std::mutex> lock(block->mutex);
        block->result=r;block->returned=true;block->cv.notify_all();
    });
    {
        std::unique_lock<std::mutex> lock(block->mutex);
        assert(block->cv.wait_for(lock,std::chrono::seconds(3),[&]{return block->entered;}));
    }
    assert(block->calls.load()==1);
    knownRefusal(second->invoke(target,allowed,clock),Code::Busy);
    if(expire)block->now.store(6000);
    else block->caller.store(Code::Cancelled);
    {
        std::unique_lock<std::mutex> lock(block->mutex);
        assert(block->cv.wait_for(lock,std::chrono::seconds(3),[&]{return block->returned;}));
        if(committed)unknown(block->result);else knownRefusal(block->result,expire?Code::Timeout:Code::Cancelled);
    }
    waiter.join();first.reset();
    // The global slot is still reserved by the blocked physical worker, even
    // after the original caller timed out/cancelled and relinquished its run.
    knownRefusal(second->invoke(target,allowed,clock),Code::Busy);
    assert(block->calls.load()==1);
    {
        std::lock_guard<std::mutex> lock(block->mutex);
        block->released=true;block->cv.notify_all();
    }
    // Wait for exact worker retirement; never issue retries of the uncertain operation.
    waitRetired();
    const auto next=second->invoke(target,allowed,clock);
    assert(next.code==Code::OK&&next.attempted&&block->calls.load()==2&&block->effects.load()==(committed?2u:1u));
}
}
int main(){
    validationAndQuota();refusalsAndFaults();blockedWorker(true,true);blockedWorker(false,true);blockedWorker(true,false);blockedWorker(false,false);
    puts("SDK v2 AppOpen core PASS: strict bundle and run, support/authority/no effect, quota, exact attempts, replacement, uncertainty, bounded caller timeout/cancel and global worker retirement.");
}
