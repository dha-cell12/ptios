// Reuse the existing retain-counted harness and CURRENT extracted production
// injectors. The historical regression main remains compiled but is run in its
// separate executable; this executable starts with a fresh process broker.
#define main TLinkHistoricalTouchFixtureMain
#include "touch-safety-test.cpp"
#undef main
#include "../shared/jsruntime/TLinkJSTouchBrokerDriver.h"
using namespace TLinkJSSDK;
using namespace TLinkJSSDK::Touch;
int main(){
    reset();InputBroker &broker=processInputBroker();Owner owner{1,2,3};uint64_t lease=0;
    assert(broker.acquire(owner,1,lease)==Code::OK);
    TLinkTouchPoint point{TOUCH_DOWN,0,10,20};
    assert(!performTouchFrame(&point,1)&&createAttempts==0&&dispatchCount==0);
    assert(!inject("1"+field(TOUCH_DOWN,0))&&createAttempts==0);
    {InputBroker::Auxiliary diagnostic(broker);assert(!diagnostic);}
    {
        InputClaimScope claim(broker,owner,lease);
        assert(performTouchFrame(&point,1)&&dispatchCount==1&&liveEvents==0);
        int created=createAttempts;
        point.index=1;assert(!performTouchFrame(&point,1)&&createAttempts==created);point.index=0;
        {InputClaimScope foreign(broker,Owner{9,2,3},lease);point.type=TOUCH_UP;assert(!performTouchFrame(&point,1));}
        assert(dispatchCount==1&&broker.check(owner,lease)==Code::OK);
        failAt=createAttempts+1;assert(!performTouchFrame(&point,1)&&dispatchCount==1);
        failAt=-1;assert(performTouchFrame(&point,1)&&dispatchCount==2&&liveEvents==0);
    }
    assert(broker.release(owner,lease));
    assert(inject("1"+field(TOUCH_DOWN,19)));
    assert(broker.acquire(owner,1,lease)==Code::Busy);
    assert(inject("1"+field(TOUCH_UP,19)));
    uint64_t previous=0;assert(broker.acquire(owner,1,previous)==Code::OK&&broker.release(owner,previous));
    assert(broker.acquire(owner,1,lease)==Code::OK&&lease!=previous);
    {InputClaimScope stale(broker,owner,previous);assert(!performTouchFrame(&point,1));}
    assert(broker.release(owner,lease));

    uint64_t clock=1;DriverCallbacks callbacks;
    callbacks.admission=[]{return Code::OK;};
    callbacks.geometry=[](double &w,double &h){w=device_screen_width;h=device_screen_height;return true;};
    callbacks.now=[&]{return clock;};callbacks.waitUntil=[&](uint64_t ns){clock=ns;return Code::OK;};
    callbacks.emit=[](Phase phase,unsigned finger,const Point &p,bool){
        TLinkTouchPoint frame{phase==Phase::Down?TOUCH_DOWN:phase==Phase::Move?TOUCH_MOVE:TOUCH_UP,int(finger),int(p.x),int(p.y)};
        return performTouchFrame(&frame,1)?Delivery::Accepted:Delivery::Rejected;
    };
    BrokerDriver driver(broker,owner,callbacks);Command tap;tap.durationMs=21;tap.points={{10,20}};
    Plan plan;assert(prepare({tap},device_screen_width,device_screen_height,plan)==Code::OK);
    const int before=dispatchCount;Result result=execute(plan,owner,driver);
    assert(result.code==Code::OK&&result.cleanupComplete&&result.frames==2&&dispatchCount==before+2&&clock==21000001);
    assert(inputClaim().broker==nullptr&&liveEvents==0);
    // No HID client/known no dispatch must not publish active fingers or issue
    // a speculative cleanup UP. The same lease can then be acquired again.
    callbacks.emit=[](Phase phase,unsigned finger,const Point &p,bool){
        const TLinkTouchPoint frame{phase==Phase::Down?TOUCH_DOWN:phase==Phase::Move?TOUCH_MOVE:TOUCH_UP,int(finger),int(p.x),int(p.y)};
        return observeDispatch([&]{return performTouchFrame(&frame,1);});
    };
    BrokerDriver unavailable(broker,owner,callbacks);sdkDelivery=Delivery::Rejected;
    const int rejectedBefore=dispatchCount;result=execute(plan,owner,unavailable);
    assert(result.code==Code::BackendUnavailable&&!result.started&&result.frames==0&&result.cleanupComplete&&dispatchCount==rejectedBefore&&liveEvents==0);
    assert(inputClaim().broker==nullptr&&dispatchCapture()==nullptr);
    for(const auto &state:eventsToAppend)assert(state[EVENT_VALID_INDEX]==NOT_VALID);
    sdkDelivery=Delivery::Accepted;
    assert(execute(plan,owner,unavailable).code==Code::OK);
    callbacks.beforeDispatch=[]{return Code::Timeout;};BrokerDriver expired(broker,owner,callbacks);
    const int expiredBefore=dispatchCount;result=execute(plan,owner,expired);
    assert(result.code==Code::Timeout&&!result.started&&result.cleanupComplete&&dispatchCount==expiredBefore&&liveEvents==0);
    puts("SDK v2 CURRENT native injector lease/RAW isolation and direct numeric adapter fixture PASS; device dispatch not qualified.");
    return 0;
}
