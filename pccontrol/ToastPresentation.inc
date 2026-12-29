// UIKit owner for the SpringBoard-injected rootfull/rootless/roothide toast.
// Task parsing, licensing and asynchronous enqueue ACK remain in Toast.xm.
#include "../shared/TLinkToastPresentation.h"
static UIWindow *sTLinkToastWindow;
static TLinkToastPresentation::Generation sTLinkToastGeneration;
@interface Toast ()
@property(nonatomic,copy) NSString *legacyContent;
@property(nonatomic) int legacyDuration;
@end

@interface TLinkRootToastWindow : UIWindow
@end
@implementation TLinkRootToastWindow
- (UIView *)hitTest:(CGPoint)point withEvent:(UIEvent *)event {(void)point;(void)event;return nil;}
@end

@interface TLinkRootToastController : UIViewController
@property(nonatomic,copy) NSString *message;
@property(nonatomic) int toastType;
@property(nonatomic) int position;
@property(nonatomic) CGFloat fontSize;
@property(nonatomic) UIEdgeInsets hostInsets;
@property(nonatomic,strong) UIView *card;
@property(nonatomic,strong) UILabel *label;
@end
@implementation TLinkRootToastController
- (void)loadView {
    UIView *root=[[UIView alloc] initWithFrame:CGRectZero];root.backgroundColor=[UIColor clearColor];
    root.opaque=NO;root.userInteractionEnabled=NO;self.view=root;
    self.card=[[UIView alloc] initWithFrame:CGRectZero];self.card.layer.cornerRadius=10;self.card.clipsToBounds=YES;
    if(self.toastType==4)self.card.backgroundColor=[UIColor colorWithRed:0.282 green:0.78 blue:0.45 alpha:1];
    else if(self.toastType==1)self.card.backgroundColor=[UIColor colorWithRed:0.945 green:0.275 blue:0.408 alpha:1];
    else if(self.toastType==2)self.card.backgroundColor=[UIColor colorWithRed:1 green:0.867 blue:0.341 alpha:1];
    else self.card.backgroundColor=[UIColor whiteColor];
    self.label=[[UILabel alloc] initWithFrame:CGRectZero];self.label.text=self.message;
    self.label.font=[UIFont systemFontOfSize:self.fontSize weight:UIFontWeightLight];self.label.numberOfLines=3;
    self.label.lineBreakMode=NSLineBreakByTruncatingTail;
    self.label.textColor=(self.toastType==1||self.toastType==4)?[UIColor whiteColor]:[UIColor colorWithRed:0 green:0 blue:0 alpha:0.7];
    self.label.opaque=NO;self.label.backgroundColor=[UIColor clearColor];[self.card addSubview:self.label];[root addSubview:self.card];
}
- (void)viewDidLayoutSubviews {
    [super viewDidLayoutSubviews];
    UIEdgeInsets safe=self.view.safeAreaInsets;
    safe.top=MAX(safe.top,self.hostInsets.top);safe.bottom=MAX(safe.bottom,self.hostInsets.bottom);
    safe.left=MAX(safe.left,self.hostInsets.left);safe.right=MAX(safe.right,self.hostInsets.right);
    const double width=CGRectGetWidth(self.view.bounds),height=CGRectGetHeight(self.view.bounds);
    const CGFloat textWidth=MAX(1.0,width-TLinkToastPresentation::inset(safe.left)-TLinkToastPresentation::inset(safe.right)-56);
    CGSize text=[self.label sizeThatFits:CGSizeMake(textWidth,self.fontSize*4)];
    TLinkToastPresentation::Rect card;
    const bool valid=TLinkToastPresentation::layout(width,height,safe.top,safe.bottom,safe.left,safe.right,
                                                   text.width,text.height,self.position,card);
    self.card.hidden=!valid;
    if(valid){
        self.card.frame=CGRectMake(card.x,card.y,card.width,card.height);
        self.label.frame=CGRectMake(16,10,MAX(0.0,card.width-32),MAX(0.0,card.height-20));
    }
}
@end

static UIWindowScene *zx_toastScene(UIWindow **host) API_AVAILABLE(ios(13.0));
static UIWindowScene *zx_toastScene(UIWindow **host) {
    UIApplication *app=[UIApplication sharedApplication];UIScreen *screen=[UIScreen mainScreen];
    UIWindowScene *chosen=nil;int best=0;
    for(UIScene *raw in app.connectedScenes){
        if(![raw isKindOfClass:[UIWindowScene class]])continue;
        UIWindowScene *scene=(UIWindowScene *)raw;
        if(scene.screen!=screen)continue;
        int score=scene.activationState==UISceneActivationStateForegroundActive?10:
            scene.activationState==UISceneActivationStateForegroundInactive?5:0;
        if(!score)continue;
        UIWindow *visible=nil;
        for(UIWindow *window in scene.windows){
            if(window==sTLinkToastWindow||window.hidden||window.alpha<=0)continue;
            if(!visible||window.isKeyWindow)visible=window;
            if(window.isKeyWindow)break;
        }
        if(visible)score+=visible.isKeyWindow?2:1;
        if(score>best){chosen=scene;*host=visible;best=score;}
    }
    return chosen;
}
static void zx_toastHideOnMain(void) {
    sTLinkToastGeneration.advance();UIWindow *old=sTLinkToastWindow;sTLinkToastWindow=nil;
    old.hidden=YES;old.rootViewController=nil;
    if(@available(iOS 13.0,*))old.windowScene=nil;
}

@implementation Toast
- (void)show {}
- (void)setContent:(NSString *)content {self.legacyContent=content;}
- (void)setBackgroundColor:(UIColor *)color {(void)color;}
- (void)setDuration:(int)value {self.legacyDuration=value;}
+ (void)hideToast {dispatch_async(dispatch_get_main_queue(),^{zx_toastHideOnMain();});}
+ (void)showToastWithContent:(NSString *)content type:(int)type duration:(float)duration position:(int)position fontSize:(int)fontSize {
    NSString *message=[content copy]?:@"";
    dispatch_async(dispatch_get_main_queue(),^{
        @try {
            zx_toastHideOnMain();
            UIWindow *host=nil;UIWindowScene *scene=nil;
            if(@available(iOS 13.0,*))scene=zx_toastScene(&host);
            CGRect bounds=[UIScreen mainScreen].bounds;
            if(@available(iOS 13.0,*)){if(scene)bounds=scene.coordinateSpace.bounds;}
            if(!std::isfinite(bounds.size.width)||!std::isfinite(bounds.size.height)||bounds.size.width<=0||bounds.size.height<=0||
               bounds.size.width>16384||bounds.size.height>16384){
                NSLog(@"com.tlinkauto.toast: presenter=v2 invalid_screen_bounds");return;
            }
            TLinkRootToastWindow *window=nil;
            if(@available(iOS 13.0,*)){if(scene)window=[[TLinkRootToastWindow alloc] initWithWindowScene:scene];}
            if(!window)window=[[TLinkRootToastWindow alloc] initWithFrame:bounds];
            if(!window){NSLog(@"com.tlinkauto.toast: presenter=v2 window_allocation_failed");return;}
            window.frame=bounds;window.backgroundColor=[UIColor clearColor];window.opaque=NO;window.userInteractionEnabled=NO;
            window.windowLevel=UIWindowLevelAlert+1;
            if(@available(iOS 13.0,*)){
                for(UIWindow *peer in scene.windows){
                    if(peer==window||peer.hidden||peer.alpha<=0||!std::isfinite(peer.windowLevel))continue;
                    window.windowLevel=MAX(window.windowLevel,MIN(peer.windowLevel,100000000.0)+1);
                }
            }
            TLinkRootToastController *controller=[TLinkRootToastController new];
            if(!controller){
                if(@available(iOS 13.0,*))window.windowScene=nil;
                NSLog(@"com.tlinkauto.toast: presenter=v2 controller_allocation_failed");return;
            }
            controller.message=message;
            controller.toastType=type;controller.position=position;controller.hostInsets=host?host.safeAreaInsets:UIEdgeInsetsZero;
            const CGFloat automatic=MIN(30.0,MAX(15.0,0.015*bounds.size.width*[UIScreen mainScreen].scale));
            controller.fontSize=fontSize?MIN(72.0,MAX(8.0,(CGFloat)fontSize)):automatic;
            window.rootViewController=controller;sTLinkToastWindow=window;window.hidden=NO;
            [window layoutIfNeeded];[controller.view setNeedsLayout];[controller.view layoutIfNeeded];
            static BOOL reported=NO;
            if(!reported){
                reported=YES;
                NSLog(@"com.tlinkauto.toast: presenter=v2 os=%@ scene=%@ bounds=%@ level=%.0f",
                    [UIDevice currentDevice].systemVersion,scene?NSStringFromClass(scene.class):@"legacy",
                    NSStringFromCGRect(bounds),(double)window.windowLevel);
            }
            const uint64_t generation=sTLinkToastGeneration.advance();
            const int64_t delay=TLinkToastPresentation::delayNanos(duration);
            dispatch_after(dispatch_time(DISPATCH_TIME_NOW,delay),dispatch_get_main_queue(),^{
                if(sTLinkToastGeneration.current(generation))zx_toastHideOnMain();
            });
        } @catch(NSException *exception) {
            zx_toastHideOnMain();NSLog(@"com.tlinkauto.toast: presenter=v2 exception=%@",exception.name);
        }
    });
}
@end

#if TARGET_OS_IPHONE || defined(TLINK_SDK_TOAST_FIXTURE)
// SDK-only bounded request lane. The legacy presenter above is deliberately unchanged.
#include "../shared/jsruntime/TLinkJSFeedbackCore.h"
#include <atomic>
#include <memory>
#include <dispatch/dispatch.h>
namespace {
using SDKToastCode=TLinkJSSDK::Feedback::Code;
using SDKToastResult=TLinkJSSDK::Feedback::DispatchResult;
struct SDKToastRequest {
    enum Phase {Pending, Committed, Cancelled};
    std::atomic<int> phase{Pending};
    std::atomic<bool> completed{false};
    SDKToastResult result;
    dispatch_semaphore_t signal=dispatch_semaphore_create(0);
};
std::atomic<bool> sSDKToastQueued{false};
struct SDKToastQueueReservation {
    bool handedOff=false;
    ~SDKToastQueueReservation(){if(!handedOff)sSDKToastQueued.store(false,std::memory_order_release);}
};
}
TLinkJSSDK::Feedback::DispatchResult TLinkPresentSDKRootToast(
    const TLinkJSSDK::Feedback::Owner &owner,const TLinkJSSDK::Feedback::Plan &plan,
    const TLinkJSSDK::Feedback::Stop &stop){
    namespace ToastSDK=TLinkJSSDK::Feedback;
    if(!owner.valid()||!ToastSDK::valid(plan)||!stop)return {ToastSDK::Code::InvalidArgument,false};
    const auto start=std::chrono::steady_clock::now();
    const auto deadline=start+std::chrono::milliseconds(5000);
    ToastSDK::Code initial=stop();if(initial!=ToastSDK::Code::OK)return {initial,false};
    NSString *message=[[NSString alloc] initWithBytes:plan.text.data() length:plan.text.size() encoding:NSUTF8StringEncoding];
    if(!message)return {ToastSDK::Code::InvalidArgument,false};
    auto request=std::make_shared<SDKToastRequest>();
    if(!request->signal)return {ToastSDK::Code::BackendUnavailable,false};
    bool free=false;
    if(!sSDKToastQueued.compare_exchange_strong(free,true,std::memory_order_acq_rel))return {ToastSDK::Code::Busy,false};
    SDKToastQueueReservation reservation;
    const auto poll=stop;
    const int type=plan.style==TLinkJSSDK::Feedback::Style::Success?4:plan.style==TLinkJSSDK::Feedback::Style::Error?1:plan.style==TLinkJSSDK::Feedback::Style::Warning?2:3;
    const int position=plan.placement==TLinkJSSDK::Feedback::Placement::Bottom?1:0;
    const uint32_t fontSize=plan.fontSize,durationMs=plan.durationMs;
    void (^work)(void)=^{
        SDKToastResult result{ToastSDK::Code::BackendUnavailable,false};
        TLinkRootToastWindow *candidate=nil;
        const auto check=[&]()->ToastSDK::Code{
            if(request->phase.load(std::memory_order_acquire)!=SDKToastRequest::Pending)return ToastSDK::Code::Cancelled;
            if(std::chrono::steady_clock::now()>=deadline)return ToastSDK::Code::Timeout;
            const ToastSDK::Code status=poll();
            return std::chrono::steady_clock::now()>=deadline?ToastSDK::Code::Timeout:status;
        };
        @try {try {
            result.code=check();
            if(result.code==ToastSDK::Code::OK){
                // Never replace a legacy or another owned toast, even if a request arrived earlier.
                if(sTLinkToastWindow)result.code=ToastSDK::Code::Busy;
                else {
                    UIWindow *host=nil;UIWindowScene *scene=nil;
                    if(@available(iOS 13.0,*))scene=zx_toastScene(&host);
                    CGRect bounds=[UIScreen mainScreen].bounds;
                    if(@available(iOS 13.0,*)){if(scene)bounds=scene.coordinateSpace.bounds;}
                    if(std::isfinite(bounds.size.width)&&std::isfinite(bounds.size.height)&&
                        bounds.size.width>0&&bounds.size.height>0&&bounds.size.width<=16384&&bounds.size.height<=16384){
                        TLinkRootToastWindow *window=nil;
                        if(@available(iOS 13.0,*)){if(scene)window=[[TLinkRootToastWindow alloc] initWithWindowScene:scene];}
                        if(!window)window=[[TLinkRootToastWindow alloc] initWithFrame:bounds];
                        candidate=window;
                        TLinkRootToastController *controller=[TLinkRootToastController new];
                        if(window&&controller){
                            window.hidden=YES;window.frame=bounds;window.backgroundColor=[UIColor clearColor];
                            window.opaque=NO;window.userInteractionEnabled=NO;window.windowLevel=UIWindowLevelAlert+1;
                            if(@available(iOS 13.0,*)){
                                for(UIWindow *peer in scene.windows){
                                    if(peer==window||peer.hidden||peer.alpha<=0||!std::isfinite(peer.windowLevel))continue;
                                    window.windowLevel=MAX(window.windowLevel,MIN(peer.windowLevel,100000000.0)+1);
                                }
                            }
                            controller.message=message;controller.toastType=type;controller.position=position;
                            controller.hostInsets=host?host.safeAreaInsets:UIEdgeInsetsZero;
                            const CGFloat automatic=MIN(30.0,MAX(15.0,0.015*bounds.size.width*[UIScreen mainScreen].scale));
                            controller.fontSize=fontSize?(CGFloat)fontSize:automatic;
                            window.rootViewController=controller;
                            result.code=check();
                            int expected=SDKToastRequest::Pending;
                            if(result.code==ToastSDK::Code::OK&&request->phase.compare_exchange_strong(expected,SDKToastRequest::Committed,std::memory_order_acq_rel)){
                                // Commit is generation scoped; any later legacy replacement invalidates expiry.
                                result={ToastSDK::Code::OutcomeUncertain,true};
                                const uint64_t generation=sTLinkToastGeneration.advance();
                                sTLinkToastWindow=window;
                                dispatch_after(dispatch_time(DISPATCH_TIME_NOW,int64_t(durationMs)*NSEC_PER_MSEC),dispatch_get_main_queue(),^{
                                    if(sTLinkToastGeneration.current(generation))zx_toastHideOnMain();
                                });
                                window.hidden=NO;
                                [window layoutIfNeeded];[controller.view setNeedsLayout];[controller.view layoutIfNeeded];
                                const ToastSDK::Code after=poll();
                                if(after==ToastSDK::Code::OK&&std::chrono::steady_clock::now()<deadline)result={ToastSDK::Code::OK,true};
                            }else if(result.code==ToastSDK::Code::OK)result.code=ToastSDK::Code::Cancelled;
                        }else result.code=ToastSDK::Code::BackendUnavailable;
                    }else result.code=ToastSDK::Code::BackendUnavailable;
                }
            }
        }catch(...){result=request->phase.load(std::memory_order_acquire)==SDKToastRequest::Committed?
            SDKToastResult{ToastSDK::Code::OutcomeUncertain,true}:SDKToastResult{ToastSDK::Code::BackendUnavailable,false};}}
        @catch(__unused NSException *exception){result=request->phase.load(std::memory_order_acquire)==SDKToastRequest::Committed?
            SDKToastResult{ToastSDK::Code::OutcomeUncertain,true}:SDKToastResult{ToastSDK::Code::BackendUnavailable,false};}
        // A hidden candidate is never published on precommit refusal. On an uncertain
        // committed failure detach only our exact window (a replacement must survive).
        if(candidate&&result.code!=ToastSDK::Code::OK){
            if(sTLinkToastWindow==candidate){
                @try{zx_toastHideOnMain();}@catch(__unused NSException *exception){}
            }else{
                @try{candidate.hidden=YES;}@catch(__unused NSException *exception){}
                @try{candidate.rootViewController=nil;}@catch(__unused NSException *exception){}
                if(@available(iOS 13.0,*)){
                    @try{candidate.windowScene=nil;}@catch(__unused NSException *exception){}
                }
            }
        }
        request->result=result;request->completed.store(true,std::memory_order_release);
        sSDKToastQueued.store(false,std::memory_order_release);dispatch_semaphore_signal(request->signal);
    };
    // Only the callback can now retire this reserved queue slot, including
    // a callback which arrives after the bounded waiter cancelled it.
    reservation.handedOff=true;
    if([NSThread isMainThread])work();else dispatch_async(dispatch_get_main_queue(),work);
    for(;;){
        if(request->completed.load(std::memory_order_acquire))return request->result;
        ToastSDK::Code status=ToastSDK::Code::BackendUnavailable;try{status=poll();}catch(...){}
        if(std::chrono::steady_clock::now()>=deadline)status=ToastSDK::Code::Timeout;
        if(status!=ToastSDK::Code::OK){
            int expected=SDKToastRequest::Pending;
            if(request->phase.compare_exchange_strong(expected,SDKToastRequest::Cancelled,std::memory_order_acq_rel))
                return {status,false};
            if(request->completed.load(std::memory_order_acquire))return request->result;
            return {ToastSDK::Code::OutcomeUncertain,true};
        }
        (void)dispatch_semaphore_wait(request->signal,dispatch_time(DISPATCH_TIME_NOW,10*NSEC_PER_MSEC));
    }
}
#endif
