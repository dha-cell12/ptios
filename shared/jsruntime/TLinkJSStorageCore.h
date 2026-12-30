#pragma once
#include "TLinkJSContract.h"
#include <atomic>
#include <array>
namespace TLinkJSSDK { namespace Storage {
inline bool readOperation(Operation operation){return operation==Operation::StorageReadText||operation==Operation::StorageReadJSON||operation==Operation::StorageExists||operation==Operation::StorageStat||operation==Operation::StorageSha256;}
inline bool createOperation(Operation operation){return operation==Operation::StorageWriteText||operation==Operation::StorageWriteJSON;}
constexpr unsigned MaxCreateAttempts=32;
class CreateRunQuota {
    std::atomic<unsigned> attempts_{0};
public:
    bool reserve(){unsigned count=attempts_.load();while(count<MaxCreateAttempts){if(attempts_.compare_exchange_weak(count,count+1))return true;}return false;}
    unsigned attempts()const{return attempts_.load();}
};
// Once publication is possible, later cancellation/output loss is never a safe retry.
inline bool uncertainAfterInvocation(bool invoked,bool knownNoPublication){return invoked&&!knownNoPublication;}
// One publication reservation only. Unknown failures never reopen this fence.
class CreatePublicationFence {
    enum class Phase {Idle,Attempted,NotCreated,Created};Phase phase_=Phase::Idle;
public:
    bool begin(){if(phase_!=Phase::Idle)return false;phase_=Phase::Attempted;return true;}
    void provedNoPublication(){if(phase_==Phase::Attempted)phase_=Phase::NotCreated;}
    void committed(){if(phase_==Phase::Attempted)phase_=Phase::Created;}
    bool mayHavePublished()const{return phase_==Phase::Attempted||phase_==Phase::Created;}
    bool created()const{return phase_==Phase::Created;}
};
inline std::atomic<unsigned> &pending(){static std::atomic<unsigned> value{0};return value;}
class Admission {
    bool held_=false;
public:
    Admission(){unsigned count=pending().load();while(count<4){if(pending().compare_exchange_weak(count,count+1)){held_=true;break;}}}
    ~Admission(){if(held_)pending().fetch_sub(1);}
    explicit operator bool()const{return held_;}
    Admission(const Admission &)=delete;Admission &operator=(const Admission &)=delete;
};
constexpr size_t MaxReplyBytes=6*MaxTransferBytes+2048;

constexpr uint64_t MaxHandleToken=9007199254740991ULL;
// A run-local fixed table; lease tokens never repeat during the run.
class HandleSlots {
    std::array<uint64_t,MaxOpenFiles> tokens_{};
    uint64_t issued_=0;
public:
    static constexpr size_t Invalid=MaxOpenFiles;
    size_t reserve(uint64_t &token){
        token=0;if(issued_==MaxHandleToken)return Invalid;
        for(size_t i=0;i<tokens_.size();++i)if(!tokens_[i]){tokens_[i]=token=++issued_;return i;}
        return Invalid;
    }
    size_t find(uint64_t token)const{
        if(token)for(size_t i=0;i<tokens_.size();++i)if(tokens_[i]==token)return i;
        return Invalid;
    }
    bool issued(uint64_t token)const{return token&&token<=issued_;}
    void retire(size_t slot){if(slot<tokens_.size())tokens_[slot]=0;}
};

}}
