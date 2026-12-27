#pragma once
#include "TLinkTouchPayload.h"
#include "jsruntime/TLinkJSTouchCore.h"
#include <limits>
#include <mutex>
#include <utility>
#include <functional>

namespace TLinkJSSDK { namespace Touch {
// Retire the Create-rule parent if native dispatch throws. Normal paths retain
// their existing explicit CFRelease; no allocation or retry is introduced.
template<class Function> class DispatchRetirement {
    Function release_;
    bool armed_=true;
public:
    explicit DispatchRetirement(Function release):release_(std::move(release)){}
    DispatchRetirement(DispatchRetirement &&other):release_(std::move(other.release_)),armed_(other.armed_){other.armed_=false;}
    DispatchRetirement(const DispatchRetirement &)=delete;
    DispatchRetirement &operator=(const DispatchRetirement &)=delete;
    ~DispatchRetirement(){if(armed_)release_();}
    void disarm(){armed_=false;}
};
template<class Function> DispatchRetirement<Function> retireDispatch(Function release){return DispatchRetirement<Function>(std::move(release));}
class InputBroker;
inline InputBroker *&activeInputFrame(){static thread_local InputBroker *broker=nullptr;return broker;}
struct InputClaim {
    InputBroker *broker=nullptr;Owner owner;uint64_t lease=0;
    const std::function<Code()> *dispatchGate=nullptr;Code *rejected=nullptr;
};
inline InputClaim &inputClaim(){static thread_local InputClaim claim;return claim;}
inline bool permitDispatch(){
    const auto &claim=inputClaim();if(!claim.dispatchGate)return true;
    const Code code=(*claim.dispatchGate)();if(code==Code::OK)return true;
    if(claim.rejected)*claim.rejected=code;
    return false;
}
inline Delivery *&dispatchCapture(){static thread_local Delivery *capture=nullptr;return capture;}
inline void recordDispatch(Delivery delivery){if(dispatchCapture())*dispatchCapture()=delivery;}
template<class Function> Delivery observeDispatch(Function emit){
    Delivery result=Delivery::Rejected;
    struct Scope {Delivery *prior;~Scope(){dispatchCapture()=prior;}} scope{dispatchCapture()};
    dispatchCapture()=&result;
    const bool accepted=emit();
    return accepted?(result==Delivery::Accepted?Delivery::Accepted:Delivery::Uncertain):result;
}
class InputClaimScope {
    InputClaim previous_;
public:
    InputClaimScope(InputBroker &broker,const Owner &owner,uint64_t lease,
        const std::function<Code()> *gate=nullptr,Code *rejected=nullptr):previous_(inputClaim()){
        inputClaim()={&broker,owner,lease,gate,rejected};
    }
    ~InputClaimScope(){inputClaim()=previous_;}
    InputClaimScope(const InputClaimScope &)=delete;
    InputClaimScope &operator=(const InputClaimScope &)=delete;
};

// One instance per injecting process, shared by every producer. It reserves the
// entire injector while an SDK batch owns a lease: HID parent frames include
// other active fingers, so disjoint finger masks are not sufficient isolation.
class InputBroker {
    std::mutex mutex_;
    Owner owner_;
    uint64_t lease_=0,sequence_=0;
    uint32_t fingers_=0,primary_=0,uncertain_=0,auxiliary_=0,auxUncertain_=0;
    size_t auxiliaryCalls_=0;
    bool unknownAuxiliary_=false;
    bool owns(const Owner &owner,uint64_t lease)const{return lease&&lease==lease_&&same(owner,owner_);}
public:
    InputBroker()=default;
    InputBroker(const InputBroker &)=delete;
    InputBroker &operator=(const InputBroker &)=delete;
    class Configuration {
        std::unique_lock<std::mutex> lock_;
        bool allowed_=false;
    public:
        explicit Configuration(InputBroker &broker,bool write=true):lock_(broker.mutex_,std::defer_lock){
            if(activeInputFrame())return;
            lock_.lock();allowed_=!write||!broker.lease_;
        }
        explicit operator bool()const{return allowed_;}
        Configuration(const Configuration &)=delete;
        Configuration &operator=(const Configuration &)=delete;
    };
    Code acquire(const Owner &owner,uint32_t fingers,uint64_t &lease){
        lease=0;if(activeInputFrame())return Code::Busy;
        std::unique_lock<std::mutex> lock(mutex_,std::try_to_lock);
        if(!lock)return Code::Busy; // Admission never waits for a foreign HID dispatch.
        if(!owner.valid())return Code::OwnerMismatch;
        if(!fingers||(fingers&~uint32_t(1023)))return Code::InvalidArgument;
        if(lease_||primary_||uncertain_||auxiliary_||auxUncertain_||auxiliaryCalls_||unknownAuxiliary_)return Code::Busy;
        if(sequence_==std::numeric_limits<uint64_t>::max())return Code::BackendUnavailable;
        owner_=owner;fingers_=fingers;lease_=++sequence_;lease=lease_;return Code::OK;
    }
    // Native recording playback only; SDK acquire remains restricted to 0..9.
    Code acquireRecording(const Owner &owner,uint32_t fingers,uint64_t &lease){
        lease=0;if(activeInputFrame())return Code::Busy;
        std::unique_lock<std::mutex> lock(mutex_,std::try_to_lock);
        if(!lock)return Code::Busy; // Admission never waits for a foreign HID dispatch.
        if(!owner.valid())return Code::OwnerMismatch;
        if(!fingers||(fingers&~uint32_t((1u<<kTLinkTouchMaxFingerCount)-1u)))return Code::InvalidArgument;
        if(lease_||primary_||uncertain_||auxiliary_||auxUncertain_||auxiliaryCalls_||unknownAuxiliary_)return Code::Busy;
        if(sequence_==std::numeric_limits<uint64_t>::max())return Code::BackendUnavailable;
        owner_=owner;fingers_=fingers;lease_=++sequence_;lease=lease_;return Code::OK;
    }
    Code check(const Owner &owner,uint64_t lease){
        if(activeInputFrame())return Code::Busy;
        std::lock_guard<std::mutex> lock(mutex_);
        if(!owns(owner,lease))return Code::OwnerMismatch;
        return uncertain_?Code::OutcomeUncertain:Code::OK;
    }
    bool release(const Owner &owner,uint64_t lease){
        if(activeInputFrame())return false;
        std::lock_guard<std::mutex> lock(mutex_);
        if(!owns(owner,lease)||primary_||uncertain_)return false;
        lease_=0;owner_={};fingers_=0;return true;
    }
    // The native injector holds this guard from validation through state commit
    // and dispatch. Never call back into the broker while holding this guard.
    class Frame {
        InputBroker &broker_;
        std::unique_lock<std::mutex> lock_;
        uint32_t next_=0,touched_=0,ups_=0;
        bool allowed_=false,attempted_=false,committed_=false;
    public:
        Frame(InputBroker &broker,const TLinkTouchPoint *points,int count):broker_(broker),lock_(broker.mutex_,std::defer_lock){
            if(activeInputFrame()||!TLinkValidateTouchFrame(points,count))return;
            lock_.lock();
            activeInputFrame()=&broker;
            const auto &claim=inputClaim();
            const bool sdk=claim.broker!=nullptr;
            if(sdk){
                if(claim.broker!=&broker||!broker.owns(claim.owner,claim.lease))return;
                for(int i=0;i<count;++i)if(!(broker.fingers_&(uint32_t(1)<<points[i].index)))return;
            }else if(broker.lease_)return;
            next_=broker.primary_;
            for(int i=0;i<count;++i){
                const auto &p=points[i];const uint32_t bit=uint32_t(1)<<p.index;touched_|=bit;
                if(p.type==0){next_&=~bit;ups_|=bit;}
                else {next_|=bit;ups_&=~bit;}
            }
            // After an uncertain dispatch, only an owned UP may resolve it.
            if(sdk&&(broker.uncertain_&touched_&~ups_))return;
            allowed_=true;
        }
        explicit operator bool()const{return allowed_;}
        void dispatching(){if(allowed_)attempted_=true;}
        // Only a dispatcher that guarantees no call/delivery may use this.
        void notDispatched(){attempted_=false;}
        void commit(){
            if(!allowed_||!attempted_)return;
            broker_.primary_=next_;broker_.uncertain_&=~ups_;committed_=true;
        }
        ~Frame(){
            if(attempted_&&!committed_){
                // A partially committed DOWN/UP cannot free a finger. A later
                // accepted UP for the same lease can resolve this uncertainty.
                broker_.primary_|=next_;broker_.uncertain_|=touched_;
            }
            if(lock_.owns_lock())activeInputFrame()=nullptr;
        }
        Frame(const Frame &)=delete;
        Frame &operator=(const Frame &)=delete;
    };
    // The auxiliary diagnostic injector has its own state and sleeps between
    // frames. Reserve admission for its entire call without holding a mutex
    // through that sleep. Keyboard/hardware-key events do not use this scope.
    class Auxiliary {
        InputBroker &broker_;
        bool allowed_=false;
        void update(int finger,int type,bool accepted){
            if(!allowed_)return;
            std::lock_guard<std::mutex> lock(broker_.mutex_);
            if(finger<0||finger>=kTLinkTouchMaxFingerCount){broker_.unknownAuxiliary_=true;return;}
            const uint32_t bit=uint32_t(1)<<finger;
            if(!accepted){broker_.auxiliary_|=bit;broker_.auxUncertain_|=bit;}
            else if(type==0){broker_.auxiliary_&=~bit;broker_.auxUncertain_&=~bit;}
            else broker_.auxiliary_|=bit;
        }
    public:
        explicit Auxiliary(InputBroker &broker):broker_(broker){
            if(activeInputFrame())return;
            std::lock_guard<std::mutex> lock(broker.mutex_);
            if(broker.lease_||inputClaim().broker||broker.auxiliaryCalls_==std::numeric_limits<size_t>::max())return;
            ++broker.auxiliaryCalls_;allowed_=true;
        }
        explicit operator bool()const{return allowed_;}
        void dispatching(int finger){update(finger,0,false);}
        void committed(int finger,int type){update(finger,type,true);}
        ~Auxiliary(){if(allowed_){std::lock_guard<std::mutex> lock(broker_.mutex_);--broker_.auxiliaryCalls_;}}
        Auxiliary(const Auxiliary &)=delete;
        Auxiliary &operator=(const Auxiliary &)=delete;
    };
};
// External inline local static: one object across the process's translation
// units, not one independent SDK mutex per source file or per run.
inline InputBroker &processInputBroker(){static InputBroker broker;return broker;}
}}
