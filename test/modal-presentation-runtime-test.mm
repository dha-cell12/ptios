#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>
#include <dispatch/dispatch.h>
#include <cassert>
#include <thread>
#include <chrono>
#include <cstdio>
#include "../shared/jsruntime/TLinkJSModalCore.h"
static const CGFloat UIWindowLevelNormal=0;
typedef NSInteger UISceneActivationState;
static const UISceneActivationState UISceneActivationStateForegroundActive=0;
@interface UIColor:NSObject
+(instancetype)clearColor;
@end
@implementation UIColor
+(instancetype)clearColor{return [self new];}
@end
@interface UIScreen:NSObject
@property(nonatomic) CGRect bounds;
+(instancetype)mainScreen;
@end
@implementation UIScreen
+(instancetype)mainScreen{static UIScreen *s;static dispatch_once_t once;dispatch_once(&once,^{s=[self new];s.bounds=CGRectMake(0,0,390,844);});return s;}
@end
@interface ModalCoordinateSpace:NSObject
@property(nonatomic) CGRect bounds;
@end
@implementation ModalCoordinateSpace @end
@interface UIWindowScene:NSObject
@property(nonatomic,strong) ModalCoordinateSpace *coordinateSpace;
@property(nonatomic) UISceneActivationState activationState;
@end
@implementation UIWindowScene @end
static bool failPresentation=false,failHide=false;
static unsigned windowCreations=0,alertCreations=0,presentationAttempts=0,showTransitions=0;
@class UIWindow;
static __weak UIWindow *lastWindow;
static UIWindow *inspectWindow; // Deliberately retained only for immediate-fault cases.
static bool inspectNextWindow=false;
@interface UIViewController:NSObject
@property(nonatomic,strong) UIViewController *presentedViewController;
-(void)presentViewController:(UIViewController *)controller animated:(BOOL)animated completion:(void (^)(void))completion;
@end
@implementation UIViewController
-(void)presentViewController:(UIViewController *)controller animated:(BOOL)animated completion:(void (^)(void))completion{
    (void)animated;assert([NSThread isMainThread]);++presentationAttempts;
    if(failPresentation)@throw [NSException exceptionWithName:@"fixture_present" reason:nil userInfo:nil];
    self.presentedViewController=controller;if(completion)completion();
}
@end
@interface UIWindow:NSObject {BOOL _hidden;}
@property(nonatomic) BOOL hidden,userInteractionEnabled;
@property(nonatomic) CGRect frame;
@property(nonatomic) CGFloat windowLevel;
@property(nonatomic,strong) UIColor *backgroundColor;
@property(nonatomic,strong) UIViewController *rootViewController;
@property(nonatomic,strong) UIWindowScene *windowScene;
-(instancetype)initWithWindowScene:(UIWindowScene *)scene;
-(instancetype)initWithFrame:(CGRect)frame;
@end
@implementation UIWindow
@synthesize hidden=_hidden;
-(instancetype)initWithFrame:(CGRect)frame{
    (void)frame;assert([NSThread isMainThread]);self=[super init];
    if(self){_hidden=YES;++windowCreations;lastWindow=self;if(inspectNextWindow){inspectWindow=self;inspectNextWindow=false;}}
    return self;
}
-(instancetype)initWithWindowScene:(UIWindowScene *)scene{self=[self initWithFrame:CGRectZero];if(self)self.windowScene=scene;return self;}
-(void)setHidden:(BOOL)value{
    assert([NSThread isMainThread]);
    if(failHide&&value&&!_hidden)@throw [NSException exceptionWithName:@"fixture_hide" reason:nil userInfo:nil];
    if(_hidden&&!value)++showTransitions;
    _hidden=value;
}
@end
typedef NSInteger UIAlertActionStyle,UIAlertControllerStyle;
static const UIAlertActionStyle UIAlertActionStyleDefault=0,UIAlertActionStyleCancel=1;
static const UIAlertControllerStyle UIAlertControllerStyleAlert=1;
@interface UIAlertAction:NSObject
@property(nonatomic,copy) NSString *title;
@property(nonatomic) UIAlertActionStyle style;
@property(nonatomic,copy) void (^handler)(UIAlertAction *);
+(instancetype)actionWithTitle:(NSString *)title style:(UIAlertActionStyle)style handler:(void (^)(UIAlertAction *))handler;
@end
@implementation UIAlertAction
+(instancetype)actionWithTitle:(NSString *)title style:(UIAlertActionStyle)style handler:(void (^)(UIAlertAction *))handler{UIAlertAction *a=[self new];a.title=title;a.style=style;a.handler=handler;return a;}
@end
@interface UIAlertController:UIViewController
@property(nonatomic,copy) NSString *title,*message;
@property(nonatomic,strong) NSMutableArray<UIAlertAction *> *actions;
+(instancetype)alertControllerWithTitle:(NSString *)title message:(NSString *)message preferredStyle:(UIAlertControllerStyle)style;
-(void)addAction:(UIAlertAction *)action;
@end
static UIWindowScene *activeScene;
static bool simulateSceneDrift=false;
static __weak UIAlertController *lastAlert;
@implementation UIAlertController
+(instancetype)alertControllerWithTitle:(NSString *)title message:(NSString *)message preferredStyle:(UIAlertControllerStyle)style{
    assert([NSThread isMainThread]&&style==UIAlertControllerStyleAlert);
    UIAlertController *a=[self new];a.title=title;a.message=message;a.actions=[NSMutableArray array];
    ++alertCreations;lastAlert=a;if(simulateSceneDrift)activeScene=nil;return a;
}
-(void)addAction:(UIAlertAction *)action{[self.actions addObject:action];}
@end
static UIWindowScene *zx_toastScene(UIWindow **host){*host=nil;return activeScene;}
static NSMutableArray *pending,*timers;
static NSUInteger pendingCount(){@synchronized(pending){return pending.count;}}
static void waitPending(){for(unsigned i=0;i<3000&&!pendingCount();++i)std::this_thread::sleep_for(std::chrono::milliseconds(1));assert(pendingCount()>0);}
static void modalAsync(dispatch_queue_t q,dispatch_block_t block){assert(q==dispatch_get_main_queue());@synchronized(pending){[pending addObject:[block copy]];}}
static void modalAfter(dispatch_time_t when,dispatch_queue_t q,dispatch_block_t block){(void)when;assert(q==dispatch_get_main_queue()&&[NSThread isMainThread]);[timers addObject:[block copy]];}
#define dispatch_async modalAsync
#define dispatch_after modalAfter
#include "../pccontrol/ModalPresentation.inc"
#undef dispatch_async
#undef dispatch_after
static void drain(){
    assert([NSThread isMainThread]);
    // Model a main-queue work item with its own autorelease boundary; the
    // outer test pool must not define whether a detached alert remains alive.
    for(;;){@autoreleasepool{
        dispatch_block_t block=nil;@synchronized(pending){if(!pending.count)break;block=(dispatch_block_t)pending[0];[pending removeObjectAtIndex:0];}block();
    }}
}
static void fire(NSUInteger index){@autoreleasepool{dispatch_block_t block=(dispatch_block_t)timers[index];block();}}
static bool detached(UIWindow *window){return window&&window.hidden&&window.rootViewController==nil&&window.windowScene==nil;}
static void requirePhase(bool ok,const char *phase){
    if(!ok){
        UIWindow *window=lastWindow;UIAlertController *alert=lastAlert;
        fprintf(stderr,"Modal fixture phase=%s inFlight=%d pending=%lu timers=%lu windows=%u alerts=%u presents=%u shows=%u lastWindow=%d hidden=%d root=%d scene=%d lastAlert=%d\n",
            phase,int(sSDKModalInFlight.load()),(unsigned long)pendingCount(),(unsigned long)timers.count,
            windowCreations,alertCreations,presentationAttempts,showTransitions,int(window!=nil),int(window.hidden),
            int(window.rootViewController!=nil),int(window.windowScene!=nil),int(alert!=nil));
        fflush(stderr);
    }
    assert(ok);
}
struct PresentationCounts{
    unsigned windows,alerts,presents,shows;
    NSUInteger timers;
    bool operator==(const PresentationCounts &other)const{return windows==other.windows&&alerts==other.alerts&&
        presents==other.presents&&shows==other.shows&&timers==other.timers;}
};
static PresentationCounts counts(){return {windowCreations,alertCreations,presentationAttempts,showTransitions,timers.count};}
static UIWindow *activeWindow(const char *phase){
    UIWindow *window=lastWindow;UIAlertController *alert=lastAlert;
    requirePhase(window&&!window.hidden&&window.rootViewController&&alert&&
        window.rootViewController.presentedViewController==alert&&sSDKModalInFlight.load(),phase);
    return window;
}
static void requireClosed(UIWindow *window,const char *phase){requirePhase(detached(window)&&!sSDKModalInFlight.load(),phase);}
static void choose(NSUInteger index){@autoreleasepool{
    (void)activeWindow("choose-active-owner");UIAlertAction *a=lastAlert.actions[index];a.handler(a);
}}
int main(){@autoreleasepool{
    namespace ModalSDK=TLinkJSSDK::Modal;
    pending=[NSMutableArray array];timers=[NSMutableArray array];activeScene=[UIWindowScene new];activeScene.coordinateSpace=[ModalCoordinateSpace new];activeScene.coordinateSpace.bounds=[UIScreen mainScreen].bounds;
    const ModalSDK::Owner owner{"root-modal-fixture",1};ModalSDK::Plan alert;alert.kind=ModalSDK::Kind::Alert;alert.text="native fixture";
    ModalSDK::Plan dialog;dialog.kind=ModalSDK::Kind::Dialog;dialog.text="choose";dialog.choices={"First","Second","Third"};
    const ModalSDK::Stop allowed=[]{return ModalSDK::Code::OK;};ModalSDK::Response result;
    assert(TLinkPresentSDKRootModal(owner,alert,allowed).code==ModalSDK::Code::Busy&&!pendingCount());
    std::thread a([&]{@autoreleasepool{result=TLinkPresentSDKRootModal(owner,alert,allowed);}});
    waitPending();ModalSDK::Response concurrent;std::thread busy([&]{@autoreleasepool{concurrent=TLinkPresentSDKRootModal(ModalSDK::Owner{"other",1},dialog,allowed);}});busy.join();
    assert(concurrent.code==ModalSDK::Code::Busy&&!concurrent.accepted&&!concurrent.closed);
    @autoreleasepool{
        drain();UIWindow *window=activeWindow("alert-presented");
        assert(lastAlert&&[lastAlert.title isEqual:@"PTIOS Script"]&&[lastAlert.message isEqual:@"native fixture"]);
        assert(lastAlert.actions.count==2&&[lastAlert.actions[0].title isEqual:@"OK"]&&[lastAlert.actions[1].title isEqual:@"Cancel"]);
        choose(0);a.join();assert(result.code==ModalSDK::Code::OK&&result.accepted&&result.closed&&result.decision==ModalSDK::Decision::Confirmed);
        requireClosed(window,"alert-confirmed-detached");
    }
    @autoreleasepool{
        std::thread b([&]{@autoreleasepool{result=TLinkPresentSDKRootModal(owner,dialog,allowed);}});waitPending();drain();
        UIWindow *window=activeWindow("dialog-presented");
        assert(lastAlert.actions.count==4&&[lastAlert.actions[0].title isEqual:@"1. First"]&&[lastAlert.actions[2].title isEqual:@"3. Third"]&&lastAlert.actions[3].style==UIAlertActionStyleCancel);
        fire(0);requirePhase(activeWindow("old-expiry-preserves-dialog")==window,"old-expiry-exact-window");choose(2);b.join();
        assert(result.code==ModalSDK::Code::OK&&result.closed&&result.decision==ModalSDK::Decision::Selected&&result.choiceIndex==2);
        requireClosed(window,"dialog-selected-detached");
    }
    std::atomic<bool> stopped{false};const ModalSDK::Stop cancel=[&]{return stopped.load()?ModalSDK::Code::Cancelled:ModalSDK::Code::OK;};
    @autoreleasepool{
        std::thread c([&]{@autoreleasepool{result=TLinkPresentSDKRootModal(owner,dialog,allowed);}});waitPending();drain();
        UIWindow *previous=activeWindow("previous-dialog-presented");
        // Keep old UIKit objects alive on purpose. A weak pointer may remain
        // nonnil even after this exact window is hidden and detached.
        UIAlertController *retainedAlert=lastAlert;UIAlertAction *staleAction=retainedAlert.actions[0];
        choose(3);c.join();assert(result.code==ModalSDK::Code::OK&&result.closed&&result.decision==ModalSDK::Decision::Cancelled);
        requireClosed(previous,"user-cancel-detached");
        const PresentationCounts beforeAbort=counts();
        std::thread d([&]{@autoreleasepool{result=TLinkPresentSDKRootModal(owner,alert,cancel);}});waitPending();stopped.store(true);d.join();
        requirePhase(result.code==ModalSDK::Code::Cancelled&&!result.accepted&&!result.closed&&pendingCount()==1&&sSDKModalInFlight.load(),"precommit-abort-reservation");
        drain();
        // Stronger than the old !lastAlert assertion: main retired the owned
        // queued admission, allocated/presented nothing, and left the previous
        // exact (intentionally retained) detached window untouched.
        requirePhase(!sSDKModalInFlight.load()&&pendingCount()==0,"precommit-abort-slot-retired");
        requirePhase(counts()==beforeAbort,"precommit-abort-no-presentation");
        requirePhase(lastWindow==previous&&lastAlert==retainedAlert&&detached(previous),"precommit-abort-previous-owner-intact");
        stopped.store(false);
        std::thread e([&]{@autoreleasepool{result=TLinkPresentSDKRootModal(owner,alert,cancel);}});waitPending();drain();
        UIWindow *replacement=activeWindow("postabort-new-owner-presented");
        requirePhase(replacement!=previous,"postabort-new-window");
        const auto beforeStale=counts();
        staleAction.handler(staleAction);
        requirePhase(activeWindow("stale-action-preserves-new-owner")==replacement&&counts()==beforeStale&&detached(previous),"stale-action-no-effect");
        stopped.store(true);waitPending();drain();e.join();
        assert(result.code==ModalSDK::Code::Cancelled&&result.accepted&&result.closed&&result.decision==ModalSDK::Decision::None);
        requireClosed(replacement,"postcommit-stop-detached");
        requirePhase(detached(previous),"postcommit-stop-previous-owner-intact");
    }
    @autoreleasepool{
        std::thread f([&]{@autoreleasepool{result=TLinkPresentSDKRootModal(owner,alert,allowed);}});waitPending();drain();
        UIWindow *window=activeWindow("timeout-presented");fire(timers.count-1);f.join();
        assert(result.code==ModalSDK::Code::Timeout&&result.accepted&&result.closed&&result.decision==ModalSDK::Decision::None);
        requireClosed(window,"timeout-detached");
    }
    const CGRect savedBounds=activeScene.coordinateSpace.bounds;activeScene.coordinateSpace.bounds=CGRectZero;
    const auto beforeMalformed=counts();
    std::thread malformed([&]{@autoreleasepool{result=TLinkPresentSDKRootModal(owner,alert,allowed);}});waitPending();drain();malformed.join();
    requirePhase(result.code==ModalSDK::Code::BackendUnavailable&&!result.accepted&&!sSDKModalInFlight.load()&&counts()==beforeMalformed,"invalid-bounds-no-presentation");
    activeScene.coordinateSpace.bounds=savedBounds;
    UIWindowScene *savedScene=activeScene;simulateSceneDrift=true;inspectNextWindow=true;
    const auto beforeDrift=counts();
    std::thread drift([&]{@autoreleasepool{result=TLinkPresentSDKRootModal(owner,alert,allowed);}});waitPending();drain();drift.join();
    simulateSceneDrift=false;activeScene=savedScene;
    requirePhase(result.code==ModalSDK::Code::ContextChanged&&!result.accepted&&!inspectNextWindow&&
        windowCreations==beforeDrift.windows+1&&alertCreations==beforeDrift.alerts+1&&
        presentationAttempts==beforeDrift.presents&&showTransitions==beforeDrift.shows&&timers.count==beforeDrift.timers,"scene-drift-no-commit");
    requireClosed(inspectWindow,"scene-drift-detached");inspectWindow=nil;
    failPresentation=true;inspectNextWindow=true;
    std::thread g([&]{@autoreleasepool{result=TLinkPresentSDKRootModal(owner,alert,allowed);}});waitPending();drain();g.join();failPresentation=false;
    requirePhase(result.code==ModalSDK::Code::OutcomeUncertain&&result.accepted&&result.closed&&!inspectNextWindow&&!pendingCount(),"presentation-fault-uncertain");
    requireClosed(inspectWindow,"presentation-fault-detached");inspectWindow=nil;
    @autoreleasepool{
        failHide=true;std::thread h([&]{@autoreleasepool{result=TLinkPresentSDKRootModal(owner,alert,allowed);}});waitPending();drain();
        UIWindow *window=activeWindow("cleanup-fault-presented");choose(0);h.join();failHide=false;
        requirePhase(result.code==ModalSDK::Code::OutcomeUncertain&&result.accepted&&!result.closed&&sSDKModalInFlight.load()&&
            !window.hidden&&window.rootViewController==nil&&window.windowScene==nil,"cleanup-fault-fail-closed");
        const auto beforeBlocked=counts();ModalSDK::Response blocked;
        std::thread next([&]{@autoreleasepool{blocked=TLinkPresentSDKRootModal(owner,alert,allowed);}});next.join();
        requirePhase(blocked.code==ModalSDK::Code::Busy&&!blocked.accepted&&counts()==beforeBlocked&&!pendingCount(),"cleanup-fault-no-replacement");
    }
    [timers removeAllObjects];
    puts("Controlled Apple Root modal presenter: actual source, main refusal, queue ownership/backpressure, fixed labels and numbered choices, exact decision/cleanup, stale expiry, pre/post cancellation, uncertain presentation/cleanup faults.");
}return 0;}
