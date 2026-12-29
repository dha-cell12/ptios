#pragma once
#include "../TLinkTouchInputBroker.h"
#include <functional>
#include <thread>

namespace TLinkJSSDK { namespace Touch {
struct DriverCallbacks {
    std::function<Code()> admission;
    std::function<bool(double &,double &)> geometry;
    std::function<Delivery(Phase,unsigned,const Point &,bool)> emit;
    std::function<uint64_t()> now;
    // Must retain/enforce the caller's existing absolute deadline and stop.
    std::function<Code(uint64_t)> waitUntil;
    // Final policy/stop check inside the locked dispatcher; it must not read
    // geometry or reenter the broker. Owned cleanup UP intentionally bypasses it.
    std::function<Code()> beforeDispatch;
    // Optional one same-phase parent frame, never two independent dispatches.
    std::function<Delivery(Phase,const Pair &,bool)> emitPair;
};
// Local executor only. The callback adapter must use a broker-guarded numeric
// injector, report actual dispatch admission and never implement per-frame RPC.
class BrokerDriver : public Driver {
    InputBroker &broker_;
    const Owner owner_;
    DriverCallbacks callbacks_;
    const std::thread::id thread_;
    uint64_t lease_=0;
    Code rejected_=Code::BackendUnavailable;
    bool onThread()const{return std::this_thread::get_id()==thread_;}
    bool matches(const Owner &owner,uint64_t lease)const{return onThread()&&same(owner_,owner)&&lease&&lease==lease_;}
public:
    BrokerDriver(InputBroker &broker,Owner owner,DriverCallbacks callbacks):broker_(broker),owner_(owner),callbacks_(std::move(callbacks)),thread_(std::this_thread::get_id()){}
    BrokerDriver(const BrokerDriver &)=delete;
    BrokerDriver &operator=(const BrokerDriver &)=delete;
    Code availability()override{
        if(!onThread()||!owner_.valid())return Code::OwnerMismatch;
        if(!callbacks_.admission||!callbacks_.geometry||!callbacks_.emit||!callbacks_.now||!callbacks_.waitUntil)return Code::BackendUnavailable;
        return callbacks_.admission();
    }
    Owner owner()override{return onThread()?owner_:Owner{};}
    bool geometry(double &w,double &h)override{return availability()==Code::OK&&callbacks_.geometry(w,h);}
    Code check(const Owner &owner,double w,double h)override{
        if(!same(owner_,owner))return Code::OwnerMismatch;
        Code code=availability();if(code!=Code::OK)return code;
        double currentW=0,currentH=0;
        if(!callbacks_.geometry(currentW,currentH))return Code::BackendUnavailable;
        if(w!=currentW||h!=currentH)return Code::ContextChanged;
        return lease_?broker_.check(owner_,lease_):Code::OK;
    }
    Code acquire(const Owner &owner,uint32_t fingers,uint64_t &lease)override{
        lease=0;
        if(!onThread()||!same(owner_,owner))return Code::OwnerMismatch;
        if(lease_)return Code::Busy;
        Code code=availability();if(code!=Code::OK)return code;
        code=broker_.acquire(owner_,fingers,lease_);lease=lease_;return code;
    }
    Delivery emit(const Owner &owner,uint64_t lease,Phase phase,unsigned finger,const Point &point,bool cleanup)override{
        rejected_=Code::BackendUnavailable;
        if(!matches(owner,lease)){rejected_=Code::OwnerMismatch;return Delivery::Rejected;}
        if(!callbacks_.emit||finger>9||(cleanup&&phase!=Phase::Up)){rejected_=Code::InvalidArgument;return Delivery::Rejected;}
        // Cleanup bypasses revoke/cancellation, but never bypasses ownership.
        if(!cleanup){const Code code=availability();if(code!=Code::OK){rejected_=code;return Delivery::Rejected;}}
        const Code status=broker_.check(owner_,lease_);
        if(status!=Code::OK&&!(cleanup&&status==Code::OutcomeUncertain)){rejected_=status;return Delivery::Rejected;}
        InputClaimScope scope(broker_,owner_,lease_,!cleanup&&callbacks_.beforeDispatch?&callbacks_.beforeDispatch:nullptr,&rejected_);
        return callbacks_.emit(phase,finger,point,cleanup);
    }
    bool atomicPairs()override{return onThread()&&bool(callbacks_.emitPair);}
    Delivery emitPair(const Owner &owner,uint64_t lease,Phase phase,const Pair &points,bool cleanup)override{
        rejected_=Code::BackendUnavailable;
        if(!matches(owner,lease)){rejected_=Code::OwnerMismatch;return Delivery::Rejected;}
        if(!callbacks_.emitPair){rejected_=Code::Unsupported;return Delivery::Rejected;}
        if((phase!=Phase::Down&&phase!=Phase::Move&&phase!=Phase::Up)||(cleanup&&phase!=Phase::Up)){
            rejected_=Code::InvalidArgument;return Delivery::Rejected;
        }
        if(!cleanup){const Code code=availability();if(code!=Code::OK){rejected_=code;return Delivery::Rejected;}}
        const Code status=broker_.check(owner_,lease_);
        if(status!=Code::OK&&!(cleanup&&status==Code::OutcomeUncertain)){rejected_=status;return Delivery::Rejected;}
        InputClaimScope scope(broker_,owner_,lease_,!cleanup&&callbacks_.beforeDispatch?&callbacks_.beforeDispatch:nullptr,&rejected_);
        return callbacks_.emitPair(phase,points,cleanup);
    }
    Code rejectedCode()override{return rejected_;}
    Code waitUntil(const Owner &owner,uint64_t lease,uint64_t ns)override{
        if(!matches(owner,lease))return Code::OwnerMismatch;
        Code code=availability();if(code!=Code::OK)return code;
        code=broker_.check(owner_,lease_);if(code!=Code::OK)return code;
        code=callbacks_.waitUntil(ns);if(code!=Code::OK)return code;
        // An early/spurious wake must not advance an input frame early.
        if(callbacks_.now()<ns)return Code::BackendUnavailable;
        code=availability();return code==Code::OK?broker_.check(owner_,lease_):code;
    }
    bool release(const Owner &owner,uint64_t lease)override{
        if(!matches(owner,lease)||!broker_.release(owner_,lease_))return false;
        lease_=0;return true;
    }
    uint64_t now()override{return onThread()&&callbacks_.now?callbacks_.now():0;}
};
}}
