#include "../shared/jsruntime/TLinkJSTouchNative.h"
#include <cassert>
#include <cstdio>
#include <limits>
#include <thread>
#include <vector>
using namespace TLinkJSSDK;
using namespace TLinkJSSDK::Touch;

namespace {
struct Probe {
    Code authority=Code::OK,stopped=Code::OK;
    bool rejectAtGate=false,uncertain=false;
    uint64_t clock=1;
    size_t callbacks=0,attempts=0;
    std::vector<std::array<TLinkTouchPoint,2>> frames;
};
Probe *probe=nullptr;
// Inject a fixture callback behind the actual numericEndpoint pair adapter;
// the production InputBroker Frame and final policy gate still run unchanged.
bool frame(const TLinkTouchPoint *points,int count){
    assert(probe&&count==2&&points[0].index==0&&points[1].index==1&&points[0].type==points[1].type);
    ++probe->callbacks;
    InputBroker::Frame input(processInputBroker(),points,count);
    if(!input)return false;
    if(probe->rejectAtGate){probe->rejectAtGate=false;probe->authority=Code::LicenseRequired;}
    if(!permitDispatch())return false;
    input.dispatching();
    ++probe->attempts;probe->frames.push_back({{points[0],points[1]}});
    if(probe->uncertain){probe->uncertain=false;recordDispatch(Delivery::Uncertain);return false;}
    input.commit();recordDispatch(Delivery::Accepted);return true;
}
struct Rig:Probe {
    Owner identity{1,2,3};
    std::shared_ptr<NativeRun> run=std::make_shared<NativeRun>();
    explicit Rig(NativePlatform platform){
        assert(!probe);probe=this;
        run->endpoint=numericEndpoint(platform,[this]{return authority;},
            [](double &w,double &h){w=200;h=300;return true;},frame);
        run->stop=[this]{return stopped;};run->now=[this]{return clock;};
        run->sleepUntil=[this](uint64_t ns){clock=ns;};
    }
    ~Rig(){probe=nullptr;}
};
const Pair pair{{Point{10,20},Point{80,90}}};
void frameIs(const std::array<TLinkTouchPoint,2> &value,int phase,const Pair &points){
    for(size_t i=0;i<2;++i){
        assert(value[i].type==phase&&value[i].index==int(i)&&value[i].x==int(points[i].x)&&value[i].y==int(points[i].y));
    }
}
}

int main(){
    assert(!Touch::operation(Operation::TouchZoom)); // no legacy/helper routing
    assert(!nativeDriver("rootfull","helper",[]{return Code::OK;}));
    const auto unavailable=numericEndpoint(NativePlatform::Rootfull,{}, {}, nullptr);
    assert(!unavailable.emitPair);
    for(const auto platform:{NativePlatform::Rootfull,NativePlatform::TrollStore}){
        Rig rig(platform);
        assert(rig.run->endpoint.emitPair);
        assert(rig.run->endpoint.emitPair(Phase::Down,pair,false)==Delivery::Rejected&&rig.callbacks==0);
        NativeDriver driver(processInputBroker(),rig.identity,rig.run);
        assert(driver.atomicPairs()&&!driver.remoteOperations());
        uint64_t lease=0;
        assert(driver.acquire(rig.identity,3,lease)==Code::InvalidArgument);
        assert(driver.beginOperation(Operation::TouchZoom)==Code::OK&&rig.run->deadline==rig.clock+6000000000ULL);
        assert(driver.acquire(rig.identity,3,lease)==Code::OK&&lease);
        assert(driver.emitPair(Owner{1,2,4},lease,Phase::Down,pair,false)==Delivery::Rejected&&driver.rejectedCode()==Code::OwnerMismatch);
        assert(driver.emitPair(rig.identity,lease+1,Phase::Down,pair,false)==Delivery::Rejected&&driver.rejectedCode()==Code::OwnerMismatch);
        assert(driver.emitPair(rig.identity,lease,Phase(99),pair,false)==Delivery::Rejected&&driver.rejectedCode()==Code::InvalidArgument);
        assert(driver.emitPair(rig.identity,lease,Phase::Move,pair,true)==Delivery::Rejected&&driver.rejectedCode()==Code::InvalidArgument);
        std::thread foreign([&]{
            assert(!driver.atomicPairs());
            assert(driver.emitPair(rig.identity,lease,Phase::Down,pair,false)==Delivery::Rejected&&driver.rejectedCode()==Code::OwnerMismatch);
        });foreign.join();
        for(const auto invalid:{Point{-1,0},Point{1.5,1},Point{10000,1},Point{1,std::numeric_limits<double>::infinity()},
            Point{0,0,Coordinate::Space::UIPoints}}){
            Pair bad=pair;bad[1]=invalid;
            assert(driver.emitPair(rig.identity,lease,Phase::Down,bad,false)==Delivery::Rejected);
        }
        assert(rig.callbacks==0&&rig.attempts==0);
        assert(driver.emitPair(rig.identity,lease,Phase::Down,pair,false)==Delivery::Accepted);
        assert(rig.callbacks==1&&rig.attempts==1);frameIs(rig.frames.back(),1,pair);
        const Pair move{{Point{15,25},Point{85,95}}};
        assert(driver.emitPair(rig.identity,lease,Phase::Move,move,false)==Delivery::Accepted);
        assert(rig.callbacks==2&&rig.attempts==2);frameIs(rig.frames.back(),2,move);
        rig.authority=Code::LicenseRequired;
        assert(driver.emitPair(rig.identity,lease,Phase::Move,move,false)==Delivery::Rejected&&driver.rejectedCode()==Code::LicenseRequired);
        assert(rig.callbacks==2&&rig.attempts==2);
        assert(driver.emitPair(rig.identity,lease,Phase::Up,move,true)==Delivery::Accepted);
        assert(rig.callbacks==3&&rig.attempts==3);frameIs(rig.frames.back(),0,move);
        assert(driver.release(rig.identity,lease));driver.endOperation();
        assert(inputClaim().broker==nullptr&&dispatchCapture()==nullptr);
    }
    {
        Rig rig(NativePlatform::Rootfull);NativeDriver driver(processInputBroker(),rig.identity,rig.run);
        assert(driver.beginOperation(Operation::TouchZoom)==Code::OK);
        uint64_t lease=0;assert(driver.acquire(rig.identity,3,lease)==Code::OK);
        rig.rejectAtGate=true;
        assert(driver.emitPair(rig.identity,lease,Phase::Down,pair,false)==Delivery::Rejected&&driver.rejectedCode()==Code::LicenseRequired);
        assert(rig.callbacks==1&&rig.attempts==0&&driver.release(rig.identity,lease));
        driver.endOperation();
    }
    {
        Rig rig(NativePlatform::TrollStore);NativeDriver driver(processInputBroker(),rig.identity,rig.run);
        assert(driver.beginOperation(Operation::TouchZoom)==Code::OK);
        uint64_t lease=0;assert(driver.acquire(rig.identity,1,lease)==Code::OK);
        assert(driver.emitPair(rig.identity,lease,Phase::Down,pair,false)==Delivery::Rejected);
        assert(rig.callbacks==1&&rig.attempts==0&&driver.release(rig.identity,lease));driver.endOperation();
        assert(driver.beginOperation(Operation::TouchZoom)==Code::OK&&driver.acquire(rig.identity,3,lease)==Code::OK);
        rig.uncertain=true;
        assert(driver.emitPair(rig.identity,lease,Phase::Down,pair,false)==Delivery::Uncertain);
        assert(rig.callbacks==2&&rig.attempts==1&&!driver.release(rig.identity,lease));
        assert(driver.emitPair(rig.identity,lease,Phase::Move,pair,false)==Delivery::Rejected&&driver.rejectedCode()==Code::OutcomeUncertain);
        assert(rig.callbacks==2&&rig.attempts==1);
        rig.stopped=Code::Cancelled;
        assert(driver.emitPair(rig.identity,lease,Phase::Up,pair,true)==Delivery::Accepted);
        assert(rig.callbacks==3&&rig.attempts==2);frameIs(rig.frames.back(),0,pair);
        assert(driver.release(rig.identity,lease));driver.endOperation();
    }
    {
        Rig rig(NativePlatform::Rootfull);rig.run->endpoint.emitPair={};
        NativeDriver driver(processInputBroker(),rig.identity,rig.run);
        assert(!driver.atomicPairs()&&driver.beginOperation(Operation::TouchZoom)==Code::InvalidArgument);
    }
    puts("SDK v2 native atomic pair adapter fixture passed: one same-phase frame, IDs 0/1, exact lease/gate/cleanup, 6s dispatch ceiling.");
}
