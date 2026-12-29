#import <Foundation/Foundation.h>
#import <CoreFoundation/CFUserNotification.h>
#include <mach/message.h>
#include <dispatch/dispatch.h>
#include <cassert>
#include <thread>
#include <chrono>
#include <cstdio>
#include <mutex>
#include <condition_variable>
#include "../shared/jsruntime/TLinkJSModalCore.h"
namespace M=TLinkJSSDK::Modal;

// Controlled system-notification transport. It intentionally does not claim
// that macOS stand-ins prove iOS visibility, foreground stacking or button hit.
struct Service {
    std::mutex lock;
    std::condition_variable changed;
    CFUserNotificationRef active=nullptr;
    CFTypeRef legacy=nullptr;
    bool ready=false,terminal=false,holdCreate=false,holdReceive=false;
    bool acknowledgeCancel=true,makeNull=false,createError=false,receiveError=false,noFlagsOnce=false;
    bool naturalExpiry=false,consumeWithoutFlags=false;
    std::chrono::steady_clock::time_point expiry;
    CFOptionFlags flags=0;
    unsigned creates=0,receives=0,cancels=0,releases=0;
    double ttl=0;
};
static Service service;
static NSDictionary *lastDictionary;
static NSMutableArray *pending;
static CFUserNotificationRef modalCreate(CFAllocatorRef allocator,CFTimeInterval ttl,CFOptionFlags flags,SInt32 *error,CFDictionaryRef dictionary){
    assert(![NSThread isMainThread]&&!allocator&&ttl>=1.0&&ttl<=30.0&&std::floor(ttl)==ttl&&
        flags==kCFUserNotificationPlainAlertLevel&&error&&dictionary);
    std::unique_lock<std::mutex> lock(service.lock);assert(!service.active);
    ++service.creates;service.ttl=ttl;lastDictionary=[(__bridge NSDictionary *)dictionary copy];
    service.changed.notify_all();service.changed.wait(lock,[]{return !service.holdCreate;});
    *error=service.createError?17:0;
    if(service.makeNull)return nullptr;
    const auto token=CFDictionaryCreateMutable(nullptr,0,&kCFTypeDictionaryKeyCallBacks,&kCFTypeDictionaryValueCallBacks);
    assert(token&&token!=service.legacy);
    service.active=reinterpret_cast<CFUserNotificationRef>(token);
    service.ready=false;service.terminal=false;
    service.expiry=std::chrono::steady_clock::now()+std::chrono::seconds(static_cast<int>(ttl));
    service.changed.notify_all();
    return service.active;
}
static SInt32 modalReceive(CFUserNotificationRef reference,CFTimeInterval timeout,CFOptionFlags *flags){
    assert(![NSThread isMainThread]&&timeout>=0.001&&timeout<=0.05&&flags);
    std::unique_lock<std::mutex> lock(service.lock);
    assert(reference&&reference==service.active&&reference!=service.legacy);
    ++service.receives;service.changed.notify_all();
    service.changed.wait(lock,[]{return !service.holdReceive;});
    if(service.receiveError){service.receiveError=false;return 71;}
    if(service.noFlagsOnce){service.noFlagsOnce=false;if(service.consumeWithoutFlags)service.terminal=true;return 0;}
    if(service.terminal)return 0; // A consumed reference cannot manufacture a button-zero acknowledgement.
    const auto end=std::chrono::steady_clock::now()+std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(timeout));
    const auto receiveEnd=service.naturalExpiry?std::min(end,service.expiry):end;
    if(!service.changed.wait_until(lock,receiveEnd,[]{return service.ready;})){
        if(!service.naturalExpiry||std::chrono::steady_clock::now()<service.expiry)return MACH_RCV_TIMED_OUT;
        // Controlled model of Apple's documented expiry response. This is
        // not a claim that the private physical iOS service has been run.
        service.ready=true;service.flags=kCFUserNotificationCancelResponse;
    }
    *flags=service.flags;service.ready=false;service.terminal=true;
    return 0;
}
static SInt32 modalCancel(CFUserNotificationRef reference){
    assert(![NSThread isMainThread]);
    std::lock_guard<std::mutex> lock(service.lock);
    assert(reference&&reference==service.active&&reference!=service.legacy);
    ++service.cancels;
    if(service.terminal)return 0; // The real consumed CF reference may no-op. Not evidence.
    if(service.acknowledgeCancel&&!service.ready){service.ready=true;service.flags=kCFUserNotificationCancelResponse;}
    service.changed.notify_all();
    return 0; // Transport send, not an acknowledgement that the UI closed.
}
static void modalRelease(CFTypeRef reference){
    assert(![NSThread isMainThread]);
    {
        std::lock_guard<std::mutex> lock(service.lock);
        assert(reference&&reference==service.active&&reference!=service.legacy);
        ++service.releases;service.active=nullptr;service.changed.notify_all();
    }
    CFRelease(reference);
}
static NSUInteger pendingCount(){@synchronized(pending){return pending.count;}}
static void modalAsync(dispatch_queue_t queue,dispatch_block_t block){
    assert(queue==dispatch_get_global_queue(QOS_CLASS_UTILITY,0));
    @synchronized(pending){[pending addObject:[block copy]];}
}
#define CFUserNotificationCreate modalCreate
#define CFUserNotificationReceiveResponse modalReceive
#define CFUserNotificationCancel modalCancel
#define CFRelease modalRelease
#define dispatch_async modalAsync
#include "../pccontrol/ModalPresentation.inc"
#undef dispatch_async
#undef CFRelease
#undef CFUserNotificationCancel
#undef CFUserNotificationReceiveResponse
#undef CFUserNotificationCreate
template<class Predicate> static void requireEventually(Predicate predicate,const char *phase){
    for(unsigned i=0;i<3000&&!predicate();++i)std::this_thread::sleep_for(std::chrono::milliseconds(1));
    if(!predicate()){
        std::lock_guard<std::mutex> lock(service.lock);
        fprintf(stderr,"Modal service fixture phase=%s inFlight=%d creates=%u receives=%u cancels=%u releases=%u active=%d\n",
            phase,int(sSDKModalInFlight.load()),service.creates,service.receives,service.cancels,service.releases,int(service.active!=nullptr));
    }
    assert(predicate());
}
static void waitPending(){requireEventually([]{return pendingCount()==1;},"pending");}
static std::thread startPending(){
    assert([NSThread isMainThread]);dispatch_block_t block=nil;
    @synchronized(pending){assert(pending.count==1);block=(dispatch_block_t)pending[0];[pending removeObjectAtIndex:0];}
    return std::thread([block]{@autoreleasepool{block();}});
}
static void waitActive(){
    requireEventually([]{std::lock_guard<std::mutex> lock(service.lock);return service.active!=nullptr;},"service active");
}
static void respond(CFOptionFlags flags){
    std::lock_guard<std::mutex> lock(service.lock);
    assert(service.active&&!service.ready&&!service.terminal);
    service.ready=true;service.flags=flags;service.changed.notify_all();
}
struct Counts{unsigned creates,receives,cancels,releases;};
static Counts counts(){
    std::lock_guard<std::mutex> lock(service.lock);
    return {service.creates,service.receives,service.cancels,service.releases};
}
static void requireClosed(){
    assert(!sSDKModalInFlight.load());
    std::lock_guard<std::mutex> lock(service.lock);assert(!service.active);
}
static void requireButtons(NSArray<NSString *> *buttons,NSString *message){
    std::lock_guard<std::mutex> lock(service.lock);
    assert(lastDictionary.count==buttons.count+2);
    assert([lastDictionary[(__bridge NSString *)kCFUserNotificationAlertHeaderKey] isEqual:@"PTIOS Script"]);
    assert([lastDictionary[(__bridge NSString *)kCFUserNotificationAlertMessageKey] isEqual:message]);
    NSArray *keys=@[(__bridge NSString *)kCFUserNotificationDefaultButtonTitleKey,
        (__bridge NSString *)kCFUserNotificationAlternateButtonTitleKey,(__bridge NSString *)kCFUserNotificationOtherButtonTitleKey];
    for(NSUInteger i=0;i<keys.count;++i){
        if(i<buttons.count)assert([lastDictionary[keys[i]] isEqual:buttons[i]]);
        else assert(!lastDictionary[keys[i]]);
    }
}
static const M::Owner owner{"root-modal-fixture",1};
static const M::Stop allowed=[]{return M::Code::OK;};
static M::Plan alertPlan(){M::Plan plan;plan.text="native fixture";return plan;}
static M::Plan dialogPlan(size_t n){M::Plan plan;plan.kind=M::Kind::Dialog;plan.text="choose";plan.choices={"First"};if(n==2)plan.choices.push_back("Second");return plan;}
static std::thread call(M::Response &result,const M::Plan &plan,const M::Stop &stop=allowed){
    return std::thread([&,plan,stop]{@autoreleasepool{result=TLinkPresentSDKRootModal(owner,plan,stop);}});
}
static void buttonCase(const M::Plan &plan,NSArray<NSString *> *labels,NSString *message,CFOptionFlags flags,M::Decision expected,uint32_t index){
    const Counts before=counts();M::Response result;
    auto caller=call(result,plan);waitPending();auto transport=startPending();waitActive();
    requireButtons(labels,message);
    M::Response concurrent;std::thread busy([&]{@autoreleasepool{concurrent=TLinkPresentSDKRootModal(M::Owner{"other",1},plan,allowed);}});busy.join();
    assert(concurrent.code==M::Code::Busy&&!concurrent.accepted&&!pendingCount());
    respond(flags);caller.join();transport.join();requireClosed();
    assert(result.code==M::Code::OK&&result.accepted&&result.closed&&result.decision==expected&&result.choiceIndex==index&&
        M::transportConsistent(result)&&result.transport.retirement==M::Retirement::Receipt&&
        result.transport.responseFlagClass==0&&result.transport.receiveStatus==0);
    const auto after=counts();assert(after.creates==before.creates+1&&after.releases==before.releases+1&&after.cancels==before.cancels);
}
int main(int argc,char **argv){@autoreleasepool{
    pending=[NSMutableArray array];
    service.legacy=CFDictionaryCreateMutable(nullptr,0,&kCFTypeDictionaryKeyCallBacks,&kCFTypeDictionaryValueCallBacks);
    const auto alert=alertPlan(),one=dialogPlan(1),dialog=dialogPlan(2);
    M::Response result;
    // Separate process cases prove fail-closed admission is not reset by a new owner.
    if(argc==2&&std::string(argv[1])=="--cancel-unack"){
        service.acknowledgeCancel=false;
        std::atomic<bool> stopped{false};const M::Stop stop=[&]{return stopped.load()?M::Code::Cancelled:M::Code::OK;};
        auto bounded=alert;bounded.timeoutMs=2000;
        auto caller=call(result,bounded,stop);waitPending();auto transport=startPending();waitActive();stopped.store(true);
        caller.join();assert(result.transport.retirement==M::Retirement::Pending&&M::transportConsistent(result));
        transport.join();
        assert(result.code==M::Code::OutcomeUncertain&&result.accepted&&!result.closed&&sSDKModalInFlight.load());
        const auto old=counts();assert(old.creates==1&&old.cancels==1&&old.releases==1);
        auto refused=call(result,dialog);refused.join();
        assert(result.code==M::Code::Busy&&!result.accepted&&counts().creates==1&&!pendingCount());
        CFRelease(service.legacy);puts("Missing terminal receipt after cancel: fail-closed owner slot, no replacement.");return 0;
    }
    if(argc==2&&std::string(argv[1])=="--create-null"){
        service.makeNull=true;service.createError=true;
        auto caller=call(result,alert);waitPending();auto transport=startPending();caller.join();transport.join();
        assert(result.code==M::Code::OutcomeUncertain&&result.accepted&&!result.closed&&sSDKModalInFlight.load()&&
            result.transport.retirement==M::Retirement::Quarantined&&M::transportConsistent(result)&&
            result.transport.createReturned&&result.transport.createStatus==17&&!result.transport.cancelAttempted);
        auto refused=call(result,dialog);refused.join();
        assert(result.code==M::Code::Busy&&!result.accepted&&counts().creates==1&&counts().cancels==0&&!pendingCount());
        CFRelease(service.legacy);puts("Null create after effect commit: fail-closed no-handle uncertainty.");return 0;
    }
    if(argc==2&&std::string(argv[1])=="--consumed-sentinel"){
        service.noFlagsOnce=true;service.consumeWithoutFlags=true;
        auto caller=call(result,alert);waitPending();auto transport=startPending();caller.join();transport.join();
        assert(result.code==M::Code::OutcomeUncertain&&result.accepted&&!result.closed&&sSDKModalInFlight.load()&&
            result.transport.retirement==M::Retirement::Quarantined&&M::transportConsistent(result)&&
            result.transport.receiveReturned&&result.transport.receiveStatus==0&&result.transport.responseFlagClass==-1&&
            result.transport.cancelReturned&&result.transport.cancelStatus==0&&result.transport.receiveFault);
        const auto prior=counts();auto refused=call(result,dialog);refused.join();
        assert(result.code==M::Code::Busy&&!result.accepted&&counts().creates==prior.creates&&!pendingCount());
        CFRelease(service.legacy);puts("Consumed success/no flags and cancel no-op: no false receipt or slot reset.");return 0;
    }
    assert(argc==1);
    assert(TLinkPresentSDKRootModal(owner,alert,allowed).code==M::Code::Busy&&!pendingCount());
    auto tooMany=dialog;tooMany.choices.push_back("Third");
    auto invalid=call(result,tooMany);invalid.join();
    assert(result.code==M::Code::InvalidArgument&&!result.accepted&&!pendingCount()&&counts().creates==0);
    buttonCase(alert,@[@"OK",@"Cancel"],@"native fixture",kCFUserNotificationDefaultResponse,M::Decision::Confirmed,0);
    buttonCase(alert,@[@"OK",@"Cancel"],@"native fixture",kCFUserNotificationAlternateResponse,M::Decision::Cancelled,0);
    buttonCase(one,@[@"1. First",@"Cancel"],@"choose",kCFUserNotificationDefaultResponse,M::Decision::Selected,0);
    buttonCase(one,@[@"1. First",@"Cancel"],@"choose",kCFUserNotificationAlternateResponse,M::Decision::Cancelled,0);
    buttonCase(dialog,@[@"1. First",@"2. Second",@"Cancel"],@"choose",kCFUserNotificationDefaultResponse,M::Decision::Selected,0);
    buttonCase(dialog,@[@"1. First",@"2. Second",@"Cancel"],@"choose",kCFUserNotificationAlternateResponse,M::Decision::Selected,1);
    buttonCase(dialog,@[@"1. First",@"2. Second",@"Cancel"],@"choose",kCFUserNotificationOtherResponse,M::Decision::Cancelled,0);
    // Exact service expiry and malformed flags never become a user Cancel.
    // Their distinct result still preserves exact transport retirement.
    for(CFOptionFlags flags:{CFOptionFlags(kCFUserNotificationCancelResponse),CFOptionFlags(256),CFOptionFlags(kCFUserNotificationOtherResponse)}){
        const Counts before=counts();
        auto caller=call(result,alert);waitPending();auto transport=startPending();waitActive();respond(flags);
        caller.join();transport.join();requireClosed();
        assert(result.code==(flags==kCFUserNotificationCancelResponse?M::Code::Timeout:M::Code::OutcomeUncertain)&&
            result.accepted&&result.closed&&result.decision==M::Decision::None&&M::transportConsistent(result)&&
            result.transport.retirement==M::Retirement::Receipt&&
            result.transport.responseFlagClass==(flags<3?0:flags==3?3:4));
        assert(counts().creates==before.creates+1&&counts().cancels==before.cancels);
    }
    {
        // Service expiry at integer TTL before the local fractional deadline.
        auto plan=alert;plan.timeoutMs=1900;
        {std::lock_guard<std::mutex> lock(service.lock);service.naturalExpiry=true;}
        const auto before=counts();auto caller=call(result,plan);waitPending();auto transport=startPending();waitActive();
        caller.join();transport.join();requireClosed();
        assert(result.code==M::Code::Timeout&&result.accepted&&result.closed&&result.decision==M::Decision::None&&
            M::transportConsistent(result)&&result.transport.stop==M::Code::OK&&
            result.transport.serviceTTLSeconds==1&&result.transport.responseFlagClass==3&&
            !result.transport.cancelAttempted&&counts().cancels==before.cancels);
        {std::lock_guard<std::mutex> lock(service.lock);service.naturalExpiry=false;}
        // A new, independent request after exact expiry receipt, not a replay.
        buttonCase(dialog,@[@"1. First",@"2. Second",@"Cancel"],@"choose",kCFUserNotificationAlternateResponse,M::Decision::Selected,1);
    }
    {
        // Clipped subsecond parent budget: no effect, never a zero/infinite CF TTL.
        const auto before=counts();std::thread caller([&]{@autoreleasepool{
            auto budget=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(0.8),512);
            TLinkNativeBudgetScope scope(budget);result=TLinkPresentSDKRootModal(owner,alert,allowed);
        }});
        waitPending();auto transport=startPending();caller.join();transport.join();requireClosed();
        assert(result.code==M::Code::Timeout&&!result.accepted&&!result.closed&&
            (result.transport.retirement==M::Retirement::NoEffect||result.transport.retirement==M::Retirement::Pending)&&
            M::transportConsistent(result)&&counts().creates==before.creates&&result.transport.serviceTTLSeconds==0);
    }
    {
        // The exact 1000ms input is valid but the worker cannot send a zero
        // TTL after any elapsed setup time; no automatic extension.
        auto plan=alert;plan.timeoutMs=1000;const auto before=counts();
        auto caller=call(result,plan);waitPending();auto transport=startPending();caller.join();transport.join();requireClosed();
        assert(result.code==M::Code::Timeout&&!result.accepted&&!result.closed&&counts().creates==before.creates&&
            (result.transport.retirement==M::Retirement::NoEffect||result.transport.retirement==M::Retirement::Pending)&&
            M::transportConsistent(result));
    }
    std::atomic<bool> stopped{false};
    const M::Stop stop=[&]{return stopped.load()?M::Code::Cancelled:M::Code::OK;};
    {
        const Counts before=counts();
        auto caller=call(result,alert,stop);waitPending();stopped.store(true);caller.join();
        assert(result.code==M::Code::Cancelled&&!result.accepted&&!result.closed&&sSDKModalInFlight.load()&&
            result.transport.retirement==M::Retirement::Pending&&M::transportConsistent(result));
        auto transport=startPending();transport.join();requireClosed();
        assert(counts().creates==before.creates&&counts().releases==before.releases);stopped.store(false);
    }
    {
        const Counts before=counts();
        auto caller=call(result,dialog,stop);waitPending();auto transport=startPending();waitActive();stopped.store(true);
        caller.join();transport.join();requireClosed();stopped.store(false);
        assert(result.code==M::Code::Cancelled&&result.accepted&&result.closed&&result.decision==M::Decision::None);
        assert(counts().cancels==before.cancels+1&&result.transport.retirement==M::Retirement::Receipt&&
            result.transport.responseFlagClass==3&&result.transport.cancelAttempted&&M::transportConsistent(result));
    }
    {
        // Late exact terminal after the caller's 250ms grace; only this ref
        // is still retained. Never reissue create/cancel or expose a decision.
        {std::lock_guard<std::mutex> lock(service.lock);service.acknowledgeCancel=false;}
        auto plan=dialog;plan.timeoutMs=3000;const auto before=counts();
        auto caller=call(result,plan,stop);waitPending();auto transport=startPending();waitActive();stopped.store(true);
        caller.join();assert(result.code==M::Code::OutcomeUncertain&&result.accepted&&!result.closed&&
            result.transport.retirement==M::Retirement::Pending&&M::transportConsistent(result));
        M::Response busy;auto other=call(busy,alert);other.join();
        assert(busy.code==M::Code::Busy&&!busy.accepted&&counts().creates==before.creates+1);
        respond(kCFUserNotificationCancelResponse);transport.join();requireClosed();stopped.store(false);
        assert(counts().cancels==before.cancels+1&&counts().releases==before.releases+1);
        {std::lock_guard<std::mutex> lock(service.lock);service.acknowledgeCancel=true;}
        buttonCase(alert,@[@"OK",@"Cancel"],@"native fixture",kCFUserNotificationDefaultResponse,M::Decision::Confirmed,0);
    }
    {
        // A late button racing stop must not be published as a decision.
        {std::lock_guard<std::mutex> lock(service.lock);service.holdReceive=true;}
        const auto before=counts();
        auto caller=call(result,dialog,stop);waitPending();auto transport=startPending();waitActive();
        requireEventually([&]{return counts().receives>before.receives;},"late button receive entered");
        stopped.store(true);respond(kCFUserNotificationAlternateResponse);
        {std::lock_guard<std::mutex> lock(service.lock);service.holdReceive=false;service.changed.notify_all();}
        caller.join();transport.join();requireClosed();stopped.store(false);
        assert(result.code==M::Code::Cancelled&&result.accepted&&result.closed&&result.decision==M::Decision::None&&
            result.transport.responseFlagClass==0&&M::transportConsistent(result)); // late button index not disclosed
        assert(counts().creates==before.creates+1);
    }
    {
        // A stuck service create cannot keep the script caller or main blocked.
        {std::lock_guard<std::mutex> lock(service.lock);service.holdCreate=true;}
        const auto before=counts();
        auto caller=call(result,alert,stop);waitPending();auto transport=startPending();
        requireEventually([&]{return counts().creates==before.creates+1;},"blocked create committed");
        stopped.store(true);caller.join();
        assert(result.code==M::Code::OutcomeUncertain&&result.accepted&&!result.closed&&sSDKModalInFlight.load());
        M::Response other;auto refused=call(other,dialog);refused.join();
        assert(other.code==M::Code::Busy&&!other.accepted&&counts().creates==before.creates+1);
        {std::lock_guard<std::mutex> lock(service.lock);service.holdCreate=false;service.changed.notify_all();}
        transport.join();requireClosed();stopped.store(false);
        assert(counts().cancels==before.cancels+1);
    }
    {
        // Parent deadline is included in the service TTL and both bounded waits.
        auto shortPlan=alert;shortPlan.timeoutMs=3000;
        const auto before=counts();
        std::thread caller([&]{@autoreleasepool{
            auto budget=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(1.5),512);
            TLinkNativeBudgetScope scope(budget);result=TLinkPresentSDKRootModal(owner,shortPlan,allowed);
        }});
        waitPending();auto transport=startPending();waitActive();
        {std::lock_guard<std::mutex> lock(service.lock);assert(service.ttl==1.0);}
        caller.join();transport.join();requireClosed();
        assert(result.code==M::Code::Timeout&&result.accepted&&result.closed&&result.decision==M::Decision::None);
        assert(counts().cancels==before.cancels+1);
    }
    {
        // A transport returning after the caller deadline/grace still owns
        // cleanup, never a new decision. Terminal receipt can retire it.
        {std::lock_guard<std::mutex> lock(service.lock);service.holdCreate=true;}
        auto shortPlan=alert;shortPlan.timeoutMs=1700;
        const auto before=counts();auto caller=call(result,shortPlan);waitPending();auto transport=startPending();
        requireEventually([&]{return counts().creates==before.creates+1;},"deadline-stalled create committed");
        caller.join();
        assert(result.code==M::Code::OutcomeUncertain&&result.accepted&&!result.closed&&sSDKModalInFlight.load());
        {std::lock_guard<std::mutex> lock(service.lock);service.holdCreate=false;service.changed.notify_all();}
        transport.join();requireClosed();assert(counts().cancels==before.cancels+1);
    }
    for(bool createFault:{false,true}){
        {std::lock_guard<std::mutex> lock(service.lock);service.createError=createFault;service.receiveError=!createFault;}
        const auto before=counts();auto caller=call(result,alert);waitPending();auto transport=startPending();
        caller.join();transport.join();requireClosed();
        assert(result.code==M::Code::OutcomeUncertain&&result.accepted&&result.closed&&result.decision==M::Decision::None&&
            M::transportConsistent(result)&&result.transport.retirement==M::Retirement::Receipt&&result.transport.responseFlagClass==3&&
            result.transport.cancelAttempted&&result.transport.receiveFault==!createFault);
        if(!createFault)assert(result.transport.receiveFaultStatus==71);
        assert(counts().creates==before.creates+1&&counts().releases==before.releases+1&&counts().cancels==before.cancels+1);
        {std::lock_guard<std::mutex> lock(service.lock);service.createError=false;service.receiveError=false;}
    }
    {
        // A nominal receive success with unchanged output flags is not a
        // button-zero response. Exact cancel/drain remains necessary.
        {std::lock_guard<std::mutex> lock(service.lock);service.noFlagsOnce=true;}
        const auto before=counts();auto caller=call(result,alert);waitPending();auto transport=startPending();
        caller.join();transport.join();requireClosed();
        assert(result.code==M::Code::OutcomeUncertain&&result.accepted&&result.closed&&result.decision==M::Decision::None&&
            result.transport.retirement==M::Retirement::Receipt&&M::transportConsistent(result)&&
            result.transport.receiveFault&&result.transport.receiveFaultStatus==0);
        assert(counts().creates==before.creates+1&&counts().cancels==before.cancels+1);
    }
    // Later requests can never cancel or receive on an earlier or unrelated handle.
    assert(counts().creates==counts().releases&&!pendingCount());
    CFRelease(service.legacy);
    puts("Controlled Apple Root modal service: fixed plain notifications, exact button/owner, worker/ref cleanup, system cancellation, bounds, deadline, no replay/key takeover and no device qualification.");
}return 0;}
