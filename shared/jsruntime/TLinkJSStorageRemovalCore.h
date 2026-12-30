#pragma once
#include "TLinkJSStorageStatCore.h"
#include <array>
#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <utility>

// Prerequisite only: no production provider or path-based removal API.
namespace TLinkJSSDK { namespace StorageRemoval {
constexpr uint64_t MaxExact=9007199254740991ULL,ReceiptTTL=60000,OperationBudget=5000;
constexpr size_t MaxReceipts=32;
enum class Code {OK,Invalid,OwnerMismatch,Busy,Consumed,Expired,Stale,Unsupported,
    Cancelled,Revoked,Timeout,Refused,OutcomeUncertain,BackendUnavailable};
enum class Effect {None,Removed,MaybeRemoved};
struct Result {Code code=Code::BackendUnavailable;Effect effect=Effect::None;bool retryable=false;};
struct Owner {
    std::string session,run;
    uint64_t generation=0;
    bool valid()const{
        return !session.empty()&&session.size()<=128&&session.find('\0')==std::string::npos&&
            !run.empty()&&run.size()<=128&&run.find('\0')==std::string::npos&&generation&&generation<=MaxExact;
    }
};
inline bool same(const Owner &a,const Owner &b){
    return a.valid()&&b.valid()&&a.session==b.session&&a.run==b.run&&a.generation==b.generation;
}
struct Expected {
    // objectKey and parentGeneration come only from the trusted future store.
    // Neither is a script pathname or a file descriptor number.
    uint64_t objectKey=0,parentDevice=0,parentInode=0,parentGeneration=0,providerGeneration=0;
    uint32_t uid=0,mode=0;
    Storage::StatStamp stamp;
    bool valid()const{
        return objectKey&&objectKey<=MaxExact&&parentInode&&parentGeneration&&parentGeneration<=MaxExact&&
            providerGeneration&&providerGeneration<=MaxExact&&mode==0600&&stamp.valid()&&stamp.device==parentDevice;
    }
};
inline bool sameExpected(const Expected &a,const Expected &b){
    return a.valid()&&b.valid()&&a.objectKey==b.objectKey&&a.parentDevice==b.parentDevice&&
        a.parentInode==b.parentInode&&a.parentGeneration==b.parentGeneration&&a.providerGeneration==b.providerGeneration&&
        a.uid==b.uid&&a.mode==b.mode&&Storage::sameStat(a.stamp,b.stamp);
}
struct Published {
    Expected expected;
    // Native producer asserts this only after verified exclusive publication
    // and final live identity join. Not accepted from any caller/script.
    bool exclusiveCreateVerified=false;
};
using Stop=std::function<Code()>;
using Clock=std::function<uint64_t()>;
using Commit=std::function<Code()>;
enum class Guarantee {None,AtomicExpectedObject};
enum class ProviderOutcome {Refused,Mismatch,Removed,Uncertain};
struct Provider {
    Guarantee guarantee=Guarantee::None;
    std::function<uint64_t()> currentGeneration;
    // Future audited provider must atomically compare the full expected
    // object + parent binding before any unlink/removal. No path fallback,
    // check-then-unlink, quarantine move or advisory-lock assertion.
    // Call commit synchronously just before the atomic primitive; only OK
    // authorizes one attempt. Return Mismatch/Refused only with proof of
    // zero namespace effect. Never retain or replay the commit guard.
    std::function<ProviderOutcome(const Expected &,const Commit &)> atomicCompareAndDelete;
};
inline uint64_t newToken(){
    static std::atomic<uint64_t> sequence{0};
    uint64_t prior=sequence.load(std::memory_order_relaxed);
    while(prior<MaxExact){
        if(sequence.compare_exchange_weak(prior,prior+1,std::memory_order_relaxed))return prior+1;
    }
    return 0;
}
class Run {
    struct Entry {uint64_t token=0,issuedAt=0,expires=0;Expected expected;Code terminal=Code::OK;};
    struct GuardState {
        const std::thread::id thread=std::this_thread::get_id();
        std::atomic<bool> open{true};
        bool attempted=false,allowed=false,duplicate=false;
    };
    const Owner owner_;
    const std::thread::id thread_=std::this_thread::get_id();
    std::atomic<bool> closed_{false};
    std::array<Entry,MaxReceipts> entries_{};
    size_t issued_=0;
    uint64_t lastSeen_=0;
    bool busy_=false;
    bool owns(const Owner &owner)const{return thread_==std::this_thread::get_id()&&same(owner_,owner);}
    bool time(uint64_t now){
        if(now>MaxExact||now<lastSeen_)return false;
        lastSeen_=now;return true;
    }
    Entry *find(uint64_t token){
        for(size_t i=0;i<issued_;++i)if(entries_[i].token==token)return &entries_[i];
        return nullptr;
    }
    static Result refused(Code code){return {code,Effect::None,false};}
    static Result uncertain(){return {Code::OutcomeUncertain,Effect::MaybeRemoved,false};}
public:
    explicit Run(Owner owner):owner_(std::move(owner)){}
    Run(const Run &)=delete;
    Run &operator=(const Run &)=delete;
    void close(){closed_.store(true,std::memory_order_release);}
    Code recordPublished(const Owner &owner,const Published &value,uint64_t now,uint64_t &token){
        token=0;
        if(!owns(owner))return Code::OwnerMismatch;
        if(closed_.load(std::memory_order_acquire))return Code::Cancelled;
        if(busy_)return Code::Busy;
        if(!value.exclusiveCreateVerified||!value.expected.valid()||!time(now)||now>MaxExact-ReceiptTTL)return Code::Invalid;
        if(issued_>=entries_.size())return Code::Busy;
        for(size_t i=0;i<issued_;++i){
            const auto &prior=entries_[i].expected;
            if(prior.providerGeneration==value.expected.providerGeneration&&prior.objectKey==value.expected.objectKey)return Code::Invalid;
        }
        const uint64_t id=newToken();if(!id)return Code::Busy;
        entries_[issued_++]={id,now,now+ReceiptTTL,value.expected,Code::OK};
        token=id;return Code::OK;
    }
    Result remove(const Owner &owner,uint64_t token,const Provider &provider,const Stop &stop,const Clock &clock){
        if(!owns(owner))return refused(Code::OwnerMismatch);
        if(closed_.load(std::memory_order_acquire))return refused(Code::Cancelled);
        if(!token||token>MaxExact||!stop||!clock)return refused(Code::Invalid);
        if(busy_)return refused(Code::Busy);
        Entry *entry=find(token);if(!entry)return refused(Code::OwnerMismatch);
        if(entry->terminal!=Code::OK)return refused(entry->terminal);
        struct BusyScope {bool &busy;~BusyScope(){busy=false;}} scope{busy_};busy_=true;
        try{
            const uint64_t started=clock();
            if(!time(started)||started<entry->issuedAt)return refused(Code::BackendUnavailable);
            if(started>=entry->expires){entry->terminal=Code::Expired;return refused(Code::Expired);}
            const auto check=[&]()->Code{
                if(closed_.load(std::memory_order_acquire))return Code::Cancelled;
                if(!owns(owner))return Code::OwnerMismatch;
                const Code reason=stop();if(reason!=Code::OK)return reason;
                const auto now=clock();
                if(!time(now))return Code::BackendUnavailable;
                if(now>=entry->expires)return Code::Expired;
                if(now-started>=OperationBudget)return Code::Timeout;
                if(!provider.currentGeneration||provider.currentGeneration()!=entry->expected.providerGeneration)return Code::Stale;
                if(closed_.load(std::memory_order_acquire))return Code::Cancelled;
                const Code finalReason=stop();if(finalReason!=Code::OK)return finalReason;
                const uint64_t after=clock();
                if(!time(after))return Code::BackendUnavailable;
                if(after>=entry->expires)return Code::Expired;
                if(after-started>=OperationBudget)return Code::Timeout;
                if(closed_.load(std::memory_order_acquire))return Code::Cancelled;
                return Code::OK;
            };
            const Code initial=stop();if(initial!=Code::OK)return refused(initial);
            if(provider.guarantee!=Guarantee::AtomicExpectedObject||!provider.atomicCompareAndDelete||!provider.currentGeneration)
                return refused(Code::Unsupported);
            Code state=check();if(state!=Code::OK){
                if(state==Code::Stale||state==Code::Expired)entry->terminal=state;
                return refused(state);
            }
            // Permanently consume before invoking the external effect boundary.
            // Even a definitely refused admitted attempt cannot be replayed.
            auto guard=std::make_shared<GuardState>();
            struct CloseGuard {std::shared_ptr<GuardState> value;~CloseGuard(){value->open.store(false,std::memory_order_release);}} closeGuard{guard};
            const Commit commit=[guard,check]()->Code{
                // A retained/stale/foreign-thread callback cannot touch stack
                // state or the Run after its one synchronous operation closes.
                if(guard->thread!=std::this_thread::get_id()||!guard->open.load(std::memory_order_acquire))return Code::OwnerMismatch;
                if(guard->attempted){guard->duplicate=true;return Code::Consumed;}
                guard->attempted=true;
                try{const Code code=check();guard->allowed=code==Code::OK;return code;}
                catch(...){return Code::BackendUnavailable;}
            };
            entry->terminal=Code::Consumed;
            ProviderOutcome outcome;
            try{outcome=provider.atomicCompareAndDelete(entry->expected,commit);}
            catch(...){return uncertain();}
            guard->open.store(false,std::memory_order_release);
            if(guard->duplicate||outcome==ProviderOutcome::Uncertain)return uncertain();
            if(outcome==ProviderOutcome::Removed){
                if(!guard->allowed)return uncertain();
                try{if(check()!=Code::OK)return uncertain();}catch(...){return uncertain();}
                return {Code::OK,Effect::Removed,false};
            }
            if(outcome!=ProviderOutcome::Mismatch&&outcome!=ProviderOutcome::Refused)return uncertain();
            state=check();
            if(state!=Code::OK)return refused(state);
            return refused(outcome==ProviderOutcome::Mismatch?Code::Stale:Code::Refused);
        }catch(...){return refused(Code::BackendUnavailable);}
    }
};
}}
