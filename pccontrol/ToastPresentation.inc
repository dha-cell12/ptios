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
