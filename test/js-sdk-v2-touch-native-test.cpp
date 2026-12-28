#include "../shared/jsruntime/TLinkJSTouchNative.h"
#include <cassert>
#include <cstdio>
#include <vector>
using namespace TLinkJSSDK;
using namespace TLinkJSSDK::Touch;
NativePlatform TLinkNativePlatformFromOtherTranslationUnit();
namespace {
struct Rig {
    InputBroker broker;
    Owner owner{1,2,3};
    uint64_t clock=1;
    Code authorization=Code::OK,stopped=Code::OK;
    uint64_t callerDeadline=0;
    size_t downs=0,ups=0;
    std::vector<uint64_t> sleeps;
    std::shared_ptr<NativeRun> run=std::make_shared<NativeRun>();
    Rig(){
        run->endpoint.platform=NativePlatform::Rootfull;
        run->endpoint.authorize=[&]{return authorization;};
        run->endpoint.geometry=[](double &w,double &h){w=200;h=300;return true;};
        run->endpoint.emit=[&](Phase phase,unsigned finger,const Point &p,bool){
            const TLinkTouchPoint point{phase==Phase::Down?1:phase==Phase::Move?2:0,int(finger),int(p.x),int(p.y)};
            InputBroker::Frame input(broker,&point,1);if(!input)return Delivery::Rejected;
            if(!permitDispatch())return Delivery::Rejected;
            input.dispatching();if(phase==Phase::Down)++downs;if(phase==Phase::Up)++ups;
            input.commit();return Delivery::Accepted;
        };
        run->now=[&]{return clock;};
        run->sleepUntil=[&](uint64_t ns){assert(ns>clock&&ns-clock<=5000000);sleeps.push_back(ns);clock=ns;};
        run->stop=[&]{return callerDeadline&&clock>=callerDeadline?Code::Timeout:stopped;};
    }
    Plan plan(uint32_t ms){Command command;command.durationMs=ms;command.points={{10,20}};Plan p;assert(prepare({command},200,300,p)==Code::OK);return p;}
};
}
int main(){
    assert(observeDispatch([]{return true;})==Delivery::Uncertain);
    assert(observeDispatch([]{return false;})==Delivery::Rejected);
    assert(observeDispatch([]{recordDispatch(Delivery::Accepted);return true;})==Delivery::Accepted);
    assert(dispatchCapture()==nullptr);
    {Rig rig;rig.clock=UINT64_MAX;NativeDriver driver(rig.broker,rig.owner,rig.run);
        assert(driver.beginOperation(Operation::TouchTap)==Code::InvalidArgument&&!rig.run->operationActive&&rig.downs==0);}
    for(uint32_t ms:{1u,10u,20u,21u,100u,300u,1000u}){
        Rig rig;NativeDriver driver(rig.broker,rig.owner,rig.run);
        assert(driver.availability()==Code::OK&&rig.downs==0&&rig.sleeps.empty());
        uint64_t lease=0;assert(driver.acquire(rig.owner,1,lease)==Code::InvalidArgument);
        assert(driver.beginOperation(Operation::TouchTap)==Code::OK);
        assert(driver.beginOperation(Operation::TouchTap)==Code::Busy);
        Result result=execute(rig.plan(ms),rig.owner,driver);driver.endOperation();
        assert(result.code==Code::OK&&result.completed==1&&rig.clock==1+uint64_t(ms)*1000000&&rig.downs==1&&rig.ups==1);
        assert(!rig.run->operationActive&&rig.run->deadline==0);
        driver.close();assert(driver.availability()==Code::Cancelled&&driver.beginOperation(Operation::TouchTap)==Code::Cancelled);
    }
    {Rig rig;NativeDriver driver(rig.broker,rig.owner,rig.run);rig.callerDeadline=3000001;
        assert(driver.beginOperation(Operation::TouchTap)==Code::OK);auto result=execute(rig.plan(21),rig.owner,driver);driver.endOperation();
        assert(result.code==Code::Timeout&&result.cleanupComplete&&rig.downs==1&&rig.ups==1&&rig.clock<=8000001);}
    {Rig rig;NativeDriver driver(rig.broker,rig.owner,rig.run);
        assert(driver.beginOperation(Operation::TouchTap)==Code::OK);const auto deadline=rig.run->deadline;
        uint64_t lease=0;assert(driver.acquire(rig.owner,1,lease)==Code::OK);
        assert(driver.waitUntil(rig.owner,lease,deadline+1)==Code::Timeout&&rig.clock==deadline);
        assert(driver.release(rig.owner,lease));driver.endOperation();
        assert(driver.beginOperation(Operation::TouchBatch)==Code::OK&&rig.run->deadline==rig.clock+300000000000ULL);
        driver.endOperation();assert(driver.beginOperation(Operation::TouchZoom)==Code::InvalidArgument);}
    for(Code denial:{Code::LicenseRequired,Code::PermissionDenied,Code::Cancelled,Code::Timeout,Code::OutputLimit}){
        Rig rig;NativeDriver driver(rig.broker,rig.owner,rig.run);rig.stopped=denial;
        assert(driver.beginOperation(Operation::TouchTap)==denial&&rig.downs==0&&!rig.run->operationActive);}
    {Rig rig;NativeDriver driver(rig.broker,rig.owner,rig.run);
        assert(driver.beginOperation(Operation::TouchTap)==Code::OK);uint64_t lease=0;assert(driver.acquire(rig.owner,1,lease)==Code::OK);
        rig.authorization=Code::LicenseRequired;
        assert(driver.emit(rig.owner,lease,Phase::Down,0,{10,20},false)==Delivery::Rejected&&driver.rejectedCode()==Code::LicenseRequired);
        assert(rig.downs==0&&driver.release(rig.owner,lease));driver.endOperation();}
    {Rig rig;NativeDriver driver(rig.broker,rig.owner,rig.run);
        assert(driver.beginOperation(Operation::TouchTap)==Code::OK);const auto deadline=rig.run->deadline;
        rig.run->endpoint.authorize=[&]{rig.clock=deadline;return Code::OK;};
        auto result=execute(rig.plan(1),rig.owner,driver);driver.endOperation();
        assert(result.code==Code::Timeout&&!result.started&&rig.downs==0);}
    {InputBroker broker;Owner owner{1,2,3};uint64_t lease=0;
        assert(broker.acquire(owner,1,lease)==Code::OK);
        {InputBroker::Configuration change(broker);assert(!change);}
        {InputBroker::Configuration read(broker,false);assert(read);}
        assert(broker.release(owner,lease));{InputBroker::Configuration change(broker);assert(change);}}
    {NativeEndpoint original=nativeEndpointSnapshot();NativeEndpoint endpoint;
        endpoint.platform=NativePlatform::Rootfull;endpoint.authorize=[]{return Code::LicenseRequired;};
        endpoint.geometry=[](double &w,double &h){w=200;h=300;return true;};endpoint.emit=[](Phase,unsigned,const Point &,bool){return Delivery::Rejected;};
        installNativeEndpoint(endpoint);assert(TLinkNativePlatformFromOtherTranslationUnit()==NativePlatform::Rootfull);
        auto root=nativeDriver("rootfull","native",[]{return Code::OK;});assert(root&&root->availability()==Code::LicenseRequired);
        const auto generation=root->geometryGeneration();assert(generation>0);
        endpoint.authorize=[]{return Code::OK;};
        installNativeEndpoint(endpoint);
        assert(root->availability()==Code::ContextChanged); // same extent does not reuse a registration
        auto replacement=nativeDriver("rootfull","native",[]{return Code::OK;});
        assert(replacement&&replacement->geometryGeneration()>generation&&replacement->availability()==Code::OK);
        uint64_t lease=0;const auto owner=replacement->owner();
        assert(replacement->beginOperation(Operation::TouchTap)==Code::OK);
        assert(replacement->acquire(owner,1,lease)==Code::OK);
        const auto before=replacement->geometryGeneration();
        installNativeEndpoint(endpoint); // configuration cannot replace a live owner
        assert(nativeEndpointSnapshot().generation==before);
        assert(replacement->release(owner,lease));replacement->endOperation();
        assert(!nativeDriver("rootfull","helper",[]{return Code::OK;}));assert(!nativeDriver("trollstore","native",[]{return Code::OK;}));
        installNativeEndpoint(original);}
    puts("SDK v2 native endpoint units, run deadlines, revoke and platform/transport isolation fixtures PASS; device behavior not qualified.");
}
