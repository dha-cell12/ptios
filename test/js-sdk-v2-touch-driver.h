#pragma once
#include "../shared/jsruntime/TLinkJSTouchCore.h"
#include <cassert>
#include <stdexcept>
namespace TLinkJSTouchTest {
using namespace TLinkJSSDK;
using namespace TLinkJSSDK::Touch;
// Deterministic fault-injection broker for the production engine. This is not
// the physical HID broker and never supplies a driver to a device runner.
struct FakeDriver : Driver {
    Owner current{1,2,3};
    bool held=false,down=false,busy=false,denyUp=false,denyRelease=false,throwDown=false,throwMove=false,throwUp=false;
    bool replaceOwner=false,geometryChange=false;
    bool throwAcquire=false,throwRelease=false,rejectDown=false,rejectMove=false,changeGeometryOnWait=false;
    Code admission=Code::OK,waitCode=Code::OK;
    uint64_t clock=100000,token=42;
    double width=200,height=300;
    size_t acquireCalls=0,releases=0,downs=0,moves=0,ups=0,foreignRejected=0,checks=0,revokeCheck=0;
    uint32_t reserved=0;
    std::vector<uint64_t> deadlines;
    std::vector<TLinkJSSDK::Touch::Point> points;
    Code availability()override{return admission;}
    Owner owner()override{return current;}
    bool geometry(double &w,double &h)override{w=width;h=height;return true;}
    Code check(const Owner &o,double w,double h)override{
        ++checks;
        if(!same(o,current))return Code::OwnerMismatch;
        if(geometryChange||w!=width||h!=height)return Code::ContextChanged;
        if(revokeCheck&&checks>=revokeCheck)return Code::LicenseRequired;
        return admission;
    }
    Code acquire(const Owner &o,uint32_t fingers,uint64_t &lease)override{
        ++acquireCalls;
        if(!same(o,current))return Code::OwnerMismatch;
        if(busy||held)return Code::Busy;
        held=true;reserved=fingers;lease=token;
        if(throwAcquire)throw std::runtime_error("partially committed lease");
        return Code::OK;
    }
    Delivery emit(const Owner &o,uint64_t lease,Phase phase,unsigned finger,const TLinkJSSDK::Touch::Point &p,bool cleanup)override{
        if(!same(o,current)||lease!=token||!held||!(reserved&(uint32_t(1)<<finger))){++foreignRejected;return Delivery::Rejected;}
        points.push_back(p);
        if(phase==Phase::Down){assert(!cleanup);++downs;down=true;if(throwDown)throw std::runtime_error("partially committed DOWN");if(rejectDown)return Delivery::Uncertain;}
        if(phase==Phase::Move){assert(!cleanup);++moves;if(throwMove)throw std::runtime_error("MOVE failed");if(rejectMove)return Delivery::Rejected;}
        if(phase==Phase::Up){assert(cleanup);++ups;if(denyUp)return Delivery::Uncertain;if(throwUp)throw std::runtime_error("UP failed");down=false;}
        return Delivery::Accepted;
    }
    Code waitUntil(const Owner &,uint64_t lease,uint64_t ns)override{
        assert(lease==token&&held);deadlines.push_back(ns);clock=ns;
        if(replaceOwner){++current.generation;down=true;return Code::OwnerMismatch;}
        if(changeGeometryOnWait)geometryChange=true;
        return waitCode;
    }
    bool release(const Owner &o,uint64_t lease)override{
        ++releases;
        if(throwRelease)throw std::runtime_error("lease release failed");
        if(!same(o,current)||lease!=token||down||denyRelease)return false;
        held=false;return true;
    }
    uint64_t now()override{return clock;}
};
}
