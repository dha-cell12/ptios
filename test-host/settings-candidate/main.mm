#import <UIKit/UIKit.h>
#include "THSettingsCandidateBridge.h"
#include "THSettingsCandidatePolicy.h"
#include "../../shared/TLinkNativeBudget.h"
#import <CoreFoundation/CoreFoundation.h>
#import <TargetConditionals.h>

static const NSUInteger THReportLimit=32768;
@interface THSettingsController:UIViewController {
    THSettingsCandidate::Policy _policy;
    THSettingsCandidate::Plan _callPlan;
}
@property(nonatomic,strong) UISwitch *authorization;
@property(nonatomic,strong) UISlider *target;
@property(nonatomic,strong) UILabel *status;
@property(nonatomic,strong) UILabel *targetText;
@property(nonatomic,strong) UITextView *details;
@property(nonatomic,strong) UIButton *captureButton;
@property(nonatomic,strong) UIButton *applyButton;
@property(nonatomic,strong) UIButton *restoreButton;
@property(nonatomic,strong) UIButton *closeButton;
@property(nonatomic,strong) UIButton *exportButton;
@property(nonatomic,strong) NSMutableDictionary *report;
@property(nonatomic,strong) NSDictionary *build;
@property(nonatomic,assign) BOOL validBuild;
@property(nonatomic,assign) BOOL callArmed;
@property(nonatomic,assign) BOOL busy;
@property(nonatomic,assign) BOOL saveFailed;
- (BOOL)executionAllowed;
- (BOOL)foreground;
- (NSURL *)reportURL;
- (BOOL)readFirst:(double &)first second:(double &)second;
- (BOOL)saveReport;
- (void)refresh;
- (void)reviewRestore:(BOOL)restore;
- (void)execute:(THSettingsCandidate::Plan)plan;
- (void)revoke;
- (void)activate;
@end
static __weak THSettingsController *THActiveSettingsCall;
bool THSettingsCandidateExecutionAllowed(void){
    if(!NSThread.isMainThread)return false;
    THSettingsController *owner=THActiveSettingsCall;return owner&&[owner executionAllowed];
}
static BOOL THBool(id value){return [value isKindOfClass:NSNumber.class]&&CFGetTypeID((__bridge CFTypeRef)value)==CFBooleanGetTypeID();}
static BOOL THLevel(id value,double &number){
    if(![value isKindOfClass:NSNumber.class]||THBool(value))return NO;
    number=[value doubleValue];return TLinkSettingMutation::level(number);
}
static THSettingsCandidate::Facts THFacts(NSDictionary *receipt){
    THSettingsCandidate::Facts facts;if(![receipt isKindOfClass:NSDictionary.class]||![receipt[@"schema"] isEqual:@"device_setting_mutation_candidate_v1"])return facts;
    id version=receipt[@"version"];
    if(![version isKindOfClass:NSNumber.class]||THBool(version)||![version isEqual:@1])return facts;
    for(NSString *key in @[@"attempted",@"accepted",@"readbackMatched",@"ok",@"verified",@"deviceQualified"])
        if(!THBool(receipt[key]))return facts;
    if([receipt[@"verified"] boolValue]||[receipt[@"deviceQualified"] boolValue])return facts;
    facts.attempted=[receipt[@"attempted"] boolValue];facts.accepted=[receipt[@"accepted"] boolValue];
    facts.matched=[receipt[@"readbackMatched"] boolValue]&&[receipt[@"ok"] boolValue]&&[receipt[@"status"] isEqual:@"readback_matched"];
    if((facts.accepted&&!facts.attempted)||([receipt[@"readbackMatched"] boolValue]&&!facts.accepted))return {};
    if([receipt[@"ok"] boolValue]&&!(facts.attempted&&facts.accepted&&facts.matched))return {};
    if(facts.matched&&(!THLevel(receipt[@"before"],facts.before)||!THLevel(receipt[@"observedAfter"],facts.after)))return {};
    facts.external=[receipt[@"status"] isEqual:@"precondition_failed"]||[receipt[@"status"] isEqual:@"external_change_before_attempt"];
    facts.valid=true;return facts;
}
@implementation THSettingsController
- (BOOL)foreground{
    if(!NSThread.isMainThread)return NO;
    UIWindow *window=self.viewIfLoaded.window;
    return window&&window.windowScene&&window.screen==UIScreen.mainScreen&&window.windowScene.activationState==UISceneActivationStateForegroundActive&&UIApplication.sharedApplication.applicationState==UIApplicationStateActive;
}
- (BOOL)executionAllowed{return self.validBuild&&self.callArmed&&[self foreground]&&_policy.executing(_callPlan);}
- (NSURL *)reportURL{
    NSURL *documents=[NSFileManager.defaultManager URLsForDirectory:NSDocumentDirectory inDomains:NSUserDomainMask].firstObject;
    return [[documents URLByAppendingPathComponent:@"SettingsCandidate" isDirectory:YES] URLByAppendingPathComponent:@"latest.json"];
}
- (UIButton *)button:(NSString *)title name:(NSString *)name action:(SEL)action{
    UIButton *button=[UIButton buttonWithType:UIButtonTypeSystem];[button setTitle:title forState:UIControlStateNormal];
    button.accessibilityIdentifier=[@"tlink.settingscandidate." stringByAppendingString:name];
    [button addTarget:self action:action forControlEvents:UIControlEventTouchUpInside];return button;
}
- (void)viewDidLoad{
    [super viewDidLoad];self.view.backgroundColor=UIColor.systemBackgroundColor;
    self.build=[NSDictionary dictionaryWithContentsOfURL:[NSBundle.mainBundle URLForResource:@"TestHostBuildInfo" withExtension:@"plist"]]?:@{};
    self.validBuild=[NSBundle.mainBundle.bundleIdentifier isEqual:@"com.tlinkauto.testhost.settingscandidate"]&&
        [self.build[@"bundle_identifier"] isEqual:@"com.tlinkauto.testhost.settingscandidate"]&&[self.build[@"variant"] isEqual:@"settings_candidate"]&&
        THBool(self.build[@"mutating_test_target"])&&[self.build[@"mutating_test_target"] boolValue]&&
        THBool(self.build[@"production_write_supported"])&&![self.build[@"production_write_supported"] boolValue]&&
        THBool(self.build[@"device_verified"])&&![self.build[@"device_verified"] boolValue]&&
        [self.build[@"qualification_scope"] isEqual:@"foreground_testhost_candidate_only"]&&
        THBool(self.build[@"simulator"])&&[self.build[@"simulator"] boolValue]==bool(TARGET_OS_SIMULATOR);
    UILabel *warning=[UILabel new];warning.numberOfLines=0;warning.text=@"BRIGHTNESS TEST CANDIDATE\nSeparate lab target. Changes the primary display only after confirmation. Production Root/streamd setters stay disabled. Export the latest report before starting another run.";
    self.authorization=[UISwitch new];self.authorization.accessibilityIdentifier=@"tlink.settingscandidate.authorized";
    self.authorization.enabled=self.validBuild;
    [self.authorization addTarget:self action:@selector(authorize) forControlEvents:UIControlEventValueChanged];
    UILabel *authorizationText=[UILabel new];authorizationText.numberOfLines=0;authorizationText.text=@"I am authorized to use this lab device";
    UIStackView *consent=[[UIStackView alloc] initWithArrangedSubviews:@[authorizationText,self.authorization]];consent.spacing=12;
    self.captureButton=[self button:@"1. Capture brightness snapshot" name:@"capture" action:@selector(capture)];
    self.target=[UISlider new];self.target.minimumValue=0.1;self.target.maximumValue=0.9;self.target.value=0.5;
    self.target.accessibilityIdentifier=@"tlink.settingscandidate.target";[self.target addTarget:self action:@selector(refresh) forControlEvents:UIControlEventValueChanged];
    self.targetText=[UILabel new];self.applyButton=[self button:@"2. Review one brightness change" name:@"apply" action:@selector(apply)];
    self.restoreButton=[self button:@"3. Review conditional restore" name:@"restore" action:@selector(restore)];
    UISegmentedControl *observation=[[UISegmentedControl alloc] initWithItems:@[@"Not compared",@"Declared match",@"Declared mismatch"]];observation.selectedSegmentIndex=0;
    observation.accessibilityIdentifier=@"tlink.settingscandidate.observation";[observation addTarget:self action:@selector(observed:) forControlEvents:UIControlEventValueChanged];
    UILabel *observationText=[UILabel new];observationText.numberOfLines=0;observationText.text=@"Operator declaration only: compare against OS controls/visual output separately. Opening Control Center disarms this run. A declaration does not verify a device or enable production.";
    self.closeButton=[self button:@"Close run without another write" name:@"close" action:@selector(closeRun)];
    self.exportButton=[self button:@"Export latest local report" name:@"export" action:@selector(exportReport)];
    UIButton *retry=[self button:@"Retry saving local report (no setting write)" name:@"retrySave" action:@selector(retrySave)];
    self.status=[UILabel new];self.status.numberOfLines=0;self.status.accessibilityIdentifier=@"tlink.settingscandidate.state";
    self.details=[UITextView new];self.details.editable=NO;self.details.accessibilityIdentifier=@"tlink.settingscandidate.report";
    [self.details.heightAnchor constraintEqualToConstant:220].active=YES;
    UIStackView *stack=[[UIStackView alloc] initWithArrangedSubviews:@[warning,consent,self.captureButton,self.targetText,self.target,self.applyButton,self.restoreButton,
        observationText,observation,self.closeButton,self.exportButton,retry,self.status,self.details]];stack.axis=UILayoutConstraintAxisVertical;stack.spacing=12;
    UIScrollView *scroll=[UIScrollView new];scroll.translatesAutoresizingMaskIntoConstraints=NO;stack.translatesAutoresizingMaskIntoConstraints=NO;
    [self.view addSubview:scroll];[scroll addSubview:stack];
    [NSLayoutConstraint activateConstraints:@[[scroll.topAnchor constraintEqualToAnchor:self.view.safeAreaLayoutGuide.topAnchor],
        [scroll.bottomAnchor constraintEqualToAnchor:self.view.safeAreaLayoutGuide.bottomAnchor],[scroll.leadingAnchor constraintEqualToAnchor:self.view.leadingAnchor],
        [scroll.trailingAnchor constraintEqualToAnchor:self.view.trailingAnchor],[stack.topAnchor constraintEqualToAnchor:scroll.contentLayoutGuide.topAnchor constant:16],
        [stack.bottomAnchor constraintEqualToAnchor:scroll.contentLayoutGuide.bottomAnchor constant:-16],[stack.leadingAnchor constraintEqualToAnchor:scroll.contentLayoutGuide.leadingAnchor constant:16],
        [stack.trailingAnchor constraintEqualToAnchor:scroll.contentLayoutGuide.trailingAnchor constant:-16],[stack.widthAnchor constraintEqualToAnchor:scroll.frameLayoutGuide.widthAnchor constant:-32]]];
    [self refresh];
}
- (void)activate{_policy.activate();[self refresh];}
- (void)revoke{
    _policy.revoke();self.authorization.on=NO;self.callArmed=NO;
    if(self.report){self.report[@"lifecycle_disarmed"]=@YES;[self saveReport];}[self refresh];
}
- (void)authorize{
    if([self foreground])_policy.activate();else _policy.revoke();
    _policy.authorize(self.validBuild&&self.authorization.on);self.authorization.on=_policy.authorized;[self refresh];
}
- (BOOL)readFirst:(double &)first second:(double &)second{
    if(![self foreground])return NO;
    @try{UIScreen *screen=UIScreen.mainScreen;first=screen.brightness;second=screen.brightness;return THSettingsCandidate::same(first,second);}
    @catch(NSException *exception){(void)exception;return NO;}
}
- (BOOL)saveReport{
    if(!self.report)return NO;
    self.report[@"phase"]=[NSString stringWithUTF8String:THSettingsCandidate::name(_policy.phase)];
    self.report[@"needs_manual_attention"]=@(_policy.attention||[self.report[@"intent_pending"] boolValue]);self.report[@"device_verified"]=@NO;self.report[@"qualification_complete"]=@NO;
    @try{
        NSData *data=[NSJSONSerialization dataWithJSONObject:self.report options:NSJSONWritingSortedKeys error:nil];
        NSURL *url=[self reportURL],*directory=url.URLByDeletingLastPathComponent;
        NSNumber *link=nil;[directory getResourceValue:&link forKey:NSURLIsSymbolicLinkKey error:nil];if(link.boolValue){self.saveFailed=YES;return NO;}
        link=nil;[url getResourceValue:&link forKey:NSURLIsSymbolicLinkKey error:nil];if(link.boolValue){self.saveFailed=YES;return NO;}
        if(!data||data.length>THReportLimit||!url||![NSFileManager.defaultManager createDirectoryAtURL:directory withIntermediateDirectories:YES attributes:nil error:nil]||
            ![data writeToURL:url options:NSDataWritingAtomic error:nil]){self.saveFailed=YES;return NO;}
        self.saveFailed=NO;return YES;
    }@catch(NSException *exception){(void)exception;self.saveFailed=YES;return NO;}
}
- (void)refresh{
    if(!self.isViewLoaded)return;
    self.targetText.text=[NSString stringWithFormat:@"Candidate target %.3f (safe UI range 0.1–0.9)",self.target.value];
    self.captureButton.enabled=self.validBuild&&!self.busy&&_policy.canCapture();
    self.applyButton.enabled=!self.busy&&!self.saveFailed&&_policy.prepare(false,self.target.value).epoch!=0;
    self.restoreButton.enabled=!self.busy&&!self.saveFailed&&_policy.prepare(true,0).epoch!=0;
    self.target.enabled=!self.busy&&_policy.phase==THSettingsCandidate::Phase::Captured;
    self.closeButton.enabled=!self.busy&&self.report!=nil;
    self.exportButton.enabled=!self.busy&&[NSFileManager.defaultManager fileExistsAtPath:[self reportURL].path];
    self.status.text=[NSString stringWithFormat:@"State: %s\nLab manifest: %@\nAuthorized: %@\nLocal journal: %@\nDevice verification: pending; Root/streamd not qualified",
        THSettingsCandidate::name(_policy.phase),self.validBuild?@"matched separate variant":@"INVALID — mutation disabled",_policy.authorized?@"yes":@"no",
        self.saveFailed?@"SAVE FAILED — no further mutation":self.report?@"latest report saved on explicit actions":@"not started"];
    if(self.report){NSData *data=[NSJSONSerialization dataWithJSONObject:self.report options:NSJSONWritingPrettyPrinted error:nil];
        self.details.text=data&&data.length<=THReportLimit?[[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding]:@"Report is not available for display";}
}
- (void)confirm:(NSString *)title message:(NSString *)message work:(void (^)(void))work{
    if(![self foreground]||self.presentedViewController)return;
    UIAlertController *alert=[UIAlertController alertControllerWithTitle:title message:message preferredStyle:UIAlertControllerStyleAlert];
    [alert addAction:[UIAlertAction actionWithTitle:@"Cancel" style:UIAlertActionStyleCancel handler:nil]];
    [alert addAction:[UIAlertAction actionWithTitle:@"Confirm once" style:UIAlertActionStyleDestructive handler:^(UIAlertAction *action){(void)action;work();}]];
    [self presentViewController:alert animated:YES completion:nil];
}
- (void)capture{
    if(!self.validBuild||self.busy||!_policy.canCapture())return;const uint64_t epoch=_policy.epoch;__weak THSettingsController *weakSelf=self;
    [self confirm:@"Capture a new lab run?" message:@"This only reads brightness. Starting a new run replaces latest.json; export any previous report first." work:^{
        THSettingsController *owner=weakSelf;if(!owner||owner->_policy.epoch!=epoch||![owner foreground])return;
        double a=NAN,b=NAN;if(![owner readFirst:a second:b]||!owner->_policy.capture(a,b)){[owner refresh];return;}
        owner.report=[@{@"schema":@"tlink_settings_candidate_qualification_v1",@"status":@"PARTIAL",@"scope":@"foreground_testhost_candidate_only",
            @"device_verified":@NO,@"qualification_complete":@NO,@"production_write_supported":@NO,@"root_runtime_qualified":@NO,@"streamd_runtime_qualified":@NO,
            @"build":owner.build,@"ios":[UIDevice.currentDevice.systemVersion substringToIndex:MIN((NSUInteger)32,UIDevice.currentDevice.systemVersion.length)],
            @"original":@(b),@"operator_observation":@"not_recorded",@"observation_provenance":@"operator_declaration_not_independent_verification",
            @"journal_kind":@"atomic_file_write_without_fsync_guarantee",@"intent_pending":@NO} mutableCopy];
        owner.target.value=float(std::max(0.1,std::min(0.9,b<0.5?b+0.1:b-0.1)));[owner saveReport];[owner refresh];
    }];
}
- (void)apply{[self reviewRestore:NO];}
- (void)restore{[self reviewRestore:YES];}
- (void)reviewRestore:(BOOL)restore{
    if(self.busy||self.saveFailed)return;
    const auto plan=_policy.prepare(restore,self.target.value);if(!plan.epoch)return;
    NSString *message=[NSString stringWithFormat:@"%@ from expected %.6f to %.6f on this lab device only. The current value will be checked again. No automatic rollback is promised.",restore?@"Restore conditionally":@"Change once",plan.expected,plan.value];
    __weak THSettingsController *weakSelf=self;
    [self confirm:restore?@"Confirm conditional restore":@"Confirm brightness change" message:message work:^{THSettingsController *owner=weakSelf;if(owner)[owner execute:plan];}];
}
- (void)execute:(THSettingsCandidate::Plan)plan{
    if(!self.validBuild||self.busy||self.saveFailed||![self foreground]||!_policy.valid(plan))return;
    double beforeA=NAN,beforeB=NAN;
    if(![self readFirst:beforeA second:beforeB]||!_policy.currentMatches(plan,beforeA,beforeB)){
        _policy.preserveExternal();self.authorization.on=NO;self.report[@"restoration_note"]=@"observed_change_preserved_no_retry";[self saveReport];[self refresh];return;}
    self.report[@"intent_pending"]=@YES;self.report[@"intent"]=@{@"action":plan.restore?@"restore":@"set",@"expected":@(plan.expected),@"target":@(plan.value)};
    [self.report removeObjectForKey:plan.restore?@"restore_receipt":@"mutation_receipt"];
    self.report[@"intent_epoch"]=@(plan.epoch);
    self.report[@"needs_manual_attention"]=@YES;
    if(![self saveReport]){_policy.authorize(false);self.authorization.on=NO;[self refresh];return;}
    if(![self foreground]||!_policy.begin(plan,beforeA,beforeB,true)){[self refresh];return;}
    self.busy=YES;self.callArmed=YES;_callPlan=plan;THActiveSettingsCall=self;[self refresh];
    NSDictionary *receipt=nil;__strong THSettingsController *owner=self;
    @try{try{
        auto parent=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(1),16384);TLinkNativeBudgetScope scope(parent);
        const auto stopped=[owner]{return ![owner executionAllowed];};
        NSDictionary *request=@{@"setting":@"brightness",@"action":plan.restore?@"restore":@"set",@"value":@(plan.value),@"expectedValue":@(plan.expected)};
        NSDictionary *production=TLinkRunSettingMutation(request,stopped);
        const bool denied=[production[@"status"] isEqual:@"device_qualification_pending"]&&![production[@"attempted"] boolValue]&&![production[@"accepted"] boolValue];
        self.report[@"production_denial_observed"]=@(denied);
        if(denied)receipt=THSettingsCandidateRun(request,stopped);
    }catch(...){}}@catch(NSException *exception){(void)exception;}
    @finally{self.callArmed=NO;THActiveSettingsCall=nil;self.busy=NO;}
    double afterA=NAN,afterB=NAN;[self readFirst:afterA second:afterB];
    _policy.finish(plan,THFacts(receipt),afterA,afterB);
    self.report[plan.restore?@"restore_receipt":@"mutation_receipt"]=receipt?:@{@"status":@"no_receipt_uncertain"};
    self.report[@"observer"]=@{@"source":@"separate_UIScreen_getter_not_independent_OS_verification",
        @"first":TLinkSettingMutation::level(afterA)?(id)@(afterA):[NSNull null],@"second":TLinkSettingMutation::level(afterB)?(id)@(afterB):[NSNull null]};
    self.report[@"intent_pending"]=@NO;[self saveReport];[self refresh];
}
- (void)observed:(UISegmentedControl *)control{
    if(!self.report||self.busy)return;
    self.report[@"operator_observation"]=control.selectedSegmentIndex==1?@"declared_match":control.selectedSegmentIndex==2?@"declared_mismatch":@"not_recorded";
    [self saveReport];[self refresh];
}
- (void)closeRun{
    if(self.busy||!self.report)return;__weak THSettingsController *weakSelf=self;
    [self confirm:@"Close without another setting write?" message:@"This does not restore brightness. Review the OS state manually and export the report before replacing it." work:^{
        THSettingsController *owner=weakSelf;if(!owner)return;owner->_policy.close();owner.authorization.on=NO;
        owner.report[@"closed_without_restore_write"]=@YES;[owner saveReport];[owner refresh];}];
}
- (void)retrySave{if(!self.busy){[self saveReport];[self refresh];}}
- (void)exportReport{
    if(self.busy||![self foreground]||self.presentedViewController)return;
    UIActivityViewController *share=[[UIActivityViewController alloc] initWithActivityItems:@[[self reportURL]] applicationActivities:nil];
    share.popoverPresentationController.sourceView=self.exportButton;share.popoverPresentationController.sourceRect=self.exportButton.bounds;
    [self presentViewController:share animated:YES completion:nil];
}
@end
@interface THSceneDelegate:UIResponder<UIWindowSceneDelegate>
@property(nonatomic,strong) UIWindow *window;
@end
@implementation THSceneDelegate
- (void)scene:(UIScene *)scene willConnectToSession:(UISceneSession *)session options:(UISceneConnectionOptions *)options{
    (void)session;(void)options;if(![scene isKindOfClass:UIWindowScene.class])return;
    self.window=[[UIWindow alloc] initWithWindowScene:(UIWindowScene *)scene];self.window.rootViewController=[THSettingsController new];[self.window makeKeyAndVisible];
}
- (void)sceneDidBecomeActive:(UIScene *)scene{(void)scene;[(THSettingsController *)self.window.rootViewController activate];}
- (void)sceneWillResignActive:(UIScene *)scene{(void)scene;[(THSettingsController *)self.window.rootViewController revoke];}
- (void)sceneDidDisconnect:(UIScene *)scene{(void)scene;[(THSettingsController *)self.window.rootViewController revoke];}
@end
@interface THAppDelegate:UIResponder<UIApplicationDelegate>
@end
@implementation THAppDelegate
- (BOOL)application:(UIApplication *)application didFinishLaunchingWithOptions:(NSDictionary *)options{(void)application;(void)options;return YES;}
@end
int main(int argc,char *argv[]){@autoreleasepool{return UIApplicationMain(argc,argv,nil,NSStringFromClass(THAppDelegate.class));}}
