#import <UIKit/UIKit.h>
#import <mach/mach.h>
#include "TLinkTestHostState.h"
#import "THUIReadinessPanel.h"

static NSString *const THUnicode=@"Lỗi thử nghiệm tiếng Việt 🚦";
static NSString *THId(NSString *suffix){return [@"tlink.testhost." stringByAppendingString:suffix];}
static NSDictionary *THRect(UIView *view){
    if(!view||!view.window||view.hidden)return @{};
    for(UIView *parent=view.superview;parent;parent=parent.superview)if(parent.hidden)return @{};
    CGRect r=[view convertRect:view.bounds toView:nil];
    return @{@"x":@(r.origin.x),@"y":@(r.origin.y),@"width":@(r.size.width),@"height":@(r.size.height)};
}
static NSDictionary *THMemory(void){
    mach_task_basic_info_data_t basic={};mach_msg_type_number_t count=MACH_TASK_BASIC_INFO_COUNT;
    const bool resident=task_info(mach_task_self(),MACH_TASK_BASIC_INFO,(task_info_t)&basic,&count)==KERN_SUCCESS;
    task_vm_info_data_t vm={};count=TASK_VM_INFO_COUNT;
    const bool footprint=task_info(mach_task_self(),TASK_VM_INFO,(task_info_t)&vm,&count)==KERN_SUCCESS;
    task_thread_times_info_data_t times={};count=TASK_THREAD_TIMES_INFO_COUNT;
    const bool cpu=task_info(mach_task_self(),TASK_THREAD_TIMES_INFO,(task_info_t)&times,&count)==KERN_SUCCESS;
    return @{@"source":@"self_mach_task_info",@"resident_bytes":resident?(id)@(basic.resident_size):NSNull.null,
        @"physical_footprint_bytes":footprint?(id)@(vm.phys_footprint):NSNull.null,
        @"cpu_seconds":cpu?(id)@(times.user_time.seconds+times.system_time.seconds+(times.user_time.microseconds+times.system_time.microseconds)/1e6):NSNull.null};
}

@interface THStateLabel:UILabel
@property(nonatomic,copy) NSString *(^snapshot)(void);
@end
@implementation THStateLabel
- (NSString *)accessibilityValue {
    if(NSThread.isMainThread)return self.snapshot?self.snapshot():@"";
    __block NSString *value=@"";
    dispatch_sync(dispatch_get_main_queue(),^{value=self.snapshot?self.snapshot():@"";});return value;
}
@end

// Clipboard preservation belongs only to the explicitly invoked fixture.
// Original content stays in this app's memory and never enters ground truth.
@interface THClipboard:NSObject
@property(nonatomic,strong) NSArray<NSDictionary *> *saved;
@property(nonatomic,assign) NSInteger written;
@property(nonatomic,copy) NSString *status;
- (void)copyFixture;
- (void)restore;
@end
@implementation THClipboard
- (instancetype)init {if((self=[super init]))_status=@"not_requested";return self;}
- (void)copyFixture {
    if(self.saved){self.status=@"already_owned";return;}
    UIPasteboard *board=UIPasteboard.generalPasteboard;const NSInteger before=board.changeCount;
    NSArray *items=board.items;NSUInteger size=0;NSMutableArray *snapshot=[NSMutableArray array];
    if(items.count>8){self.status=@"unsupported_clipboard_format";return;}
    for(NSDictionary *item in items){NSMutableDictionary *owned=[NSMutableDictionary dictionary];for(NSString *key in item){
        id value=item[key];
        if(![@[@"public.utf8-plain-text",@"public.utf16-external-plain-text",@"public.text",@"public.plain-text"] containsObject:key]){self.status=@"unsupported_clipboard_format";return;}
        NSUInteger bytes=0;
        if([value isKindOfClass:NSString.class]){
            if([value length]>65536){self.status=@"clipboard_snapshot_too_large";return;}
            bytes=[value lengthOfBytesUsingEncoding:NSUTF8StringEncoding];
        }
        else if([value isKindOfClass:NSData.class])bytes=[value length];
        else {self.status=@"unsupported_clipboard_format";return;}
        if(bytes>65536-size){self.status=@"clipboard_snapshot_too_large";return;}size+=bytes;owned[key]=[value copy];
    }[snapshot addObject:[owned copy]];}
    if(board.changeCount!=before){self.status=@"external_change_preserved";return;}
    self.saved=[snapshot copy];board.string=THUnicode;self.written=board.changeCount;self.status=@"owned";
}
- (void)restore {
    if(!self.saved)return;
    UIPasteboard *board=UIPasteboard.generalPasteboard;
    if(board.changeCount==self.written){board.items=self.saved;self.status=[board.items isEqualToArray:self.saved]?@"restored":@"restore_unverified_or_external_change";}
    else self.status=@"external_change_preserved";
    self.saved=nil;
}
@end

@interface THTouchPad:UIView
@property(nonatomic,assign) TLinkTestHostState *state;
@property(nonatomic,copy) void (^changed)(void);
@property(nonatomic,strong) NSMutableDictionary<NSValue *,NSNumber *> *slots;
@end
@implementation THTouchPad
- (instancetype)init {
    if((self=[super init])){
        self.multipleTouchEnabled=YES;self.backgroundColor=[UIColor colorWithRed:0.10 green:0.25 blue:0.60 alpha:1];
        self.accessibilityIdentifier=THId(@"touchpad");self.isAccessibilityElement=YES;self.accessibilityLabel=@"Multitouch pad";
        self.slots=[NSMutableDictionary dictionary];
    }return self;
}
- (void)events:(NSSet<UITouch *> *)touches phase:(unsigned)phase {
    for(UITouch *touch in touches){
        NSValue *key=[NSValue valueWithNonretainedObject:touch];NSNumber *slot=self.slots[key];
        if(phase==1&&!slot){for(unsigned i=0;i<20;++i)if(!(self.state->activeTouches&(1U<<i))){slot=@(i);self.slots[key]=slot;break;}}
        if(!slot)continue;
        self.state->touch(slot.unsignedIntValue,phase);
        if(phase==0||phase==3)[self.slots removeObjectForKey:key];
    }
    if(self.changed)self.changed();
}
- (void)touchesBegan:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event {(void)event;[self events:touches phase:1];}
- (void)touchesMoved:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event {(void)event;[self events:touches phase:2];}
- (void)touchesEnded:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event {(void)event;[self events:touches phase:0];}
- (void)touchesCancelled:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event {(void)event;[self events:touches phase:3];}
@end

@interface THPattern:UIView
@end
@implementation THPattern
- (void)drawRect:(CGRect)rect {
    (void)rect;CGContextRef context=UIGraphicsGetCurrentContext();
    for(unsigned y=0;y<8;++y)for(unsigned x=0;x<8;++x){
        // Asymmetric fixed template, independent of runtime screenshots.
        const bool black=((x*3+y*5+x*y)%7)<3;
        CGContextSetGrayFillColor(context,black?0:1,1);
        CGContextFillRect(context,CGRectMake(x*self.bounds.size.width/8,y*self.bounds.size.height/8,self.bounds.size.width/8+0.5,self.bounds.size.height/8+0.5));
    }
}
@end

@interface THController:UIViewController<UITextFieldDelegate,UIScrollViewDelegate>{
    TLinkTestHostState _state;
}
@property(nonatomic,strong) THStateLabel *stateLabel;
@property(nonatomic,strong) UILabel *counterLabel,*delayed,*marker;
@property(nonatomic,strong) UITextField *input;
@property(nonatomic,strong) THClipboard *clipboard;
@property(nonatomic,strong) UISegmentedControl *pages;
@property(nonatomic,strong) UIStackView *stack;
@property(nonatomic,strong) UIView *content,*dragCanvas,*draggable,*drop,*color,*pattern;
@property(nonatomic,strong) THTouchPad *pad;
@property(nonatomic,strong) UIScrollView *list;
@property(nonatomic,strong) NSArray<UIView *> *pageViews;
@property(nonatomic,strong) NSDictionary *build;
@end
@implementation THController
- (UIButton *)button:(NSString *)title identifier:(NSString *)identifier action:(SEL)action {
    UIButton *button=[UIButton buttonWithType:UIButtonTypeSystem];[button setTitle:title forState:UIControlStateNormal];
    button.accessibilityIdentifier=THId(identifier);[button addTarget:self action:action forControlEvents:UIControlEventTouchUpInside];
    [button.heightAnchor constraintGreaterThanOrEqualToConstant:36].active=YES;return button;
}
- (UILabel *)label:(NSString *)text identifier:(NSString *)identifier {
    UILabel *label=[UILabel new];label.text=text;label.numberOfLines=0;label.accessibilityIdentifier=THId(identifier);return label;
}
- (UIStackView *)column:(NSArray<UIView *> *)views {
    UIStackView *stack=[[UIStackView alloc] initWithArrangedSubviews:views];stack.axis=UILayoutConstraintAxisVertical;stack.spacing=6;return stack;
}
- (UIStackView *)row:(NSArray<UIView *> *)views {
    UIStackView *stack=[[UIStackView alloc] initWithArrangedSubviews:views];stack.axis=UILayoutConstraintAxisHorizontal;stack.distribution=UIStackViewDistributionFillEqually;stack.spacing=4;return stack;
}
- (void)viewDidLoad {
    [super viewDidLoad];self.title=@"TLink TestHost";self.view.backgroundColor=UIColor.whiteColor;
    self.clipboard=[THClipboard new];self.build=[NSDictionary dictionaryWithContentsOfURL:[NSBundle.mainBundle URLForResource:@"TestHostBuildInfo" withExtension:@"plist"]]?:@{};
    __weak THController *weakSelf=self;
    self.stateLabel=[THStateLabel new];self.stateLabel.textColor=UIColor.darkGrayColor;self.stateLabel.font=[UIFont systemFontOfSize:11];
    self.stateLabel.accessibilityIdentifier=THId(@"state");self.stateLabel.accessibilityLabel=@"TestHost ground truth";self.stateLabel.isAccessibilityElement=YES;
    self.stateLabel.snapshot=^NSString *{return [weakSelf snapshotJSON]?:@"";};
    self.pages=[[UISegmentedControl alloc] initWithItems:@[@"Controls",@"Gestures",@"Vision"]];self.pages.selectedSegmentIndex=0;
    self.pages.accessibilityIdentifier=THId(@"pages");[self.pages addTarget:self action:@selector(selectPage) forControlEvents:UIControlEventValueChanged];
    // Separate buttons make page selection independent of segmented AX labels.
    UIStackView *navigation=[self row:@[[self button:@"Controls" identifier:@"controls" action:@selector(controls)],
        [self button:@"Gestures" identifier:@"gestures" action:@selector(gestures)],
        [self button:@"Vision" identifier:@"vision" action:@selector(vision)],
        [self button:@"Reset" identifier:@"reset" action:@selector(reset)]]];
    self.counterLabel=[self label:@"Counter 0" identifier:@"counter"];
    self.input=[UITextField new];self.input.borderStyle=UITextBorderStyleRoundedRect;self.input.placeholder=@"Paste Unicode here";
    self.input.accessibilityIdentifier=THId(@"input");self.input.delegate=self;self.input.autocorrectionType=UITextAutocorrectionTypeNo;
    [self.input addTarget:self action:@selector(edited) forControlEvents:UIControlEventEditingChanged];
    [self.input.heightAnchor constraintEqualToConstant:40].active=YES;
    self.delayed=[self label:@"DELAY READY" identifier:@"delayed"];
    self.list=[UIScrollView new];self.list.accessibilityIdentifier=THId(@"list");self.list.delegate=self;
    UIView *listContent=[UIView new];[self.list addSubview:listContent];listContent.translatesAutoresizingMaskIntoConstraints=NO;
    UIStackView *rows=[self column:@[]];rows.translatesAutoresizingMaskIntoConstraints=NO;[listContent addSubview:rows];
    for(unsigned i=0;i<30;++i){UILabel *label=[self label:[NSString stringWithFormat:@"Row %02u — tiếng Việt",i] identifier:[NSString stringWithFormat:@"row.%02u",i]];[label.heightAnchor constraintEqualToConstant:28].active=YES;[rows addArrangedSubview:label];}
    [NSLayoutConstraint activateConstraints:@[[listContent.topAnchor constraintEqualToAnchor:self.list.contentLayoutGuide.topAnchor],
        [listContent.bottomAnchor constraintEqualToAnchor:self.list.contentLayoutGuide.bottomAnchor],
        [listContent.leadingAnchor constraintEqualToAnchor:self.list.contentLayoutGuide.leadingAnchor],
        [listContent.trailingAnchor constraintEqualToAnchor:self.list.contentLayoutGuide.trailingAnchor],
        [listContent.widthAnchor constraintEqualToAnchor:self.list.frameLayoutGuide.widthAnchor],
        [rows.topAnchor constraintEqualToAnchor:listContent.topAnchor],[rows.bottomAnchor constraintEqualToAnchor:listContent.bottomAnchor],
        [rows.leadingAnchor constraintEqualToAnchor:listContent.leadingAnchor],[rows.trailingAnchor constraintEqualToAnchor:listContent.trailingAnchor],
        [self.list.heightAnchor constraintEqualToConstant:140]]];
    UIView *controls=[self column:@[self.counterLabel,[self button:@"Increment once" identifier:@"increment" action:@selector(increment)],
        [self label:THUnicode identifier:@"unicode"],self.input,
        [self row:@[[self button:@"Clear" identifier:@"clear" action:@selector(clearText)],
            [self button:@"Copy fixture" identifier:@"copy" action:@selector(copyFixture)],
            [self button:@"Restore" identifier:@"restore" action:@selector(restoreClipboard)]]],
        [self row:@[[self button:@"Delay 500 ms" identifier:@"delay" action:@selector(beginDelay)],
            [self button:@"Hide delay" identifier:@"hideDelay" action:@selector(hideDelay)]]],self.delayed,self.list,
        [self button:@"UI readiness (local lab)" identifier:@"ui.readiness" action:@selector(openUIReadiness)]]];
    self.pad=[THTouchPad new];self.pad.state=&_state;self.pad.changed=^{[weakSelf publish];};[self.pad.heightAnchor constraintEqualToConstant:130].active=YES;
    self.dragCanvas=[UIView new];self.dragCanvas.backgroundColor=[UIColor colorWithWhite:0.95 alpha:1];[self.dragCanvas.heightAnchor constraintEqualToConstant:140].active=YES;
    self.draggable=[self label:@"DRAG" identifier:@"drag"];self.draggable.backgroundColor=UIColor.systemBlueColor;self.draggable.userInteractionEnabled=YES;
    self.drop=[self label:@"DROP" identifier:@"drop"];self.drop.backgroundColor=UIColor.systemGreenColor;
    [self.dragCanvas addSubview:self.drop];[self.dragCanvas addSubview:self.draggable];
    [self.draggable addGestureRecognizer:[[UIPanGestureRecognizer alloc] initWithTarget:self action:@selector(pan:)]];
    UIView *gestures=[self column:@[[self label:@"Touch pad: two fingers; release both." identifier:@"touch.instructions"],self.pad,self.dragCanvas]];
    self.marker=[self label:@"FRAME A" identifier:@"marker"];self.marker.font=[UIFont monospacedSystemFontOfSize:36 weight:UIFontWeightBold];self.marker.textColor=UIColor.blackColor;
    self.marker.backgroundColor=UIColor.whiteColor;self.marker.textAlignment=NSTextAlignmentCenter;[self.marker.heightAnchor constraintEqualToConstant:80].active=YES;
    self.color=[UIView new];self.color.backgroundColor=[UIColor colorWithRed:224/255.0 green:32/255.0 blue:32/255.0 alpha:1];self.color.isAccessibilityElement=YES;self.color.accessibilityIdentifier=THId(@"color");self.color.accessibilityLabel=@"Red marker";
    [self.color.heightAnchor constraintEqualToConstant:56].active=YES;
    self.pattern=[THPattern new];self.pattern.isAccessibilityElement=YES;self.pattern.accessibilityIdentifier=THId(@"template");self.pattern.accessibilityLabel=@"Fixed asymmetric template";
    [self.pattern.heightAnchor constraintEqualToConstant:80].active=YES;self.pattern.contentMode=UIViewContentModeRedraw;
    UIView *vision=[self column:@[self.marker,[self button:@"Toggle FRAME" identifier:@"toggleFrame" action:@selector(toggleFrame)],self.color,self.pattern]];
    self.pageViews=@[controls,gestures,vision];self.stack=[self column:self.pageViews];
    UIScrollView *scroll=[UIScrollView new];self.content=scroll;self.stack.translatesAutoresizingMaskIntoConstraints=NO;[scroll addSubview:self.stack];
    UIStackView *root=[self column:@[navigation,self.stateLabel,scroll]];root.translatesAutoresizingMaskIntoConstraints=NO;[self.view addSubview:root];
    [NSLayoutConstraint activateConstraints:@[[root.leadingAnchor constraintEqualToAnchor:self.view.safeAreaLayoutGuide.leadingAnchor constant:12],
        [root.trailingAnchor constraintEqualToAnchor:self.view.safeAreaLayoutGuide.trailingAnchor constant:-12],
        [root.topAnchor constraintEqualToAnchor:self.view.safeAreaLayoutGuide.topAnchor],
        [root.bottomAnchor constraintEqualToAnchor:self.view.safeAreaLayoutGuide.bottomAnchor],
        [self.stateLabel.heightAnchor constraintEqualToConstant:20],
        [self.stack.leadingAnchor constraintEqualToAnchor:scroll.contentLayoutGuide.leadingAnchor],
        [self.stack.trailingAnchor constraintEqualToAnchor:scroll.contentLayoutGuide.trailingAnchor],
        [self.stack.topAnchor constraintEqualToAnchor:scroll.contentLayoutGuide.topAnchor],
        [self.stack.bottomAnchor constraintEqualToAnchor:scroll.contentLayoutGuide.bottomAnchor],
        [self.stack.widthAnchor constraintEqualToAnchor:scroll.frameLayoutGuide.widthAnchor]]];
    [NSNotificationCenter.defaultCenter addObserver:self selector:@selector(background) name:UIApplicationDidEnterBackgroundNotification object:nil];
    [self reset];
}
- (void)dealloc {[NSNotificationCenter.defaultCenter removeObserver:self];}
- (void)controls {self.pages.selectedSegmentIndex=0;[self selectPage];}
- (void)gestures {self.pages.selectedSegmentIndex=1;[self selectPage];}
- (void)vision {self.pages.selectedSegmentIndex=2;[self selectPage];}
- (void)selectPage {
    if(_state.activeTouches)return; // Do not remove a view containing held input.
    [self.view endEditing:YES];
    for(NSUInteger i=0;i<self.pageViews.count;++i)self.pageViews[i].hidden=i!=(NSUInteger)self.pages.selectedSegmentIndex;
    [(UIScrollView *)self.content setContentOffset:CGPointZero animated:NO];[self.view setNeedsLayout];[self publish];
}
- (void)reset {
    [self.clipboard restore];_state.reset();self.input.text=@"";
    for(UIGestureRecognizer *gesture in self.draggable.gestureRecognizers){gesture.enabled=NO;gesture.enabled=YES;}
    [self.list setContentOffset:CGPointZero animated:NO];self.pages.selectedSegmentIndex=0;[self selectPage];[self.view setNeedsLayout];[self publish];
}
- (void)openUIReadiness {
    if(_state.activeTouches||self.presentedViewController)return;
    [self.view endEditing:YES];
    [self presentViewController:THCreateUIReadinessPanel() animated:YES completion:nil];
}
- (void)increment {_state.increment();[self publish];}
- (void)clearText {self.input.text=@"";_state.changed();[self publish];}
- (void)edited {_state.changed();[self publish];}
- (BOOL)textField:(UITextField *)field shouldChangeCharactersInRange:(NSRange)range replacementString:(NSString *)string {
    NSString *text=[field.text stringByReplacingCharactersInRange:range withString:string];return [text lengthOfBytesUsingEncoding:NSUTF8StringEncoding]<=4096;
}
- (BOOL)textFieldShouldReturn:(UITextField *)field {[field resignFirstResponder];return YES;}
- (void)copyFixture {[self.clipboard copyFixture];[self publish];}
- (void)restoreClipboard {[self.clipboard restore];[self publish];}
- (void)beginDelay {
    const uint64_t token=_state.beginDelay(),owner=_state.generation;[self publish];__weak THController *weakSelf=self;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,500*NSEC_PER_MSEC),dispatch_get_main_queue(),^{
        THController *strongSelf=weakSelf;if(strongSelf&&strongSelf->_state.finishDelay(token,owner))[strongSelf publish];
    });
}
- (void)hideDelay {_state.cancelDelay();[self publish];}
- (void)toggleFrame {_state.toggleFrame();[self publish];}
- (void)background {_state.cancelDelay();[self.clipboard restore];[self publish];}
- (void)scrollViewDidScroll:(UIScrollView *)scroll {if(scroll==self.list){_state.scrolled(scroll.contentOffset.y);[self publish];}}
- (void)pan:(UIPanGestureRecognizer *)pan {
    CGPoint point=[pan locationInView:self.dragCanvas];
    if(pan.state==UIGestureRecognizerStateBegan||pan.state==UIGestureRecognizerStateChanged){
        self.draggable.center=CGPointMake(std::max(30.0,std::min((double)self.dragCanvas.bounds.size.width-30,(double)point.x)),std::max(25.0,std::min(115.0,(double)point.y)));
    }
    if(pan.state==UIGestureRecognizerStateEnded||pan.state==UIGestureRecognizerStateCancelled||pan.state==UIGestureRecognizerStateFailed){
        _state.drag(pan.state==UIGestureRecognizerStateEnded&&CGRectContainsPoint(self.drop.frame,point));[self publish];
    }
}
- (void)viewDidLayoutSubviews {
    [super viewDidLayoutSubviews];
    self.drop.frame=CGRectMake(std::max(0.0,(double)self.dragCanvas.bounds.size.width-90),35,80,70);
    if(!self.draggable.gestureRecognizers.firstObject||self.draggable.gestureRecognizers.firstObject.state==UIGestureRecognizerStatePossible)
        self.draggable.frame=CGRectMake(8,45,60,50);
}
- (void)publish {
    self.counterLabel.text=[NSString stringWithFormat:@"Counter %u",_state.counter];self.delayed.hidden=!_state.delayedVisible;
    self.marker.text=_state.frameB?@"FRAME B":@"FRAME A";
    self.stateLabel.text=[NSString stringWithFormat:@"Generation %llu • revision %llu • touches %u",(unsigned long long)_state.generation,(unsigned long long)_state.revision,_state.activeCount()];
}
- (NSString *)snapshotJSON {
    NSAssert(NSThread.isMainThread,@"Ground truth is main-owned");
    UIInterfaceOrientation orientation=self.view.window.windowScene?self.view.window.windowScene.interfaceOrientation:UIInterfaceOrientationUnknown;
    NSString *name=@"unknown";
    if(orientation==UIInterfaceOrientationPortrait)name=@"portrait";
    if(orientation==UIInterfaceOrientationPortraitUpsideDown)name=@"portrait_upside_down";
    if(orientation==UIInterfaceOrientationLandscapeLeft)name=@"landscape_left";
    if(orientation==UIInterfaceOrientationLandscapeRight)name=@"landscape_right";
    UIScreen *screen=self.view.window.screen?:UIScreen.mainScreen;
    NSDictionary *value=@{@"schema":@"tlink_testhost_state_v1",@"bundle_id":NSBundle.mainBundle.bundleIdentifier?:@"",
        @"build_sha":self.build[@"source_sha"]?:@"unknown",@"build_dirty":self.build[@"source_dirty"]?:@YES,
        @"ios":UIDevice.currentDevice.systemVersion,@"generation":@(_state.generation),@"revision":@(_state.revision),
        @"counter":@(_state.counter),@"text":self.input.text?:@"",@"unicode":THUnicode,@"clipboard":self.clipboard.status,
        @"delayed_visible":@(_state.delayedVisible),@"delay_pending":@(_state.delayPending),@"frame":_state.frameB?@"B":@"A",
        @"scroll_y":@(_state.scrollY),@"scroll_events":@(_state.scrollEvents),@"drag_drops":@(_state.dragDrops),@"drag_cancels":@(_state.dragCancels),
        @"active_touches":@(_state.activeCount()),@"peak_touches":@(_state.peakTouches),@"touch_began":@(_state.touchBegan),@"touch_ended":@(_state.touchEnded),@"touch_cancelled":@(_state.touchCancelled),
        @"viewport":@{@"width":@(self.view.window.bounds.size.width),@"height":@(self.view.window.bounds.size.height),@"scale":@(screen.scale),@"native_scale":@(screen.nativeScale),@"orientation":name,@"orientation_verified":@(orientation!=UIInterfaceOrientationUnknown&&self.view.window.windowScene!=nil),@"source":@"UIKit_window"},
        @"regions":@{@"marker":THRect(self.marker),@"color":THRect(self.color),@"template":THRect(self.pattern),@"touchpad":THRect(self.pad),@"drag":THRect(self.draggable),@"drop":THRect(self.drop),@"list":THRect(self.list)},
        @"metrics":THMemory()};
    NSData *data=[NSJSONSerialization dataWithJSONObject:value options:NSJSONWritingSortedKeys error:nil];
    return data?[[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding]:@"";
}
- (BOOL)shouldAutorotate {return YES;}
- (UIInterfaceOrientationMask)supportedInterfaceOrientations {return UIInterfaceOrientationMaskAll;}
@end

@interface THSceneDelegate:UIResponder<UIWindowSceneDelegate>
@property(nonatomic,strong) UIWindow *window;
@end
@implementation THSceneDelegate
- (void)scene:(UIScene *)scene willConnectToSession:(UISceneSession *)session options:(UISceneConnectionOptions *)options {
    (void)session;(void)options;if(![scene isKindOfClass:UIWindowScene.class])return;
    self.window=[[UIWindow alloc] initWithWindowScene:(UIWindowScene *)scene];
    self.window.rootViewController=[THController new];[self.window makeKeyAndVisible];
}
@end
@interface THAppDelegate:UIResponder<UIApplicationDelegate>
@end
@implementation THAppDelegate
- (BOOL)application:(UIApplication *)application didFinishLaunchingWithOptions:(NSDictionary *)options {
    (void)application;(void)options;
    return YES;
}
@end
int main(int argc,char *argv[]){@autoreleasepool{return UIApplicationMain(argc,argv,nil,NSStringFromClass(THAppDelegate.class));}}
