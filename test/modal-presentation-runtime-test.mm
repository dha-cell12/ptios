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
    CFOptionFlags flags=0;
    unsigned creates=0,receives=0,cancels=0,releases=0;
    double ttl=0;
};
static Service service;
static NSDictionary *lastDictionary;
static NSMutableArray *pending;
static CFUserNotificationRef modalCreate(CFAllocatorRef allocator,CFTimeInterval ttl,CFOptionFlags flags,SInt32 *error,CFDictionaryRef dictionary){
    assert(![NSThread isMainThread]&&!allocator&&ttl>=0.001&&ttl<=30.0&&flags==kCFUserNotificationPlainAlertLevel&&error&&dictionary);
    std::unique_lock<std::mutex> lock(service.lock);assert(!service.active);
    ++service.creates;service.ttl=ttl;lastDictionary=[(__bridge NSDictionary *)dictionary copy];
    service.changed.notify_all();service.changed.wait(lock,[]{return !service.holdCreate;});
    *error=service.createError?17:0;
    if(service.makeNull)return nullptr;
    const auto token=CFDictionaryCreateMutable(nullptr,0,&kCFTypeDictionaryKeyCallBacks,&kCFTypeDictionaryValueCallBacks);
    assert(token&&token!=service.legacy);
    service.active=reinterpret_cast<CFUserNotificationRef>(token);
    service.ready=false;service.terminal=false;service.changed.notify_all();
    return service.active;
}
static SInt32 modalReceive(CFUserNotificationRef reference,CFTimeInterval timeout,CFOptionFlags *flags){
    assert(![NSThread isMainThread]&&timeout>=0.001&&timeout<=0.05&&flags);
    std::unique_lock<std::mutex> lock(service.lock);
    assert(reference&&reference==service.active&&reference!=service.legacy);
    ++service.receives;service.changed.notify_all();
    service.changed.wait(lock,[]{return !service.holdReceive;});
    if(service.receiveError){service.receiveError=false;return 71;}
    if(service.noFlagsOnce){service.noFlagsOnce=false;return 0;}
    if(service.terminal)return 0; // A consumed reference cannot manufacture a button-zero acknowledgement.
    if(!service.changed.wait_for(lock,std::chrono::duration<double>(timeout),[]{return service.ready;}))return MACH_RCV_TIMED_OUT;
    *flags=service.flags;service.ready=false;service.terminal=true;
    return 0;
}
static SInt32 modalCancel(CFUserNotificationRef reference){
    assert(![NSThread isMainThread]);
    std::lock_guard<std::mutex> lock(service.lock);
    assert(reference&&reference==service.active&&reference!=service.legacy&&!service.terminal);
    ++service.cancels;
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
    assert(result.code==M::Code::OK&&result.accepted&&result.closed&&result.decision==expected&&result.choiceIndex==index);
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
        auto caller=call(result,alert,stop);waitPending();auto transport=startPending();waitActive();stopped.store(true);
        caller.join();transport.join();
        assert(result.code==M::Code::OutcomeUncertain&&result.accepted&&!result.closed&&sSDKModalInFlight.load());
        const auto old=counts();assert(old.creates==1&&old.cancels==1&&old.releases==1);
        auto refused=call(result,dialog);refused.join();
        assert(result.code==M::Code::Busy&&!result.accepted&&counts().creates==1&&!pendingCount());
        CFRelease(service.legacy);puts("Missing terminal receipt after cancel: fail-closed owner slot, no replacement.");return 0;
    }
    if(argc==2&&std::string(argv[1])=="--create-null"){
        service.makeNull=true;service.createError=true;
        auto caller=call(result,alert);waitPending();auto transport=startPending();caller.join();transport.join();
        assert(result.code==M::Code::OutcomeUncertain&&result.accepted&&!result.closed&&sSDKModalInFlight.load());
        auto refused=call(result,dialog);refused.join();
        assert(result.code==M::Code::Busy&&!result.accepted&&counts().creates==1&&counts().cancels==0&&!pendingCount());
        CFRelease(service.legacy);puts("Null create after effect commit: fail-closed no-handle uncertainty.");return 0;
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
    // OS cancellation/scene withdrawal or malformed flags are never a user
    // Cancel button. Exact terminal receipt still retires this reference.
    for(CFOptionFlags flags:{CFOptionFlags(kCFUserNotificationCancelResponse),CFOptionFlags(256),CFOptionFlags(kCFUserNotificationOtherResponse)}){
        const Counts before=counts();
        auto caller=call(result,alert);waitPending();auto transport=startPending();waitActive();respond(flags);
        caller.join();transport.join();requireClosed();
        assert(result.code==M::Code::OutcomeUncertain&&result.accepted&&result.closed&&result.decision==M::Decision::None);
        assert(counts().creates==before.creates+1&&counts().cancels==before.cancels);
    }
    std::atomic<bool> stopped{false};
    const M::Stop stop=[&]{return stopped.load()?M::Code::Cancelled:M::Code::OK;};
    {
        const Counts before=counts();
        auto caller=call(result,alert,stop);waitPending();stopped.store(true);caller.join();
        assert(result.code==M::Code::Cancelled&&!result.accepted&&!result.closed&&sSDKModalInFlight.load());
        auto transport=startPending();transport.join();requireClosed();
        assert(counts().creates==before.creates&&counts().releases==before.releases);stopped.store(false);
    }
    {
        const Counts before=counts();
        auto caller=call(result,dialog,stop);waitPending();auto transport=startPending();waitActive();stopped.store(true);
        caller.join();transport.join();requireClosed();stopped.store(false);
        assert(result.code==M::Code::Cancelled&&result.accepted&&result.closed&&result.decision==M::Decision::None);
        assert(counts().cancels==before.cancels+1);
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
        assert(result.code==M::Code::Cancelled&&result.accepted&&result.closed&&result.decision==M::Decision::None);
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
        {std::lock_guard<std::mutex> lock(service.lock);assert(service.ttl<=1.5&&service.ttl>0);}
        caller.join();transport.join();requireClosed();
        assert(result.code==M::Code::Timeout&&result.accepted&&result.closed&&result.decision==M::Decision::None);
        assert(counts().cancels==before.cancels+1);
    }
    {
        // A transport returning after the caller deadline/grace still owns
        // cleanup, never a new decision. Terminal receipt can retire it.
        {std::lock_guard<std::mutex> lock(service.lock);service.holdCreate=true;}
        auto shortPlan=alert;shortPlan.timeoutMs=1000;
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
        assert(result.code==M::Code::OutcomeUncertain&&result.accepted&&result.closed&&result.decision==M::Decision::None);
        assert(counts().creates==before.creates+1&&counts().releases==before.releases+1&&counts().cancels==before.cancels+1);
        {std::lock_guard<std::mutex> lock(service.lock);service.createError=false;service.receiveError=false;}
    }
    {
        // A nominal receive success with unchanged output flags is not a
        // button-zero response. Exact cancel/drain remains necessary.
        {std::lock_guard<std::mutex> lock(service.lock);service.noFlagsOnce=true;}
        const auto before=counts();auto caller=call(result,alert);waitPending();auto transport=startPending();
        caller.join();transport.join();requireClosed();
        assert(result.code==M::Code::OutcomeUncertain&&result.accepted&&result.closed&&result.decision==M::Decision::None);
        assert(counts().creates==before.creates+1&&counts().cancels==before.cancels+1);
    }
    // Later requests can never cancel or receive on an earlier or unrelated handle.
    assert(counts().creates==counts().releases&&!pendingCount());
    CFRelease(service.legacy);
    puts("Controlled Apple Root modal service: fixed plain notifications, exact button/owner, worker/ref cleanup, system cancellation, bounds, deadline, no replay/key takeover and no device qualification.");
}return 0;}
