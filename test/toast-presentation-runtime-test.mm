#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>
#include <dispatch/dispatch.h>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <thread>
#include "../shared/jsruntime/TLinkJSFeedbackCore.h"
#include "../shared/TLinkToastPresentation.h"
typedef struct {CGFloat top,left,bottom,right;} UIEdgeInsets;
static const UIEdgeInsets UIEdgeInsetsZero={0,0,0,0};
static const CGFloat UIFontWeightLight=-0.2,UIWindowLevelAlert=2000;
static const NSInteger ToastFixtureTruncatingTail=4;
typedef NSInteger UISceneActivationState;
static const UISceneActivationState UISceneActivationStateForegroundActive=0,UISceneActivationStateForegroundInactive=1,UISceneActivationStateBackground=2;
static NSString *ToastFixtureRectString(CGRect rect){return [NSString stringWithFormat:@"%.0f,%.0f,%.0f,%.0f",rect.origin.x,rect.origin.y,rect.size.width,rect.size.height];}
@interface UIEvent:NSObject @end
@implementation UIEvent @end
@interface UIColor:NSObject
+(instancetype)clearColor;+(instancetype)whiteColor;+(instancetype)colorWithRed:(CGFloat)r green:(CGFloat)g blue:(CGFloat)b alpha:(CGFloat)a;
@end
@implementation UIColor
+(instancetype)clearColor{return [self new];}+(instancetype)whiteColor{return [self new];}
+(instancetype)colorWithRed:(CGFloat)r green:(CGFloat)g blue:(CGFloat)b alpha:(CGFloat)a{(void)r;(void)g;(void)b;(void)a;return [self new];}
@end
@interface UIFont:NSObject
@property(nonatomic)CGFloat size;
+(instancetype)systemFontOfSize:(CGFloat)size weight:(CGFloat)weight;
@end
@implementation UIFont
+(instancetype)systemFontOfSize:(CGFloat)size weight:(CGFloat)weight{(void)weight;UIFont *font=[self new];font.size=size;return font;}
@end
@interface ToastLayer:NSObject @property(nonatomic)CGFloat cornerRadius; @end
@implementation ToastLayer @end
@interface UIView:NSObject {CGRect _frame,_bounds;}
@property(nonatomic)CGRect frame;@property(nonatomic)CGRect bounds;
@property(nonatomic,strong)UIColor *backgroundColor;
@property(nonatomic,strong)ToastLayer *layer;
@property(nonatomic,strong)NSMutableArray *children;
@property(nonatomic)BOOL hidden,userInteractionEnabled,clipsToBounds,opaque;
@property(nonatomic)CGFloat alpha;
@property(nonatomic)UIEdgeInsets safeAreaInsets;
-(instancetype)initWithFrame:(CGRect)frame;-(void)addSubview:(UIView *)view;
-(void)layoutIfNeeded;-(void)setNeedsLayout;
@end
@implementation UIView
@synthesize frame=_frame,bounds=_bounds;
-(instancetype)init{return [self initWithFrame:CGRectZero];}
-(instancetype)initWithFrame:(CGRect)frame{self=[super init];if(self){self.frame=frame;self.alpha=1;self.layer=[ToastLayer new];self.children=[NSMutableArray array];}return self;}
-(void)setFrame:(CGRect)frame{_frame=frame;_bounds=CGRectMake(0,0,frame.size.width,frame.size.height);}
-(void)addSubview:(UIView *)view{[self.children addObject:view];}
-(void)layoutIfNeeded{}-(void)setNeedsLayout{}
@end
@interface UILabel:UIView
@property(nonatomic,copy)NSString *text;@property(nonatomic,strong)UIFont *font;
@property(nonatomic,strong)UIColor *textColor;
@property(nonatomic)NSInteger numberOfLines,lineBreakMode;
-(CGSize)sizeThatFits:(CGSize)size;
@end
@implementation UILabel
-(CGSize)sizeThatFits:(CGSize)size{const double width=self.text.length*self.font.size*0.6;
    const double lines=MIN((double)self.numberOfLines,MAX(1.0,ceil(width/MAX(1.0,size.width))));
    return CGSizeMake(MIN(width,size.width),lines*self.font.size*1.2);}
@end
@interface UIViewController:NSObject {UIView *_view;}
@property(nonatomic,strong)UIView *view;-(void)loadView;-(void)viewDidLayoutSubviews;
@end
@implementation UIViewController
-(UIView *)view{if(!_view)[self loadView];return _view;}
-(void)setView:(UIView *)view{_view=view;}
-(void)loadView{self.view=[[UIView alloc] initWithFrame:CGRectZero];}-(void)viewDidLayoutSubviews{}
@end
@interface UIScreen:NSObject
@property(nonatomic)CGRect bounds;@property(nonatomic)CGFloat scale;
+(instancetype)mainScreen;
@end
@implementation UIScreen
+(instancetype)mainScreen{static UIScreen *screen;static dispatch_once_t once;dispatch_once(&once,^{screen=[self new];screen.bounds=CGRectMake(0,0,390,844);screen.scale=3;});return screen;}
@end
@interface UIScene:NSObject @property(nonatomic)UISceneActivationState activationState; @end
@implementation UIScene @end
@class UIWindow;
@interface UIWindowScene:UIScene
@property(nonatomic,strong)UIScreen *screen;@property(nonatomic,strong)UIView *coordinateSpace;
@property(nonatomic,strong)NSArray<UIWindow *> *windows;
@end
@implementation UIWindowScene @end
static unsigned sceneInitializers=0,legacyInitializers=0;
static bool throwOnAttach=false,throwOnLayout=false;
@interface UIWindow:UIView {UIViewController *_rootViewController;}
@property(nonatomic,weak)UIWindowScene *windowScene;
@property(nonatomic,strong)UIViewController *rootViewController;
@property(nonatomic)CGFloat windowLevel;@property(nonatomic)BOOL isKeyWindow;
-(instancetype)initWithWindowScene:(UIWindowScene *)scene;
@end
@implementation UIWindow
@synthesize rootViewController=_rootViewController;
-(instancetype)initWithFrame:(CGRect)frame{self=[super initWithFrame:frame];if(self)++legacyInitializers;return self;}
-(instancetype)initWithWindowScene:(UIWindowScene *)scene{self=[super initWithFrame:scene.coordinateSpace.bounds];if(self){self.windowScene=scene;++sceneInitializers;}return self;}
-(void)setRootViewController:(UIViewController *)controller{if(controller&&throwOnAttach)@throw [NSException exceptionWithName:@"fixture_attach" reason:nil userInfo:nil];_rootViewController=controller;if(controller)controller.view.frame=self.bounds;}
-(void)layoutIfNeeded{if(throwOnLayout)@throw [NSException exceptionWithName:@"fixture_layout" reason:nil userInfo:nil];self.rootViewController.view.frame=self.bounds;[self.rootViewController viewDidLayoutSubviews];}
@end
@interface UIApplication:NSObject @property(nonatomic,strong)NSSet<UIScene *> *connectedScenes;+(instancetype)sharedApplication; @end
@implementation UIApplication
+(instancetype)sharedApplication{static UIApplication *app;static dispatch_once_t once;dispatch_once(&once,^{app=[self new];app.connectedScenes=[NSSet set];});return app;}
@end
@interface UIDevice:NSObject @property(nonatomic,copy)NSString *systemVersion;+(instancetype)currentDevice; @end
@implementation UIDevice
+(instancetype)currentDevice{static UIDevice *device;static dispatch_once_t once;dispatch_once(&once,^{device=[self new];device.systemVersion=@"16.5-fixture";});return device;}
@end
@interface Toast:NSObject
+(void)hideToast;+(void)showToastWithContent:(NSString *)content type:(int)type duration:(float)duration position:(int)position fontSize:(int)fontSize;
-(void)show;-(void)setContent:(NSString *)content;-(void)setBackgroundColor:(UIColor *)color;-(void)setDuration:(int)value;
@end
static NSMutableArray *pending,*timers,*delays;
static void toastAsync(dispatch_queue_t queue,dispatch_block_t block){assert(queue==dispatch_get_main_queue());@synchronized(pending){[pending addObject:[block copy]];}}
static dispatch_time_t toastTime(dispatch_time_t base,int64_t delta){assert(base==DISPATCH_TIME_NOW&&delta>=0);return delta<int64_t(250)*int64_t(NSEC_PER_MSEC)?dispatch_time(base,delta):(dispatch_time_t)delta;}
static void toastAfter(dispatch_time_t when,dispatch_queue_t queue,dispatch_block_t block){assert(queue==dispatch_get_main_queue());[timers addObject:[block copy]];[delays addObject:@(when)];}
#define dispatch_async toastAsync
#define dispatch_after toastAfter
#define dispatch_time toastTime
#define TLINK_SDK_TOAST_FIXTURE 1
#include "ToastPresentationUnderTest.inc"
#undef dispatch_async
#undef dispatch_after
#undef dispatch_time
static NSUInteger pendingCount(){@synchronized(pending){return pending.count;}}
static void waitPending(){for(unsigned i=0;i<3000&&!pendingCount();++i)std::this_thread::sleep_for(std::chrono::milliseconds(1));assert(pendingCount()==1);}
static void drain(){for(;;){dispatch_block_t block=nil;@synchronized(pending){if(!pending.count)break;block=(dispatch_block_t)pending[0];[pending removeObjectAtIndex:0];}block();}}
static void fire(NSUInteger index){dispatch_block_t block=(dispatch_block_t)timers[index];block();}
static UIWindowScene *scene(UIScreen *screen,UISceneActivationState state){
    UIWindowScene *value=[UIWindowScene new];value.screen=screen;value.activationState=state;
    value.coordinateSpace=[[UIView alloc] initWithFrame:screen.bounds];value.windows=@[];return value;
}
int main(){@autoreleasepool{
    pending=[NSMutableArray array];timers=[NSMutableArray array];delays=[NSMutableArray array];
    UIScreen *screen=[UIScreen mainScreen];UIWindowScene *active=scene(screen,UISceneActivationStateForegroundActive);
    UIWindowScene *inactive=scene(screen,UISceneActivationStateForegroundInactive),*background=scene(screen,UISceneActivationStateBackground);
    UIScreen *external=[UIScreen new];external.bounds=CGRectMake(0,0,1920,1080);UIWindowScene *foreign=scene(external,UISceneActivationStateForegroundActive);
    UIWindow *host=[[UIWindow alloc] initWithFrame:screen.bounds];host.windowScene=active;host.isKeyWindow=YES;host.windowLevel=3500;
    UIWindow *cover=[[UIWindow alloc] initWithFrame:screen.bounds];cover.windowScene=active;cover.windowLevel=5000;
    host.safeAreaInsets=(UIEdgeInsets){44,0,34,0};active.windows=@[host,cover];
    [UIApplication sharedApplication].connectedScenes=[NSSet setWithArray:@[inactive,foreign,background,active]];
    NSMutableString *message=[@"scene snapshot" mutableCopy];
    [Toast showToastWithContent:message type:4 duration:3 position:0 fontSize:17];[message setString:@"changed"];
    assert(!sTLinkToastWindow&&!timers.count&&pending.count==1);drain();
    assert(sceneInitializers==1&&sTLinkToastWindow.windowScene==active&&!sTLinkToastWindow.hidden&&!sTLinkToastWindow.isKeyWindow);
    assert(!sTLinkToastWindow.userInteractionEnabled&&!sTLinkToastWindow.opaque&&sTLinkToastWindow.windowLevel==5001);
    TLinkRootToastController *controller=(TLinkRootToastController *)sTLinkToastWindow.rootViewController;
    assert([controller.label.text isEqualToString:@"scene snapshot"]&&controller.card.frame.origin.y==56);
    assert(timers.count==1&&[delays[0] unsignedLongLongValue]==3000000000ULL);
    __weak UIWindow *old=sTLinkToastWindow;controller=nil;
    @autoreleasepool{[Toast showToastWithContent:@"replacement" type:3 duration:2 position:1 fontSize:0];drain();}
    assert(!old&&sTLinkToastWindow&&timers.count==2);fire(0);assert(sTLinkToastWindow);
    controller=(TLinkRootToastController *)sTLinkToastWindow.rootViewController;
    CGRect card=controller.card.frame;assert(CGRectGetMaxY(card)==844-34-12);
    sTLinkToastWindow.frame=CGRectMake(0,0,844,390);[sTLinkToastWindow layoutIfNeeded];card=controller.card.frame;
    assert(card.origin.x>=0&&CGRectGetMaxX(card)<=844&&CGRectGetMaxY(card)<=390);
    assert([(TLinkRootToastWindow *)sTLinkToastWindow hitTest:CGPointZero withEvent:nil]==nil);
    controller=nil;[Toast hideToast];drain();assert(!sTLinkToastWindow);fire(1);assert(!sTLinkToastWindow);
    [UIApplication sharedApplication].connectedScenes=[NSSet set];const unsigned legacy=legacyInitializers;
    [Toast showToastWithContent:@"legacy" type:1 duration:1 position:0 fontSize:-100];drain();
    assert(legacyInitializers==legacy+1&&sTLinkToastWindow.rootViewController&&!sTLinkToastWindow.windowScene);
    controller=(TLinkRootToastController *)sTLinkToastWindow.rootViewController;assert(controller.fontSize==8);controller=nil;
    fire(2);assert(!sTLinkToastWindow);
    [timers removeAllObjects];[delays removeAllObjects];
    for(unsigned n=0;n<128;++n){@autoreleasepool{
        [Toast showToastWithContent:@"cycle" type:2 duration:1 position:(int)(n%2) fontSize:12];drain();
        assert(sTLinkToastWindow&&sTLinkToastWindow.rootViewController);[Toast hideToast];drain();assert(!sTLinkToastWindow);
        fire(timers.count-1);
    }}
    assert(!sTLinkToastWindow&&!pending.count);[timers removeAllObjects];[UIApplication sharedApplication].connectedScenes=[NSSet set];

    // SDK typed presenter: real implementation, controlled UIKit and synchronized main queue.
    namespace ToastSDK=TLinkJSSDK::Feedback;
    const ToastSDK::Owner owner{"fixture-root",1};ToastSDK::Plan plan;plan.text="SDK toast";plan.durationMs=750;plan.fontSize=22;
    const ToastSDK::Stop allowed=[]{return ToastSDK::Code::OK;};
    assert(TLinkPresentSDKRootToast(owner,plan,allowed).code==ToastSDK::Code::OK);
    assert(sTLinkToastWindow&&!sTLinkToastWindow.hidden&&timers.count==1);
    UIWindow *sdk=sTLinkToastWindow;
    auto result=TLinkPresentSDKRootToast(ToastSDK::Owner{"different-run",1},plan,allowed);
    assert(result.code==ToastSDK::Code::Busy&&!result.accepted&&sTLinkToastWindow==sdk&&timers.count==1);
    [Toast showToastWithContent:@"legacy replacement" type:3 duration:2 position:1 fontSize:0];drain();
    assert(sTLinkToastWindow!=sdk&&timers.count==2);fire(0);assert(sTLinkToastWindow);
    sdk=nil;UIWindow *legacyWindow=sTLinkToastWindow;
    result=TLinkPresentSDKRootToast(owner,plan,allowed);
    assert(result.code==ToastSDK::Code::Busy&&!result.accepted&&sTLinkToastWindow==legacyWindow);
    fire(1);assert(!sTLinkToastWindow);legacyWindow=nil;
    [timers removeAllObjects];[delays removeAllObjects];
    // Exact own timer expires without requiring run close or a subsequent request.
    result=TLinkPresentSDKRootToast(owner,plan,allowed);
    assert(result.code==ToastSDK::Code::OK&&result.accepted&&sTLinkToastWindow&&timers.count==1);
    assert([delays[0] unsignedLongLongValue]==750000000ULL);fire(0);assert(!sTLinkToastWindow);
    [timers removeAllObjects];[delays removeAllObjects];
    unsigned polls=0;
    result=TLinkPresentSDKRootToast(owner,plan,[&]{return ++polls>=3?ToastSDK::Code::Cancelled:ToastSDK::Code::OK;});
    assert(result.code==ToastSDK::Code::Cancelled&&!result.accepted&&!sTLinkToastWindow&&!timers.count);
    throwOnAttach=true;result=TLinkPresentSDKRootToast(owner,plan,allowed);throwOnAttach=false;
    assert(result.code==ToastSDK::Code::BackendUnavailable&&!result.accepted&&!sTLinkToastWindow&&!timers.count);
    throwOnLayout=true;result=TLinkPresentSDKRootToast(owner,plan,allowed);throwOnLayout=false;
    assert(result.code==ToastSDK::Code::OutcomeUncertain&&result.accepted&&!sTLinkToastWindow&&timers.count==1);
    fire(0);assert(!sTLinkToastWindow);[timers removeAllObjects];[delays removeAllObjects];
    // Worker dispatch uses actual semaphore wait but a manually drained, synchronized UI queue.
    std::atomic<bool> stopWorker{false};ToastSDK::DispatchResult workerResult;
    std::thread worker([&]{@autoreleasepool{workerResult=TLinkPresentSDKRootToast(owner,plan,[&]{
        return stopWorker.load()?ToastSDK::Code::Cancelled:ToastSDK::Code::OK;
    });}});
    waitPending();stopWorker.store(true);worker.join();
    assert(workerResult.code==ToastSDK::Code::Cancelled&&!workerResult.accepted);
    assert(pendingCount()==1&&!sTLinkToastWindow);
    result=TLinkPresentSDKRootToast(owner,plan,allowed);
    assert(result.code==ToastSDK::Code::Busy&&!result.accepted);
    drain();assert(!sTLinkToastWindow&&!timers.count&&!sSDKToastQueued.load());
    std::thread worker2([&]{@autoreleasepool{workerResult=TLinkPresentSDKRootToast(owner,plan,allowed);}});
    waitPending();drain();worker2.join();
    assert(workerResult.code==ToastSDK::Code::OK&&workerResult.accepted&&sTLinkToastWindow&&timers.count==1);
    fire(0);assert(!sTLinkToastWindow&&!pendingCount());[timers removeAllObjects];[delays removeAllObjects];
    puts("SDK Root typed toast presenter passed: owned non-displacing admission, generation expiry, precommit stop/exceptions, uncertain commit cleanup, worker cancellation and bounded queue.");

    puts("Toast UIKit adapter passed: actual scene/root-controller/point layout, active main-display selection, legacy fallback, immutable message, above-host non-key passthrough, timer starts after main delivery, replacement/hide/rotation/stale callbacks and 128 lifecycles. UIKit is controlled; real iOS 16.5 rendering remains a device check.");
}return 0;}
