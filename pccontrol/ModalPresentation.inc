// SDK-only modal UI. Never calls the legacy CF notification / dialog globals.
#include "../shared/jsruntime/TLinkJSModalCore.h"
#include <atomic>
#include <chrono>
#include <memory>
namespace {
using ModalCode=TLinkJSSDK::Modal::Code;
using ModalResponse=TLinkJSSDK::Modal::Response;
using ModalDecision=TLinkJSSDK::Modal::Decision;
struct SDKModalRequest {
    enum Phase{Pending,Committed,Aborted};
    std::atomic<int> phase{Pending};
    std::atomic<bool> finished{false},cleanupQueued{false};
    ModalResponse result;
    dispatch_semaphore_t signal=dispatch_semaphore_create(0);
    UIWindow *window=nil; // Main-thread owned; never read by worker.
    UIAlertController *alert=nil;
};
std::atomic<bool> sSDKModalInFlight{false};
struct SDKModalReservation {
    bool handedOff=false;
    ~SDKModalReservation(){if(!handedOff)sSDKModalInFlight.store(false,std::memory_order_release);}
};
static NSString *sdkModalString(const std::string &value){
    return [[NSString alloc] initWithBytes:value.data() length:value.size() encoding:NSUTF8StringEncoding];
}
static void sdkModalFinish(const std::shared_ptr<SDKModalRequest> &r,ModalResponse result){
    // Called only on main. The pending queue slot remains reserved until cleanup.
    if(r->finished.load(std::memory_order_acquire))return;
    UIWindow *window=r->window;
    bool closed=true;
    if(window){
        @try{window.hidden=YES;}@catch(__unused NSException *e){closed=false;}
        @try{window.rootViewController=nil;}@catch(__unused NSException *e){closed=false;}
        if(@available(iOS 13.0,*)){@try{window.windowScene=nil;if(window.windowScene!=nil)closed=false;}@catch(__unused NSException *e){closed=false;}}
        @try{if(!window.hidden||window.rootViewController!=nil)closed=false;}@catch(__unused NSException *e){closed=false;}
    }
    r->alert=nil;r->window=nil;
    result.closed=result.accepted&&closed;
    if(result.accepted&&!closed){result.code=ModalCode::OutcomeUncertain;result.decision=ModalDecision::None;result.choiceIndex=0;}
    r->result=result;
    // If UIKit failed to detach, fail closed rather than admit a competing modal.
    // If cleanup succeeded, release the slot before publishing finished: the
    // worker can observe finished without waiting on the semaphore and may
    // immediately issue another request. All UI callbacks remain main-serial.
    if(closed)sSDKModalInFlight.store(false,std::memory_order_release);
    r->finished.store(true,std::memory_order_release);
    dispatch_semaphore_signal(r->signal);
}
static ModalCode sdkModalStop(const TLinkJSSDK::Modal::Stop &stop,
                              const std::chrono::steady_clock::time_point &deadline){
    if(std::chrono::steady_clock::now()>=deadline)return ModalCode::Timeout;
    @try{try{const ModalCode code=stop();return std::chrono::steady_clock::now()>=deadline?ModalCode::Timeout:code;}catch(...){return ModalCode::BackendUnavailable;}}
    @catch(__unused NSException *e){return ModalCode::BackendUnavailable;}
}
}
TLinkJSSDK::Modal::Response TLinkPresentSDKRootModal(
    const TLinkJSSDK::Modal::Owner &owner,const TLinkJSSDK::Modal::Plan &plan,
    const TLinkJSSDK::Modal::Stop &stop){
    namespace ModalSDK=TLinkJSSDK::Modal;
    // A synchronous user response must never block SpringBoard's main queue.
    if([NSThread isMainThread])return {ModalSDK::Code::Busy,false,ModalSDK::Decision::None,0,false};
    if(!owner.valid()||!ModalSDK::valid(plan)||!stop)return {ModalSDK::Code::InvalidArgument,false,ModalSDK::Decision::None,0,false};
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::milliseconds(plan.timeoutMs);
    const ModalSDK::Code initial=sdkModalStop(stop,deadline);if(initial!=ModalSDK::Code::OK)return {initial,false,ModalSDK::Decision::None,0,false};
    NSString *text=sdkModalString(plan.text);if(!text)return {ModalSDK::Code::InvalidArgument,false,ModalSDK::Decision::None,0,false};
    NSMutableArray<NSString *> *labels=[NSMutableArray arrayWithCapacity:plan.choices.size()];
    for(const auto &choice:plan.choices){NSString *label=sdkModalString(choice);if(!label)return {ModalSDK::Code::InvalidArgument,false,ModalSDK::Decision::None,0,false};[labels addObject:label];}
    NSArray<NSString *> *choices=[labels copy];
    const ModalSDK::Kind kind=plan.kind;
    auto request=std::make_shared<SDKModalRequest>();
    if(!request->signal)return {ModalSDK::Code::BackendUnavailable,false,ModalSDK::Decision::None,0,false};
    bool free=false;
    if(!sSDKModalInFlight.compare_exchange_strong(free,true,std::memory_order_acq_rel))return {ModalSDK::Code::Busy,false,ModalSDK::Decision::None,0,false};
    SDKModalReservation reservation;
    const auto poll=stop;
    void (^work)(void)=^{
        @try{try{
            const auto before=[&]()->ModalSDK::Code{
                if(request->phase.load(std::memory_order_acquire)!=SDKModalRequest::Pending)return ModalSDK::Code::Cancelled;
                return sdkModalStop(poll,deadline);
            };
            ModalSDK::Code code=before();if(code!=ModalSDK::Code::OK){sdkModalFinish(request,{code,false,ModalSDK::Decision::None,0,false});return;}
            // Select the same active main-display scene as the bounded toast presenter.
            UIWindow *host=nil;UIWindowScene *scene=nil;
            if(@available(iOS 13.0,*)){
                scene=zx_toastScene(&host);
                if(!scene||scene.activationState!=UISceneActivationStateForegroundActive){
                    sdkModalFinish(request,{ModalSDK::Code::ContextChanged,false,ModalSDK::Decision::None,0,false});return;
                }
            }
            CGRect bounds=[UIScreen mainScreen].bounds;
            if(@available(iOS 13.0,*)){if(scene)bounds=scene.coordinateSpace.bounds;}
            if(!std::isfinite(bounds.origin.x)||!std::isfinite(bounds.origin.y)||
                !std::isfinite(bounds.size.width)||!std::isfinite(bounds.size.height)||
                bounds.size.width<=0||bounds.size.height<=0||bounds.size.width>16384||bounds.size.height>16384){
                sdkModalFinish(request,{ModalSDK::Code::BackendUnavailable,false,ModalSDK::Decision::None,0,false});return;
            }
            UIViewController *root=[UIViewController new];
            UIWindow *window=nil;
            if(@available(iOS 13.0,*)){if(scene)window=[[UIWindow alloc] initWithWindowScene:scene];}
            if(!window)window=[[UIWindow alloc] initWithFrame:bounds];
            request->window=window;
            if(!window||!root){sdkModalFinish(request,{ModalSDK::Code::BackendUnavailable,false,ModalSDK::Decision::None,0,false});return;}
            window.hidden=YES;window.frame=bounds;window.userInteractionEnabled=YES;
            // Stay below system/legacy alerts. Do not make key or displace another window.
            window.windowLevel=UIWindowLevelNormal+1;window.backgroundColor=[UIColor clearColor];
            window.rootViewController=root;
            UIAlertController *alert=[UIAlertController alertControllerWithTitle:@"PTIOS Script" message:text preferredStyle:UIAlertControllerStyleAlert];
            request->alert=alert;
            if(!alert){sdkModalFinish(request,{ModalSDK::Code::BackendUnavailable,false,ModalSDK::Decision::None,0,false});return;}
            const auto complete=[request,poll,deadline](ModalSDK::Decision decision,uint32_t index){
                if(request->finished.load(std::memory_order_acquire)||request->phase.load(std::memory_order_acquire)!=SDKModalRequest::Committed)return;
                const ModalSDK::Code status=sdkModalStop(poll,deadline);
                sdkModalFinish(request,{status,true,status==ModalSDK::Code::OK?decision:ModalSDK::Decision::None,status==ModalSDK::Code::OK?index:0,false});
            };
            if(kind==ModalSDK::Kind::Alert){
                [alert addAction:[UIAlertAction actionWithTitle:@"OK" style:UIAlertActionStyleDefault handler:^(__unused UIAlertAction *action){complete(ModalSDK::Decision::Confirmed,0);}]];
            }else{
                for(NSUInteger i=0;i<choices.count;++i){
                    NSString *label=[NSString stringWithFormat:@"%lu. %@",(unsigned long)i+1,choices[i]];
                    const uint32_t index=static_cast<uint32_t>(i);
                    [alert addAction:[UIAlertAction actionWithTitle:label style:UIAlertActionStyleDefault handler:^(__unused UIAlertAction *action){complete(ModalSDK::Decision::Selected,index);}]];
                }
            }
            [alert addAction:[UIAlertAction actionWithTitle:@"Cancel" style:UIAlertActionStyleCancel handler:^(__unused UIAlertAction *action){complete(ModalSDK::Decision::Cancelled,0);}]];
            code=before();
            if(code==ModalSDK::Code::OK){
                if(@available(iOS 13.0,*)){
                    UIWindow *currentHost=nil;UIWindowScene *current=zx_toastScene(&currentHost);
                    if(current!=scene||scene.activationState!=UISceneActivationStateForegroundActive)code=ModalSDK::Code::ContextChanged;
                }
                if(code==ModalSDK::Code::OK)code=before();
            }
            int expected=SDKModalRequest::Pending;
            if(code!=ModalSDK::Code::OK||!request->phase.compare_exchange_strong(expected,SDKModalRequest::Committed,std::memory_order_acq_rel)){
                sdkModalFinish(request,{code==ModalSDK::Code::OK?ModalSDK::Code::Cancelled:code,false,ModalSDK::Decision::None,0,false});return;
            }
            const auto remaining=std::chrono::duration_cast<std::chrono::nanoseconds>(deadline-std::chrono::steady_clock::now()).count();
            dispatch_after(dispatch_time(DISPATCH_TIME_NOW,std::max<int64_t>(0,remaining)),dispatch_get_main_queue(),^{
                sdkModalFinish(request,{ModalSDK::Code::Timeout,true,ModalSDK::Decision::None,0,false});
            });
            window.hidden=NO;
            [root presentViewController:alert animated:NO completion:nil];
            if(root.presentedViewController!=alert)sdkModalFinish(request,{ModalSDK::Code::OutcomeUncertain,true,ModalSDK::Decision::None,0,false});
        }catch(...){const bool committed=request->phase.load()==SDKModalRequest::Committed;
            sdkModalFinish(request,{committed?ModalSDK::Code::OutcomeUncertain:ModalSDK::Code::BackendUnavailable,committed,ModalSDK::Decision::None,0,false});}}
        @catch(__unused NSException *e){const bool committed=request->phase.load()==SDKModalRequest::Committed;
            sdkModalFinish(request,{committed?ModalSDK::Code::OutcomeUncertain:ModalSDK::Code::BackendUnavailable,committed,ModalSDK::Decision::None,0,false});}
    };
    reservation.handedOff=true;dispatch_async(dispatch_get_main_queue(),work);
    for(;;){
        if(request->finished.load(std::memory_order_acquire))return request->result;
        const ModalSDK::Code status=sdkModalStop(poll,deadline);
        if(status!=ModalSDK::Code::OK){
            int expected=SDKModalRequest::Pending;
            if(request->phase.compare_exchange_strong(expected,SDKModalRequest::Aborted,std::memory_order_acq_rel))
                return {status,false,ModalSDK::Decision::None,0,false};
            if(request->finished.load(std::memory_order_acquire))return request->result;
            if(!request->cleanupQueued.exchange(true,std::memory_order_acq_rel))
                dispatch_async(dispatch_get_main_queue(),^{sdkModalFinish(request,{status,true,ModalSDK::Decision::None,0,false});});
            // A stopped owner cannot block indefinitely while main is unavailable.
            (void)dispatch_semaphore_wait(request->signal,dispatch_time(DISPATCH_TIME_NOW,250*NSEC_PER_MSEC));
            if(request->finished.load(std::memory_order_acquire))return request->result;
            return {ModalSDK::Code::OutcomeUncertain,true,ModalSDK::Decision::None,0,false};
        }
        // Cooperative caller polling; main has its independent hard expiry timer.
        (void)dispatch_semaphore_wait(request->signal,dispatch_time(DISPATCH_TIME_NOW,50*NSEC_PER_MSEC));
    }
}
