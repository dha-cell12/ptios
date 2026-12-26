#include "../shared/jsruntime/TLinkJSTouchBrokerDriver.h"
#include <cassert>
#include <atomic>
#include <cstdio>
#include <stdexcept>
#include <vector>
using namespace TLinkJSSDK;
using namespace TLinkJSSDK::Touch;
InputBroker *TLinkTouchBrokerFromOtherTranslationUnit();
InputClaim TLinkTouchClaimFromOtherTranslationUnit();
namespace {
struct Rig {
    InputBroker broker;
    Owner owner{1,2,3};
    uint64_t clock=1;
    double width=200,height=300;
    Code admission=Code::OK,wait=Code::OK;
    bool down=false,throwDown=false,throwUp=false,earlyWake=false;
    size_t downs=0,ups=0,moves=0;
    DriverCallbacks callbacks(){
        DriverCallbacks c;
        c.admission=[&]{return admission;};
        c.geometry=[&](double &w,double &h){w=width;h=height;return true;};
        c.now=[&]{return clock;};
        c.waitUntil=[&](uint64_t ns){if(!earlyWake)clock=ns;return wait;};
        c.emit=[&](Phase phase,unsigned finger,const Point &p,bool){
            const TLinkTouchPoint point{phase==Phase::Down?1:phase==Phase::Move?2:0,int(finger),int(p.x),int(p.y)};
            InputBroker::Frame input(broker,&point,1);
            if(!input)return Delivery::Rejected;
            input.dispatching();
            if(phase==Phase::Down){down=true;++downs;if(throwDown)throw std::runtime_error("partial DOWN");}
            if(phase==Phase::Move)++moves;
            if(phase==Phase::Up){++ups;if(throwUp)throw std::runtime_error("UP failure");down=false;}
            input.commit();return Delivery::Accepted;
        };
        return c;
    }
    Plan plan(){Command command;command.points={{10,20}};command.durationMs=21;Plan p;assert(prepare({command},width,height,p)==Code::OK);return p;}
    Result run(){BrokerDriver driver(broker,owner,callbacks());return execute(plan(),owner,driver);}
};
bool legacy(InputBroker &broker,int type,int finger=0){
    const TLinkTouchPoint point{type,finger,10,20};InputBroker::Frame input(broker,&point,1);
    if(!input)return false;
    input.dispatching();input.commit();return true;
}
}
int main(){
    {assert(&processInputBroker()==TLinkTouchBrokerFromOtherTranslationUnit());Owner owner{1,2,3};
        InputClaimScope claim(processInputBroker(),owner,17);const auto other=TLinkTouchClaimFromOtherTranslationUnit();
        assert(other.broker==&processInputBroker()&&other.lease==17&&same(other.owner,owner));}
    {int retired=0;try{auto parent=retireDispatch([&]{++retired;});throw std::runtime_error("dispatch");}catch(const std::runtime_error &){}
        assert(retired==1);{auto parent=retireDispatch([&]{++retired;});parent.disarm();}assert(retired==1);}
    {InputBroker broker;TLinkTouchPoint point{1,0,1,2};
        {InputBroker::Frame outer(broker,&point,1);assert(outer);
            InputBroker::Frame recursive(broker,&point,1);assert(!recursive);
            InputBroker::Auxiliary diagnostic(broker);assert(!diagnostic);
            uint64_t lease=0;assert(broker.acquire(Owner{1,2,3},1,lease)==Code::Busy);}
        assert(activeInputFrame()==nullptr&&legacy(broker,1)&&legacy(broker,0));}
    {Rig r;auto result=r.run();assert(result.code==Code::OK&&result.cleanupComplete&&r.downs==1&&r.ups==1&&!r.down);
        assert(inputClaim().broker==nullptr);assert(legacy(r.broker,1));assert(legacy(r.broker,0));}
    {Rig r;assert(legacy(r.broker,1,19));auto result=r.run();assert(result.code==Code::Busy&&!result.started&&r.downs==0);
        assert(legacy(r.broker,0,19));assert(r.run().code==Code::OK);}
    {InputBroker broker;Owner owner{1,2,3};uint64_t lease=0;
        assert(broker.acquire(owner,1,lease)==Code::OK);
        assert(!legacy(broker,1));assert(!legacy(broker,0)); // No foreign UP of an SDK reservation.
        {InputBroker::Auxiliary diagnostic(broker);assert(!diagnostic);}
        {InputClaimScope claim(broker,owner,lease);assert(legacy(broker,1));assert(!legacy(broker,1,1));assert(!broker.release(Owner{9,2,3},lease));}
        assert(!broker.release(owner,lease));
        {InputClaimScope claim(broker,owner,lease);assert(legacy(broker,0));}
        assert(broker.release(owner,lease));
        uint64_t next=0;assert(broker.acquire(owner,1,next)==Code::OK&&next!=lease);
        {InputClaimScope stale(broker,owner,lease);assert(!legacy(broker,0));}
        assert(broker.check(owner,next)==Code::OK&&broker.release(owner,next));}
    {InputBroker broker;Owner owner{1,2,3};uint64_t lease=0;
        {InputBroker::Auxiliary diagnostic(broker);assert(diagnostic);
            assert(broker.acquire(owner,1,lease)==Code::Busy);diagnostic.dispatching(1);diagnostic.committed(1,1);}
        assert(broker.acquire(owner,1,lease)==Code::Busy);
        assert(legacy(broker,0,1)); // Primary UP cannot clear a different injector's DOWN.
        assert(broker.acquire(owner,1,lease)==Code::Busy);
        {InputBroker::Auxiliary diagnostic(broker);assert(diagnostic);diagnostic.dispatching(1);diagnostic.committed(1,0);}
        assert(broker.acquire(owner,1,lease)==Code::OK&&broker.release(owner,lease));}
    {InputBroker broker;uint64_t lease=0;Owner owner{1,2,3};
        {InputBroker::Auxiliary diagnostic(broker);assert(diagnostic);diagnostic.dispatching(1);}
        assert(broker.acquire(owner,1,lease)==Code::Busy);
        {InputBroker::Auxiliary recovery(broker);assert(recovery);recovery.dispatching(1);recovery.committed(1,0);}
        assert(broker.acquire(owner,1,lease)==Code::OK&&broker.release(owner,lease));}
    {InputBroker broker;uint64_t lease=0;
        {InputBroker::Auxiliary diagnostic(broker);assert(diagnostic);diagnostic.dispatching(99);diagnostic.committed(99,0);}
        assert(broker.acquire(Owner{1,2,3},1,lease)==Code::Busy); // Unknown diagnostic identities remain quarantined.
        assert(legacy(broker,1)&&legacy(broker,0));}
    {Rig r;r.throwDown=true;auto result=r.run();assert(result.code==Code::OutcomeUncertain&&result.cleanupComplete&&r.ups==1&&!r.down);
        assert(inputClaim().broker==nullptr&&legacy(r.broker,1)&&legacy(r.broker,0));}
    {Rig r;r.throwUp=true;auto result=r.run();assert(result.code==Code::OutcomeUncertain&&!result.cleanupComplete&&r.ups==1);
        assert(!legacy(r.broker,0));uint64_t lease=0;assert(r.broker.acquire(Owner{4,5,6},1,lease)==Code::Busy);}
    for(Code code:{Code::Cancelled,Code::Timeout,Code::LicenseRequired,Code::PermissionDenied}){
        Rig r;r.admission=code;auto result=r.run();assert(result.code==code&&!result.started&&r.downs==0);
        Rig mid;mid.wait=code;result=mid.run();assert(result.code==code&&result.cleanupComplete&&mid.ups==1&&!mid.down);}
    {Rig r;r.earlyWake=true;auto result=r.run();assert(result.code==Code::BackendUnavailable&&result.cleanupComplete&&r.ups==1);}
    {Rig r;auto callbacks=r.callbacks();callbacks.emit=nullptr;BrokerDriver driver(r.broker,r.owner,callbacks);
        assert(driver.availability()==Code::BackendUnavailable);}
    {Rig r;BrokerDriver driver(r.broker,r.owner,r.callbacks());
        std::thread foreign([&]{uint64_t lease=0;assert(!driver.owner().valid());assert(driver.acquire(r.owner,1,lease)==Code::OwnerMismatch);});foreign.join();
        assert(execute(r.plan(),r.owner,driver).code==Code::OK);}
    {InputBroker broker;std::atomic<int> active{0};std::atomic<size_t> accepted{0};std::vector<std::thread> workers;
        for(uint64_t n=1;n<=4;++n)workers.emplace_back([&,n]{
            Owner owner{1,n,1};
            for(size_t attempt=0;attempt<1000;++attempt){
                uint64_t lease=0;Code code=broker.acquire(owner,1,lease);
                if(code==Code::Busy){std::this_thread::yield();continue;}
                assert(code==Code::OK&&active.fetch_add(1)==0);
                {InputClaimScope claim(broker,owner,lease);assert(legacy(broker,1));std::this_thread::yield();assert(legacy(broker,0));}
                assert(active.fetch_sub(1)==1&&broker.release(owner,lease));++accepted;
            }
        });
        for(auto &worker:workers)worker.join();
        assert(accepted>0&&active==0&&inputClaim().broker==nullptr);}
    puts("SDK v2 input broker/driver ownership, quarantine and contention fixtures PASS; physical adapters remain gated.");
}
