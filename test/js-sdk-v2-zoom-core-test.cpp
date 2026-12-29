#include "../shared/jsruntime/TLinkJSZoomCore.h"
#include <cassert>
#include <cstdio>
#include <limits>
#include <vector>

namespace Z=TLinkJSSDK::Zoom;
namespace T=TLinkJSSDK::Touch;
namespace C=TLinkJSSDK::Coordinate;
using Z::Code;
using Z::Pair;
using Z::Point;
using Z::Request;
using Z::Prepared;
using T::Owner;
using T::Phase;
using T::Delivery;
using T::Result;

namespace {
Point p(double x,double y,C::Space s=C::Space::TouchPixels){return {x,y,s};}
Pair pair(Point a,Point b){return {{a,b}};}
bool eq(Point a,Point b){return a.x==b.x&&a.y==b.y&&a.space==b.space;}
bool eq(const Pair &a,const Pair &b){return eq(a[0],b[0])&&eq(a[1],b[1]);}
Request zoom(){return {pair(p(10,30),p(30,30)),pair(p(4,30),p(36,30)),64};}
Prepared make(const Request &r=zoom(),double w=128,double h=128){
    Prepared prepared;assert(Z::prepare(r,w,h,prepared)==Code::OK);return prepared;
}
void validation(){
    static_assert(Z::MinDurationMs==50&&Z::MaxDurationMs==5000&&Z::MinFrames==2&&Z::MaxFrames==120,
        "bounded zoom planner");
    const auto base=zoom();Prepared saved=make(base),out;
    assert(saved.frames.size()==5&&eq(saved.frames.front(),base.from)&&eq(saved.frames.back(),base.to));
    // Exact raster ties, mirrored second contact and a single fixed center.
    const double expected[]={10,9,7,6,4};
    for(size_t i=0;i<saved.frames.size();++i){
        assert(saved.frames[i][0].x==expected[i]);
        assert(saved.frames[i][0].x+saved.frames[i][1].x==40&&saved.frames[i][0].y+saved.frames[i][1].y==60);
    }
    auto reject=[&](const Request &candidate,double w=128,double h=128){
        assert(Z::prepare(candidate,w,h,out)!=Code::OK);
    };
    for(uint32_t d:{0u,49u,5001u,UINT32_MAX}){auto r=base;r.durationMs=d;reject(r);}
    for(uint32_t d:{50u,400u,5000u}){
        auto r=base;r.durationMs=d;const auto ready=make(r);
        assert(ready.frames.size()>=Z::MinFrames&&ready.frames.size()<=Z::MaxFrames&&ready.durationMs==d);
        if(d==5000)assert(ready.frames.size()==Z::MaxFrames);
    }
    reject(base,0,128);reject(base,128,0);reject(base,128.5,128);reject(base,32769,128);
    reject(base,32768,32768);
    auto r=base;r.from[0]=p(-1,30);reject(r);
    r=base;r.to[1]=p(128,30);reject(r);
    r=base;r.from[0]=p(10.5,30);reject(r);
    r=base;r.from[0]=p(std::numeric_limits<double>::quiet_NaN(),30);reject(r);
    r=base;r.to[0]=p(4,std::numeric_limits<double>::infinity());reject(r);
    r=base;r.to[0].space=C::Space::Normalized;reject(r);
    r=base;for(auto &a:r.from)a.space=C::Space::FramePixels;for(auto &a:r.to)a.space=C::Space::FramePixels;
    assert(Z::prepare(r,128,128,out)==Code::GeometryTransformUnsupported);
    r=base;r.to[0].space=static_cast<C::Space>(99);reject(r);
    r=base;r.from[0]=p(20,30);r.from[1]=r.from[0];reject(r); // zero initial axis
    r=base;r.to[0]=p(20,30);r.to[1]=r.to[0];reject(r);
    r=base;r.to=r.from;reject(r); // no change in separation
    r=base;r.to[1]=p(35,30);reject(r); // center moved one pixel
    r=base;std::swap(r.to[0],r.to[1]);reject(r); // finger identities crossed
    r=base;r.to=pair(p(20,10),p(20,50));reject(r); // rotation, no pinch
    r=base;r.to=pair(p(4,29),p(36,31));reject(r); // subtle angle change
    r={pair(p(9998,1),p(9999,1)),pair(p(9997,1),p(10000,1)),64};reject(r,10001,16);

    r={pair(p(20,30),p(40,40)),pair(p(10,25),p(50,45)),100};
    auto diagonal=make(r);assert(eq(diagonal.frames.front(),r.from)&&eq(diagonal.frames.back(),r.to));
    for(const auto &frame:diagonal.frames){
        assert(frame[0].x+frame[1].x==60&&frame[0].y+frame[1].y==70);
        assert(frame[1].x>frame[0].x&&frame[1].y>frame[0].y);
    }
    std::swap(r.from,r.to);make(r); // pinch, not only spread
    r={pair(p(10,22),p(11,22)),pair(p(7,22),p(14,22)),5000};
    const auto odd=make(r);assert(odd.frames.size()==120);
    for(const auto &frame:odd.frames)assert(frame[0].x+frame[1].x==21&&frame[0].x<frame[1].x);
    std::swap(r.from,r.to);make(r);
    r={pair(p(50,50),p(30,50)),pair(p(69,50),p(11,50)),100};make(r); // reversed but consistent finger order
    r={pair(p(0.25,0.5,C::Space::Normalized),p(0.75,0.5,C::Space::Normalized)),
       pair(p(0.125,0.5,C::Space::Normalized),p(0.875,0.5,C::Space::Normalized)),100};
    const auto normalized=make(r);assert(eq(normalized.frames.front(),pair(p(32,64),p(96,64))));
    assert(eq(normalized.frames.back(),pair(p(16,64),p(112,64))));
    reject(r,100,100); // normalized pair center sums differ after rasterization
    r.to[1].x=1;reject(r);r.to[1].x=0.875;r.to[0].x=-0.001;reject(r);
    r={pair(p(0.1,0.3,C::Space::Normalized),p(0.11,0.3,C::Space::Normalized)),
       pair(p(0.05,0.3,C::Space::Normalized),p(0.16,0.3,C::Space::Normalized)),100};
    reject(r,10,10); // distinct continuous inputs collide in actual integer raster
}

constexpr uint64_t Held=73;
struct Event{Phase phase;Pair points;bool cleanup;};
class Fake final:public T::Driver {
public:
    Owner expected{1,17,9},active=expected;
    double width=128,height=128;
    uint64_t clock=100000,lease=0;
    uint64_t generation=11;
    bool pairs=true,remote=false,ready=true;
    bool foreign=false,down=false,cleanupFailed=false;
    bool early=false,badRelease=false,throwRelease=false,throwAcquire=false,failLease=false,throwWait=false;
    Code admit=Code::OK,acquisition=Code::OK,rejected=Code::PermissionDenied,stopOnUp=Code::OK;
    size_t checks=0,acquires=0,releases=0,emits=0,upAttempts=0,foreignAttempts=0,singles=0;
    size_t failCheckAt=0,throwCheckAt=0,failWaitAt=0,failEmitAt=0,throwEmitAt=0,replaceAt=0;
    Code failedCheck=Code::Cancelled,failedWait=Code::Timeout;
    Delivery failedEmit=Delivery::Rejected;
    std::vector<Event> events;
    std::vector<uint64_t> waits;
    Code availability()override{return ready?admit:Code::BackendUnavailable;}
    bool remoteOperations()override{return remote;}
    bool atomicPairs()override{return pairs;}
    Owner owner()override{return active;}
    bool geometry(double &w,double &h)override{w=width;h=height;return true;}
    uint64_t geometryGeneration()override{return generation;}
    Code check(const Owner &given,double w,double h)override{
        assert(T::same(given,expected));++checks;
        if(checks==throwCheckAt)throw 6;
        if(replaceAt==checks){foreign=true;active.generation++;lease=Held+1;}
        if(foreign)return Code::ContextChanged;
        if(w!=width||h!=height)return Code::ContextChanged;
        if(checks==failCheckAt)return failedCheck;
        return availability();
    }
    Code acquire(const Owner &given,uint32_t mask,uint64_t &token)override{
        assert(T::same(given,expected)&&!lease&&mask==3u);++acquires;
        if(acquisition==Code::OK&&!failLease)lease=Held;
        if(throwAcquire){lease=Held;token=lease;throw 1;}
        token=lease;return acquisition;
    }
    Code rejectedCode()override{return rejected;}
    Delivery emit(const Owner &,uint64_t,Phase,unsigned,const Point &,bool)override{
        ++singles;assert(false&&"single-finger fallback is forbidden");return Delivery::Rejected;
    }
    Delivery emitPair(const Owner &given,uint64_t token,Phase phase,const Pair &points,bool cleanup)override{
        assert(T::same(given,expected)&&token==Held&&cleanup==(phase==Phase::Up));++emits;
        if(phase==Phase::Up)++upAttempts;
        if(foreign){++foreignAttempts;return Delivery::Rejected;}
        assert(lease==token&&T::same(active,given));
        events.push_back({phase,points,cleanup});
        if(emits==throwEmitAt){
            if(phase==Phase::Down)down=true; // may have committed before exception
            throw 3;
        }
        if(emits==failEmitAt){
            if(phase==Phase::Down&&failedEmit==Delivery::Uncertain)down=true;
            if(phase==Phase::Up)cleanupFailed=true;
            return failedEmit;
        }
        if(phase==Phase::Down){assert(!down);down=true;}
        else if(phase==Phase::Move)assert(down);
        else{assert(down);down=false;if(stopOnUp!=Code::OK)admit=stopOnUp;}
        return Delivery::Accepted;
    }
    Code waitUntil(const Owner &given,uint64_t token,uint64_t absoluteNs)override{
        assert(T::same(given,expected)&&token==Held&&lease==token&&down);
        assert(waits.empty()||absoluteNs>waits.back());waits.push_back(absoluteNs);
        if(throwWait)throw 4;
        if(waits.size()==failWaitAt)return failedWait;
        clock=early?absoluteNs-1:absoluteNs;
        return Code::OK;
    }
    bool release(const Owner &given,uint64_t token)override{
        assert(T::same(given,expected)&&token==Held);++releases;
        if(throwRelease)throw 5;
        if(foreign){++foreignAttempts;return false;}
        assert(lease==token);
        if(down||badRelease)return false;
        lease=0;return true;
    }
    uint64_t now()override{return clock;}
};
void noEffect(const Fake &f){assert(f.acquires==0&&f.emits==0&&f.releases==0&&f.singles==0);}
void assertClosed(const Fake &f){
    assert(!f.down&&!f.lease&&f.upAttempts==1&&f.releases==1&&f.singles==0);
}

void exactFramesAndAdmission(){
    const auto plan=make();
    Fake f;const uint64_t initial=f.clock;
    auto result=Z::execute(plan,f.expected,f);
    assert(result.code==Code::OK&&result.started&&result.cleanupComplete&&result.completed==1);
    assert(result.frames==plan.frames.size()+1&&f.events.size()==result.frames&&f.acquires==1);
    assertClosed(f);
    for(size_t i=0;i<plan.frames.size();++i){
        assert(f.events[i].phase==(i==0?Phase::Down:Phase::Move)&&!f.events[i].cleanup&&eq(f.events[i].points,plan.frames[i]));
    }
    assert(f.events.back().phase==Phase::Up&&f.events.back().cleanup&&eq(f.events.back().points,plan.frames.back()));
    assert(f.waits.size()==plan.frames.size()-1);
    for(size_t i=1;i<plan.frames.size();++i)
        assert(f.waits[i-1]==initial+uint64_t(plan.durationMs)*1000000*i/(plan.frames.size()-1));

    auto ptr=std::make_shared<Fake>();
    assert(Z::availability(ptr)==Code::OK&&Z::availability({})==Code::Unsupported);
    ptr->remote=true;assert(Z::availability(ptr)==Code::Unsupported);ptr->remote=false;
    ptr->pairs=false;assert(Z::availability(ptr)==Code::Unsupported);ptr->pairs=true;
    ptr->active.generation=0;assert(Z::availability(ptr)==Code::OwnerMismatch);ptr->active=ptr->expected;
    ptr->admit=Code::LicenseRequired;assert(Z::availability(ptr)==Code::LicenseRequired);noEffect(*ptr);

    // Every forged intermediate frame is caught before lease or effect.
    for(unsigned i=0;i<7;++i){
        auto bad=plan;
        switch(i){
            case 0:bad.frames[2][0].x+=1;bad.frames[2][1].x-=1;break;
            case 1:bad.frames[2][0]=bad.frames[2][1];break;
            case 2:bad.frames[2][0].space=C::Space::Normalized;break;
            case 3:bad.frames.erase(bad.frames.begin()+1);break;
            case 4:bad.frames[0][0].x=-1;break;
            case 5:bad.durationMs=5001;break;
            case 6:bad.width=0;break;
        }
        Fake backend;result=Z::execute(bad,backend.expected,backend);
        assert(result.code==Code::InvalidArgument&&!result.started&&result.frames==0&&!result.completed);noEffect(backend);
    }
    for(unsigned i=0;i<4;++i){
        Fake backend;Code expected=Code::OwnerMismatch;
        Owner owner=backend.expected;
        if(i==0)owner.generation=0;
        if(i==1)owner.generation++;
        if(i==2){backend.remote=true;expected=Code::Unsupported;}
        if(i==3){backend.pairs=false;expected=Code::Unsupported;}
        result=Z::execute(plan,owner,backend);
        assert(result.code==expected&&!result.started&&!result.completed);noEffect(backend);
    }
    Fake denied;denied.admit=Code::LicenseRequired;
    result=Z::execute(plan,denied.expected,denied);assert(result.code==Code::LicenseRequired);noEffect(denied);
    Fake changed;changed.width=129;
    result=Z::execute(plan,changed.expected,changed);assert(result.code==Code::ContextChanged);noEffect(changed);
}
void faultPaths(){
    const auto plan=make();
    // Rejection, uncertainty and exceptions at every pair DOWN/MOVE/UP.
    const size_t total=plan.frames.size()+1;
    for(size_t at=1;at<=total;++at)for(unsigned mode=0;mode<3;++mode){
        Fake f;
        if(mode==2)f.throwEmitAt=at;
        else{f.failEmitAt=at;f.failedEmit=mode==0?Delivery::Rejected:Delivery::Uncertain;}
        const auto r=Z::execute(plan,f.expected,f);
        assert(!r.completed&&r.code!=Code::OK&&f.releases==1&&f.singles==0);
        if(at==1&&mode==0){
            assert(r.code==Code::PermissionDenied&&!r.started&&r.cleanupComplete&&r.frames==0&&!f.upAttempts&&f.emits==1&&!f.lease);
        }else if(at==total){
            assert(r.code==Code::OutcomeUncertain&&r.started&&!r.cleanupComplete&&f.upAttempts==1&&f.emits==at);
        }else{
            assert(r.started&&r.cleanupComplete&&f.upAttempts==1&&f.emits==at+1&&!f.lease);
            assert(r.code==(mode==0?Code::PermissionDenied:Code::OutcomeUncertain));
            assert(f.events.back().phase==Phase::Up&&f.events.back().cleanup);
        }
    }
    for(size_t at=1;at<=plan.frames.size()-1;++at){
        for(Code stop:{Code::Cancelled,Code::Timeout,Code::LicenseRequired}){
            Fake f;f.failWaitAt=at;f.failedWait=stop;
            const auto r=Z::execute(plan,f.expected,f);
            assert(r.code==stop&&r.started&&!r.completed&&r.cleanupComplete&&r.frames==at+1);
            assertClosed(f);assert(eq(f.events.back().points,plan.frames[at-1]));
        }
    }
    // Before DOWN, after lease, between moves, pre-UP and post-retirement rejoin.
    for(size_t at=1;at<=plan.frames.size()+3;++at){
        Fake f;f.failCheckAt=at;f.failedCheck=Code::Cancelled;
        const auto r=Z::execute(plan,f.expected,f);
        assert(r.code==Code::Cancelled&&!r.completed&&r.cleanupComplete);
        if(at==1){assert(!r.started);noEffect(f);}
        else if(at==2){assert(!r.started&&f.acquires==1&&f.releases==1&&f.emits==0);}
        else{assert(r.started);assertClosed(f);}
    }
    // A policy change during the exact owned UP is not a successful Zoom:
    // the release still retires the old lease, and the final rejoin surfaces it.
    for(Code stop:{Code::Cancelled,Code::Timeout,Code::LicenseRequired,Code::ContextChanged}){
        Fake f;f.stopOnUp=stop;
        const auto r=Z::execute(plan,f.expected,f);
        assert(r.code==stop&&r.started&&!r.completed&&r.cleanupComplete&&r.frames==total);
        assertClosed(f);
    }
    Fake finalThrow;finalThrow.throwCheckAt=plan.frames.size()+3;
    const auto post=Z::execute(plan,finalThrow.expected,finalThrow);
    assert(post.code==Code::OutcomeUncertain&&post.started&&!post.completed&&post.cleanupComplete&&post.frames==total);
    assertClosed(finalThrow);
    Fake early;early.early=true;
    auto r=Z::execute(plan,early.expected,early);
    assert(r.code==Code::BackendUnavailable&&r.started&&!r.completed&&r.frames==2);assertClosed(early);
    Fake thrown;thrown.throwWait=true;
    r=Z::execute(plan,thrown.expected,thrown);
    assert(r.code==Code::OutcomeUncertain&&r.started&&!r.completed&&r.frames==2);assertClosed(thrown);
    Fake overflow;overflow.clock=UINT64_MAX-1;
    r=Z::execute(plan,overflow.expected,overflow);
    assert(r.code==Code::InvalidArgument&&!r.started&&!r.completed&&overflow.releases==1&&!overflow.emits);
    Fake fault;fault.throwAcquire=true;
    r=Z::execute(plan,fault.expected,fault);
    assert(r.code==Code::BackendUnavailable&&!r.started&&fault.releases==1&&!fault.emits);
    Fake zero;zero.failLease=true;
    r=Z::execute(plan,zero.expected,zero);
    assert(r.code==Code::BackendUnavailable&&!r.started&&!zero.releases&&!zero.emits);
    Fake busy;busy.acquisition=Code::Busy;
    r=Z::execute(plan,busy.expected,busy);
    assert(r.code==Code::Busy&&!r.started&&!busy.releases&&!busy.emits);
    for(bool throwing:{false,true}){
        Fake release;release.badRelease=!throwing;release.throwRelease=throwing;
        r=Z::execute(plan,release.expected,release);
        assert(r.code==Code::OutcomeUncertain&&r.started&&!r.completed&&!r.cleanupComplete&&release.releases==1&&release.upAttempts==1);
    }
    // A replaced generation/lease rejects cleanup of the old owner. Never
    // convert the old identifier to the currently active foreign lease.
    Fake foreign;foreign.replaceAt=4;
    r=Z::execute(plan,foreign.expected,foreign);
    assert(r.code==Code::OutcomeUncertain&&!r.completed&&!r.cleanupComplete&&foreign.foreign&&foreign.lease==Held+1);
    assert(foreign.foreignAttempts==2&&foreign.upAttempts==1&&foreign.releases==1&&foreign.events.back().phase==Phase::Move);
}
}
int main(){
    validation();exactFramesAndAdmission();faultPaths();
    puts("SDK v2 Zoom core PASS: exact paired raster path, bounds/owner/geometry rejoin, atomic frames and one lease, timeline, dispatch faults, exact cleanup and no fallback.");
}
