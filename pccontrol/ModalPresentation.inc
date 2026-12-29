// SDK-only typed system notification owner. No UIKit layering, legacy globals,
// text entry, raw task tunnel, or automatic effect retry.
#include "../shared/jsruntime/TLinkJSModalCore.h"
#include "../shared/TLinkNativeBudget.h"
#if TARGET_OS_IPHONE
#include "headers/CFUserNotification.h"
#else
#include <CoreFoundation/CFUserNotification.h>
#endif
#include <mach/message.h>
#include <atomic>
#include <chrono>
#include <memory>
namespace {
using ModalCode=TLinkJSSDK::Modal::Code;
using ModalResponse=TLinkJSSDK::Modal::Response;
using ModalDecision=TLinkJSSDK::Modal::Decision;
using ModalTime=TLinkNativeClock::time_point;
struct SDKModalRequest {
    enum Phase{Pending,Committed,Aborted};
    std::atomic<int> phase{Pending};
    std::atomic<bool> finished{false};
    std::atomic<ModalCode> stopped{ModalCode::OK};
    ModalResponse result;
    dispatch_semaphore_t signal=dispatch_semaphore_create(0);
};
std::atomic<bool> sSDKModalInFlight{false};
struct SDKModalReservation {
    bool handedOff=false;
    ~SDKModalReservation(){if(!handedOff)sSDKModalInFlight.store(false,std::memory_order_release);}
};
static NSString *sdkModalString(const std::string &value){
    return [[NSString alloc] initWithBytes:value.data() length:value.size() encoding:NSUTF8StringEncoding];
}
static void sdkModalFinish(const std::shared_ptr<SDKModalRequest> &r,ModalResponse result,bool closed){
    // Only the transport owner publishes and retires this slot. A successful
    // cancel send is not a terminal reply; unknown retirement keeps it reserved.
    result.closed=result.accepted&&closed;
    const auto stopped=r->stopped.load(std::memory_order_acquire);
    if(result.code==ModalCode::OK&&stopped!=ModalCode::OK){
        result.code=stopped;result.decision=ModalDecision::None;result.choiceIndex=0;
    }
    if(result.accepted&&!closed){result.code=ModalCode::OutcomeUncertain;result.decision=ModalDecision::None;result.choiceIndex=0;}
    r->result=result;
    if(closed)sSDKModalInFlight.store(false,std::memory_order_release);
    r->finished.store(true,std::memory_order_release);
    dispatch_semaphore_signal(r->signal);
}
static ModalCode sdkModalStop(const std::shared_ptr<SDKModalRequest> &request,
    const TLinkJSSDK::Modal::Stop &stop,const ModalTime &deadline){
    const auto latched=request->stopped.load(std::memory_order_acquire);
    if(latched!=ModalCode::OK)return latched;
    ModalCode code=ModalCode::BackendUnavailable;
    @try{try{
        if(TLinkNativeClock::now()>=deadline)code=ModalCode::Timeout;
        else{
            code=stop();
            if(TLinkNativeClock::now()>=deadline)code=ModalCode::Timeout;
        }
    }catch(...){code=ModalCode::BackendUnavailable;}}
    @catch(__unused NSException *e){code=ModalCode::BackendUnavailable;}
    if(code!=ModalCode::OK){
        auto expected=ModalCode::OK;
        request->stopped.compare_exchange_strong(expected,code,std::memory_order_acq_rel);
    }
    return request->stopped.load(std::memory_order_acquire);
}
static double sdkModalRemaining(const ModalTime &deadline){
    return std::chrono::duration<double>(deadline-TLinkNativeClock::now()).count();
}
static constexpr CFOptionFlags SDKModalNoFlags=~CFOptionFlags(0);
static constexpr double SDKModalPollSeconds=0.05;
static constexpr double SDKModalMinSeconds=0.001;
static constexpr unsigned SDKModalReceiveLimit=602,SDKModalCleanupReceiveLimit=5;
// No text, choices, run identity, native reference, screen contents, or user
// input in these bounded diagnostics. The system owns actual display.
static void sdkModalDiagnostic(unsigned kind,unsigned phase,SInt32 status,unsigned polls,
    bool terminal,const ModalTime &start){
    @try {
        const auto ms=std::chrono::duration_cast<std::chrono::milliseconds>(TLinkNativeClock::now()-start).count();
        NSLog(@"[PTIOS_MODAL_SERVICE_V2] kind=%u phase=%u status=%d polls=%u terminal=%d elapsedMs=%lld",
            kind,phase,int(status),polls,int(terminal),static_cast<long long>(ms));
    } @catch(__unused NSException *e){}
}
static bool sdkModalTerminal(SInt32 status,CFOptionFlags flags){
    // The out parameter is a sentinel because a successful no-op on an
    // already consumed CF notification must never look like button zero.
    return status==0&&flags!=SDKModalNoFlags;
}
static bool sdkModalCancelAndDrain(CFUserNotificationRef notification,unsigned kind,unsigned &polls,
    const ModalTime &start){
    SInt32 cancelStatus=-1;
    @try{try{cancelStatus=CFUserNotificationCancel(notification);}catch(...){}}@catch(__unused NSException *e){}
    sdkModalDiagnostic(kind,3,cancelStatus,polls,false,start);
    // Once stopped no response may be exposed as a user decision. Drain only
    // this reference for a bounded grace, including a button racing cancel.
    // The caller's 250ms grace is independent. If transport returns late,
    // safely drain the exact cancelled object even after the caller left.
    const auto cleanupEnd=TLinkNativeClock::now()+std::chrono::milliseconds(200);
    for(unsigned i=0;i<SDKModalCleanupReceiveLimit&&sdkModalRemaining(cleanupEnd)>=SDKModalMinSeconds;++i){
        CFOptionFlags flags=SDKModalNoFlags;SInt32 status=-1;
        const double wait=std::min(SDKModalPollSeconds,sdkModalRemaining(cleanupEnd));
        if(wait<SDKModalMinSeconds)break;
        @try{try{++polls;status=CFUserNotificationReceiveResponse(notification,wait,&flags);}catch(...){}}@catch(__unused NSException *e){}
        if(sdkModalTerminal(status,flags))return true;
        if(status!=MACH_RCV_TIMED_OUT)break;
    }
    return false;
}
}
TLinkJSSDK::Modal::Response TLinkPresentSDKRootModal(
    const TLinkJSSDK::Modal::Owner &owner,const TLinkJSSDK::Modal::Plan &plan,
    const TLinkJSSDK::Modal::Stop &stop){
    namespace ModalSDK=TLinkJSSDK::Modal;
    // Neither the script wait nor a notification transport call may occupy
    // SpringBoard's main queue. The system renders and handles its own UI.
    if([NSThread isMainThread])return {ModalSDK::Code::Busy,false,ModalSDK::Decision::None,0,false};
    if(!owner.valid()||!ModalSDK::valid(plan)||!stop)return {ModalSDK::Code::InvalidArgument,false,ModalSDK::Decision::None,0,false};
    const auto start=TLinkNativeClock::now();
    const auto budget=TLinkCurrentNativeBudget();
    uint64_t deadlineNs=TLinkNativeDeadline(double(plan.timeoutMs)/1000.0);
    if(budget&&budget->deadline())deadlineNs=std::min(deadlineNs,budget->deadline());
    const ModalTime deadline=ModalTime(std::chrono::nanoseconds(deadlineNs));
    auto request=std::make_shared<SDKModalRequest>();
    if(!request->signal)return {ModalSDK::Code::BackendUnavailable,false,ModalSDK::Decision::None,0,false};
    const auto poll=stop;
    const ModalSDK::Code initial=sdkModalStop(request,poll,deadline);
    if(initial!=ModalSDK::Code::OK)return {initial,false,ModalSDK::Decision::None,0,false};
    NSString *text=sdkModalString(plan.text);if(!text)return {ModalSDK::Code::InvalidArgument,false,ModalSDK::Decision::None,0,false};
    NSMutableDictionary *keys=[@{
        (__bridge NSString *)kCFUserNotificationAlertHeaderKey:@"PTIOS Script",
        (__bridge NSString *)kCFUserNotificationAlertMessageKey:text} mutableCopy];
    const ModalSDK::Kind kind=plan.kind;
    const size_t choiceCount=plan.choices.size();
    if(kind==ModalSDK::Kind::Alert){
        keys[(__bridge NSString *)kCFUserNotificationDefaultButtonTitleKey]=@"OK";
        keys[(__bridge NSString *)kCFUserNotificationAlternateButtonTitleKey]=@"Cancel";
    }else{
        NSString *first=sdkModalString(plan.choices[0]);if(!first)return {ModalSDK::Code::InvalidArgument,false,ModalSDK::Decision::None,0,false};
        keys[(__bridge NSString *)kCFUserNotificationDefaultButtonTitleKey]=[NSString stringWithFormat:@"1. %@",first];
        if(choiceCount==1)keys[(__bridge NSString *)kCFUserNotificationAlternateButtonTitleKey]=@"Cancel";
        else{
            NSString *second=sdkModalString(plan.choices[1]);if(!second)return {ModalSDK::Code::InvalidArgument,false,ModalSDK::Decision::None,0,false};
            keys[(__bridge NSString *)kCFUserNotificationAlternateButtonTitleKey]=[NSString stringWithFormat:@"2. %@",second];
            keys[(__bridge NSString *)kCFUserNotificationOtherButtonTitleKey]=@"Cancel";
        }
    }
    NSDictionary *dictionary=[keys copy];
    bool free=false;
    if(!sSDKModalInFlight.compare_exchange_strong(free,true,std::memory_order_acq_rel))return {ModalSDK::Code::Busy,false,ModalSDK::Decision::None,0,false};
    SDKModalReservation reservation;
    dispatch_block_t work=^{
        @autoreleasepool{
        TLinkNativeBudgetScope scope(budget);
        CFUserNotificationRef notification=nullptr;
        bool attempted=false,terminal=false;
        unsigned polls=0;
        ModalResponse result{ModalSDK::Code::BackendUnavailable,false,ModalSDK::Decision::None,0,false};
        @try{try{
            ModalSDK::Code code=sdkModalStop(request,poll,deadline);
            int expected=SDKModalRequest::Pending;
            if(code==ModalSDK::Code::OK&&request->phase.compare_exchange_strong(expected,SDKModalRequest::Committed,std::memory_order_acq_rel)){
                // No effect has happened yet. Last live check, then exactly one
                // create. A concurrent stop after this point is uncertain.
                sdkModalDiagnostic(unsigned(kind),1,0,polls,false,start);
                code=sdkModalStop(request,poll,deadline);
                const double remaining=sdkModalRemaining(deadline);
                if(code==ModalSDK::Code::OK&&remaining>=SDKModalMinSeconds){
                    SInt32 createStatus=-1;
                    attempted=true;result={ModalSDK::Code::OutcomeUncertain,true,ModalSDK::Decision::None,0,false};
                    notification=CFUserNotificationCreate(nullptr,remaining,kCFUserNotificationPlainAlertLevel,&createStatus,
                        (__bridge CFDictionaryRef)dictionary);
                    sdkModalDiagnostic(unsigned(kind),2,createStatus,polls,false,start);
                    if(notification&&createStatus==0){
                        for(;polls<SDKModalReceiveLimit;){
                            code=sdkModalStop(request,poll,deadline);
                            if(code!=ModalSDK::Code::OK){result.code=code;break;}
                            const double wait=std::min(SDKModalPollSeconds,sdkModalRemaining(deadline));
                            if(wait<SDKModalMinSeconds){result.code=ModalSDK::Code::Timeout;break;}
                            CFOptionFlags flags=SDKModalNoFlags;
                            ++polls;
                            const SInt32 status=CFUserNotificationReceiveResponse(notification,wait,&flags);
                            if(status==MACH_RCV_TIMED_OUT)continue; // receive only; no duplicate create
                            if(sdkModalTerminal(status,flags)){
                                terminal=true;
                                code=sdkModalStop(request,poll,deadline);
                                ModalDecision decision=ModalDecision::None;uint32_t choice=0;
                                if(code!=ModalSDK::Code::OK)result.code=code;
                                else if(ModalSDK::decodeServiceButton(kind,choiceCount,uint64_t(flags),decision,choice))
                                    result={ModalSDK::Code::OK,true,decision,choice,true};
                                // A system cancellation/expiry or unexpected flag is
                                // never the explicit Cancel button or a success.
                            }
                            break; // unknown receive failure is not a timeout or retry
                        }
                    }
                }else result.code=code==ModalSDK::Code::OK?ModalSDK::Code::Timeout:code;
            }else result.code=code==ModalSDK::Code::OK?ModalSDK::Code::Cancelled:code;
        }catch(...){result={attempted?ModalSDK::Code::OutcomeUncertain:ModalSDK::Code::BackendUnavailable,attempted,ModalSDK::Decision::None,0,false};}}
        @catch(__unused NSException *e){result={attempted?ModalSDK::Code::OutcomeUncertain:ModalSDK::Code::BackendUnavailable,attempted,ModalSDK::Decision::None,0,false};}
        if(notification){
            if(!terminal)terminal=sdkModalCancelAndDrain(notification,unsigned(kind),polls,start);
            CFRelease(notification);notification=nullptr;
        }
        // No reference can be sent to a later owner. In particular a null
        // create after commit is not proof that the service saw no request.
        sdkModalDiagnostic(unsigned(kind),4,SInt32(result.code),polls,terminal,start);
        sdkModalFinish(request,result,!attempted||terminal);
        }
    };
    reservation.handedOff=true;
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY,0),work);
    for(;;){
        if(request->finished.load(std::memory_order_acquire))return request->result;
        const ModalSDK::Code status=sdkModalStop(request,poll,deadline);
        if(status!=ModalSDK::Code::OK){
            int expected=SDKModalRequest::Pending;
            if(request->phase.compare_exchange_strong(expected,SDKModalRequest::Aborted,std::memory_order_acq_rel))
                return {status,false,ModalSDK::Decision::None,0,false};
            // Transport may stall even with finite service TTL. The caller
            // does not block beyond grace or let another owner replay it.
            (void)dispatch_semaphore_wait(request->signal,dispatch_time(DISPATCH_TIME_NOW,250*NSEC_PER_MSEC));
            if(request->finished.load(std::memory_order_acquire))return request->result;
            return {ModalSDK::Code::OutcomeUncertain,true,ModalSDK::Decision::None,0,false};
        }
        (void)dispatch_semaphore_wait(request->signal,dispatch_time(DISPATCH_TIME_NOW,50*NSEC_PER_MSEC));
    }
}
