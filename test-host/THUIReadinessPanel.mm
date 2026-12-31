#import "THUIReadinessPanel.h"
#include "../shared/jsruntime/TLinkJSUILocalHostCore.h"
#include "../shared/jsruntime/TLinkJSOwnAppUIKit.h"
#include "../shared/jsruntime/TLinkJSUIBrokerUIKit.h"
#include "../shared/jsruntime/TLinkJSUIBrokerDarwin.h"
#include <array>
#include <chrono>
#include <limits>
#include <unistd.h>
#include <uuid/uuid.h>

namespace U=TLinkJSSDK::UIReady;
namespace Local=TLinkJSSDK::UILocalHost;
namespace {
uint64_t localIdentity(){
    uuid_t bytes{};[NSUUID.UUID getUUIDBytes:bytes];
    uint64_t out=14695981039346656037ULL;
    for(unsigned char byte:bytes){out^=byte;out*=1099511628211ULL;}
    return out;
}
uint64_t processLifetimeIdentity(){
    // In-process nonce only, not an operating-system birth/identity query.
    static uint64_t token=0;static dispatch_once_t once;
    dispatch_once(&once,^{token=localIdentity();});return token;
}
uint64_t nowMs(){return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(
    std::chrono::steady_clock::now().time_since_epoch()).count());}
std::string ascii(NSString *value){const char *bytes=value.UTF8String;return bytes?std::string(bytes):std::string{};}
struct PublicLayout {
    bool visible=false;U::Rect bounds;
};
struct Layout {
    CGRect windowBounds=CGRectZero,sceneBounds=CGRectZero;
    UIInterfaceOrientation orientation=UIInterfaceOrientationUnknown;
    CGFloat scale=0;
    std::array<PublicLayout,2> publicViews{};
};
bool sameLayout(const Layout &a,const Layout &b){
    if(!CGRectEqualToRect(a.windowBounds,b.windowBounds)||!CGRectEqualToRect(a.sceneBounds,b.sceneBounds)||
        a.orientation!=b.orientation||a.scale!=b.scale)return false;
    for(size_t i=0;i<a.publicViews.size();++i)
        if(a.publicViews[i].visible!=b.publicViews[i].visible||
            (a.publicViews[i].visible&&!U::sameRect(a.publicViews[i].bounds,b.publicViews[i].bounds)))return false;
    return true;
}
// These two views are individually constructed and classified public by the
// app before this function is called. Only local numeric geometry is read.
bool publicLayout(UIView *view,UIView *panel,UIWindow *window,U::Classification declared,PublicLayout &out){
    out={};
    if(declared!=U::Classification::Public||!NSThread.isMainThread||!view||!panel||!window||view.window!=window||
        !([view isKindOfClass:UIButton.class]||[view isKindOfClass:UILabel.class]))return false;
    bool hidden=false,owned=false,reachedWindow=false;
    for(UIView *ancestor=view;ancestor;ancestor=ancestor.superview){
        if(ancestor.hidden||ancestor.alpha<=0)hidden=true;
        if(!CGAffineTransformIsIdentity(ancestor.transform))return false;
        if(ancestor==panel)owned=true;
        if(ancestor==window){reachedWindow=true;break;}
    }
    if(!owned||!reachedWindow)return false;
    if(hidden)return true; // Explicit visibility scope; no geometry read.
    // Refuse partially clipped/outside or transformed public fixtures rather
    // than claim their full rectangle is visible. Exact same own window.
    for(UIView *ancestor=view;ancestor;ancestor=ancestor.superview){
        const CGRect local=[view convertRect:view.bounds toView:ancestor];
        if(CGRectIsNull(local)||CGRectIsInfinite(local)||CGRectIsEmpty(local)||!CGRectContainsRect(ancestor.bounds,local))return false;
        if(ancestor==window)break;
    }
    const CGRect frame=[view convertRect:view.bounds toView:window];
    const CGRect viewport=window.bounds;
    const U::Rect bounds{frame.origin.x-viewport.origin.x,frame.origin.y-viewport.origin.y,frame.size.width,frame.size.height};
    if(!U::validRect(bounds,{viewport.size.width,viewport.size.height,1}))return false;
    out={true,bounds};return true;
}
struct Run {
    U::Context native;
    Layout layout;
    __weak UIWindow *window=nil;
    __weak UIWindowScene *scene=nil;
    std::shared_ptr<Local::Registry> registry;
    U::EndpointPtr endpoint;
    bool active=true;
    unsigned publicReads=0,excludedReads=0,excludedClassifications=0;
    void close(){active=false;if(registry)registry->close();}
};
struct Checks {
    bool complete=false,find=false,pointCandidate=false,present=false,tapRefused=false,staleRefused=false,
        hiddenGone=false,reappeared=false,partial=false,partialAbsenceUnknown=false,protectedNeverRead=false,noEffect=false,withinDeadline=false;
    bool embeddedReads=false,nativeBrokerReads=false;
    TLinkJSSDK::UIBroker::LocalPeerProbe localPeer=TLinkJSSDK::UIBroker::LocalPeerProbe::Unverified;
    size_t mixedRows=0,mixedExcluded=0;
    bool passed()const{return complete&&find&&pointCandidate&&present&&tapRefused&&staleRefused&&hiddenGone&&
        reappeared&&partial&&partialAbsenceUnknown&&protectedNeverRead&&noEffect&&withinDeadline&&embeddedReads&&nativeBrokerReads;}
};
}
@interface THUIReadinessPanelController:UIViewController {
    std::shared_ptr<Run> _run;
    uint64_t _generation;
    unsigned _fixtureTaps;
    BOOL _appeared,_testing;
}
@property(nonatomic,strong) UIButton *fixtureButton;
@property(nonatomic,strong) UILabel *fixtureLabel,*resultLabel;
@property(nonatomic,strong) UITextField *secureFixture;
@property(nonatomic,strong) UIView *privateFixture,*unknownFixture;
@property(nonatomic,copy) NSString *session;
@end
@implementation THUIReadinessPanelController
- (UIButton *)button:(NSString *)title action:(SEL)action{
    UIButton *button=[UIButton buttonWithType:UIButtonTypeSystem];[button setTitle:title forState:UIControlStateNormal];
    [button addTarget:self action:action forControlEvents:UIControlEventTouchUpInside];
    [button.heightAnchor constraintGreaterThanOrEqualToConstant:36].active=YES;return button;
}
- (UIStackView *)row:(NSArray<UIView *> *)items{
    UIStackView *row=[[UIStackView alloc] initWithArrangedSubviews:items];row.axis=UILayoutConstraintAxisHorizontal;
    row.distribution=UIStackViewDistributionFillEqually;row.spacing=6;return row;
}
- (void)viewDidLoad{
    [super viewDidLoad];self.view.backgroundColor=UIColor.systemBackgroundColor;
    UILabel *title=[UILabel new];title.text=@"UI readiness (own app only)";title.font=[UIFont boldSystemFontOfSize:17];
    UIButton *run=[self button:@"Run local UI checks" action:@selector(runChecks)];
    UIButton *close=[self button:@"Close" action:@selector(closePanel)];
    self.fixtureButton=[self button:@"Public button" action:@selector(fixtureTap)];
    self.fixtureLabel=[UILabel new];self.fixtureLabel.text=@"Public label";self.fixtureLabel.textAlignment=NSTextAlignmentCenter;
    self.secureFixture=[UITextField new];self.secureFixture.secureTextEntry=YES;
    self.secureFixture.placeholder=@"Secure fixture";self.secureFixture.userInteractionEnabled=NO;
    self.privateFixture=[UIView new];self.privateFixture.backgroundColor=UIColor.systemOrangeColor;
    self.unknownFixture=[UIView new];self.unknownFixture.backgroundColor=UIColor.systemGrayColor;
    UIStackView *publicRow=[self row:@[self.fixtureButton,self.fixtureLabel]];
    UIStackView *excludedRow=[self row:@[self.secureFixture,self.privateFixture,self.unknownFixture]];
    [excludedRow.heightAnchor constraintEqualToConstant:28].active=YES;
    self.resultLabel=[UILabel new];self.resultLabel.numberOfLines=0;self.resultLabel.font=[UIFont monospacedSystemFontOfSize:12 weight:UIFontWeightRegular];
    self.resultLabel.text=@"Not run. Tap Run local UI checks to authorize this in-app observation.";
    UIStackView *stack=[[UIStackView alloc] initWithArrangedSubviews:@[title,[self row:@[run,close]],publicRow,excludedRow,self.resultLabel]];
    stack.axis=UILayoutConstraintAxisVertical;stack.spacing=5;stack.translatesAutoresizingMaskIntoConstraints=NO;
    [self.view addSubview:stack];
    [NSLayoutConstraint activateConstraints:@[[stack.leadingAnchor constraintEqualToAnchor:self.view.safeAreaLayoutGuide.leadingAnchor constant:12],
        [stack.trailingAnchor constraintEqualToAnchor:self.view.safeAreaLayoutGuide.trailingAnchor constant:-12],
        [stack.topAnchor constraintEqualToAnchor:self.view.safeAreaLayoutGuide.topAnchor constant:8],
        [stack.bottomAnchor constraintLessThanOrEqualToAnchor:self.view.safeAreaLayoutGuide.bottomAnchor constant:-8]]];
    for(NSNotificationName name in @[UIApplicationWillResignActiveNotification,UIApplicationDidEnterBackgroundNotification,
        UIApplicationProtectedDataWillBecomeUnavailable,UISceneWillDeactivateNotification,UISceneDidEnterBackgroundNotification,
        UISceneDidDisconnectNotification,
        UIWindowDidResignKeyNotification]){
        [NSNotificationCenter.defaultCenter addObserver:self selector:@selector(revocation:) name:name object:nil];
    }
}
- (void)dealloc {if(_run)_run->close();[NSNotificationCenter.defaultCenter removeObserver:self];}
- (void)revokeRun {if(_run){_run->close();_run.reset();}}
- (void)revocation:(NSNotification *)notification {
    (void)notification; // Any local application/window/scene loss is fail-closed.
    if(!NSThread.isMainThread){
        __weak THUIReadinessPanelController *weakSelf=self;
        dispatch_async(dispatch_get_main_queue(),^{THUIReadinessPanelController *owner=weakSelf;
            [owner revokeRun];owner.session=nil;});
        return;
    }
    [self revokeRun];self.session=nil;
}
- (void)viewDidAppear:(BOOL)animated {[super viewDidAppear:animated];_appeared=YES;}
- (void)viewWillDisappear:(BOOL)animated {_appeared=NO;[self revokeRun];self.session=nil;[super viewWillDisappear:animated];}
- (void)viewDidLayoutSubviews {[super viewDidLayoutSubviews];if(_run)[self revokeRun];}
- (void)closePanel {[self revokeRun];self.session=nil;[self dismissViewControllerAnimated:YES completion:nil];}
- (void)fixtureTap {++_fixtureTaps;}
- (BOOL)baseProof:(UIWindow *)window scene:(UIWindowScene *)scene {
    if(!NSThread.isMainThread||!_appeared||!_testing||!self.session.length||!window||!scene)return NO;
    UIApplication *app=UIApplication.sharedApplication;
    return [NSBundle.mainBundle.bundleIdentifier isEqual:@"com.tlinkauto.testhost"]&&
        app.applicationState==UIApplicationStateActive&&app.protectedDataAvailable&&
        window==self.view.window&&window.windowScene==scene&&window.isKeyWindow&&!window.hidden&&window.alpha>0&&
        scene.activationState==UISceneActivationStateForegroundActive&&scene.interfaceOrientation!=UIInterfaceOrientationUnknown&&
        !self.view.hidden&&self.view.alpha>0&&window.screen==scene.screen;
}
- (BOOL)layout:(Layout &)out window:(UIWindow *)window scene:(UIWindowScene *)scene {
    if(![self baseProof:window scene:scene])return NO;
    out.windowBounds=window.bounds;out.sceneBounds=scene.coordinateSpace.bounds;
    out.orientation=scene.interfaceOrientation;out.scale=window.screen.scale;
    if(!std::isfinite(out.scale)||out.scale<=0||!U::validGeometry({out.windowBounds.size.width,out.windowBounds.size.height,1})||
        !U::validGeometry({out.sceneBounds.size.width,out.sceneBounds.size.height,1}))return NO;
    return publicLayout(self.fixtureButton,self.view,window,U::Classification::Public,out.publicViews[0])&&
           publicLayout(self.fixtureLabel,self.view,window,U::Classification::Public,out.publicViews[1]);
}
- (U::Code)liveRun:(const std::shared_ptr<Run> &)run context:(U::Context &)out {
    if(!NSThread.isMainThread)return U::Code::OwnerMismatch;
    if(!run||!run->active||_run!=run)return U::Code::Cancelled;
    if(run->native.owner.session!=ascii(self.session))return U::Code::OwnerMismatch;
    UIWindow *window=run->window;UIWindowScene *scene=run->scene;
    Layout actual;
    if(![self layout:actual window:window scene:scene]||!sameLayout(run->layout,actual))return U::Code::ContextChanged;
    out=run->native;return U::Code::OK;
}
- (std::shared_ptr<Run>)beginRun:(BOOL)mixed {
    [self revokeRun];
    UIWindow *window=self.view.window;UIWindowScene *scene=window.windowScene;
    Layout layout;if(![self layout:layout window:window scene:scene]||_generation==std::numeric_limits<uint64_t>::max())return {};
    auto run=std::make_shared<Run>();run->window=window;run->scene=scene;run->layout=layout;
    const uint64_t generation=++_generation,sceneToken=localIdentity(),processToken=processLifetimeIdentity();
    if(!sceneToken||!processToken)return {};
    auto &c=run->native;c.owner={ascii(self.session),ascii(NSUUID.UUID.UUIDString),generation};
    c.target=ascii(NSBundle.mainBundle.bundleIdentifier);c.pid=getpid();c.birth=processToken;c.scene=sceneToken;
    c.sceneGeneration=c.observationGeneration=c.authorityEpoch=c.privacyEpoch=generation;
    c.geometry={layout.windowBounds.size.width,layout.windowBounds.size.height,generation};
    // This proof is ONLY the consenting own-app panel's active/key/visible
    // scene and protected-data availability, never a system lock/remote claim.
    c.ready=c.authorized=c.unlocked=c.foreground=c.readOnlyNoActivation=c.secureClassifier=c.ordinaryApp=U::Proof::Verified;
    _run=run;
    __weak THUIReadinessPanelController *weakSelf=self;std::weak_ptr<Run> weakRun=run;
    run->registry=Local::Registry::create(c,[weakSelf,weakRun](U::Context &out){
        THUIReadinessPanelController *owner=weakSelf;auto current=weakRun.lock();
        return owner&&current?[owner liveRun:current context:out]:U::Code::Cancelled;
    },[]{return NSThread.isMainThread!=NO;});
    if(!run->registry){[self revokeRun];return {};}
    NSArray<UIView *> *publicViews=@[self.fixtureButton,self.fixtureLabel];
    for(size_t i=0;i<publicViews.count;++i){
        if(!layout.publicViews[i].visible)continue; // Complete scope is explicitly visible registered views.
        __weak UIView *weakView=publicViews[i];const U::Role role=i==0?U::Role::Button:U::Role::StaticText;
        U::Token token=0;
        const U::Code code=run->registry->registerView([weakRun](U::Classification &out){
            auto current=weakRun.lock();if(!current||!current->active)return U::Code::Cancelled;
            out=U::Classification::Public;return U::Code::OK;
        },[weakSelf,weakRun,weakView,role,i](U::PublicRow &out){
            THUIReadinessPanelController *owner=weakSelf;auto current=weakRun.lock();UIView *view=weakView;
            if(!owner||!current||!current->active)return U::Code::Cancelled;
            if(view!=(i==0?(UIView *)owner.fixtureButton:(UIView *)owner.fixtureLabel)||
                (i==0?![view isKindOfClass:UIButton.class]:![view isKindOfClass:UILabel.class]))return U::Code::ContextChanged;
            PublicLayout fresh;
            if(!publicLayout(view,owner.view,current->window,U::Classification::Public,fresh)||!fresh.visible||
                !U::sameRect(fresh.bounds,current->layout.publicViews[i].bounds))return U::Code::ContextChanged;
            ++current->publicReads;out={role,fresh.bounds};return U::Code::OK;
        },token);
        if(code!=U::Code::OK||!token){[self revokeRun];return {};}
    }
    if(mixed){
        // App-owned explicit registrations only. No metadata getter, shape,
        // label or traversal of these protected/unknown views.
        NSArray<UIView *> *excluded=@[self.secureFixture,self.privateFixture,self.unknownFixture];
        const U::Classification classes[]={U::Classification::Secure,U::Classification::Private,U::Classification::Unknown};
        for(size_t i=0;i<excluded.count;++i){
            __weak UIView *weakView=excluded[i];const auto classification=classes[i];U::Token token=0;
            const U::Code code=run->registry->registerView([weakRun,weakView,classification](U::Classification &out){
                auto current=weakRun.lock();if(!current||!current->active||!weakView)return U::Code::Cancelled;
                ++current->excludedClassifications;out=classification;return U::Code::OK;
            },[weakRun](U::PublicRow &){
                auto current=weakRun.lock();if(current)++current->excludedReads;
                return U::Code::Unverified; // Must never be reached.
            },token);
            if(code!=U::Code::OK||!token){[self revokeRun];return {};}
        }
    }
    run->endpoint=run->registry->endpoint(true);if(!run->endpoint){[self revokeRun];return {};}
    return run;
}
- (void)performChecks:(Checks &)out {
    const uint64_t start=nowMs();
    if(start>std::numeric_limits<uint64_t>::max()-U::MaxDeadlineMs)return;
    const uint64_t deadline=start+U::MaxDeadlineMs;
    const unsigned taps=_fixtureTaps;self.fixtureButton.hidden=NO;[self.view layoutIfNeeded];
    const U::Selector button{U::Role::Button,false,{}},missing{U::Role::Image,false,{}};
    const auto stopFor=[deadline](const std::shared_ptr<Run> &run)->U::Stop{
        std::weak_ptr<Run> weak=run;return [weak,deadline]{
            auto live=weak.lock();if(!live||!live->active)return U::Code::Cancelled;
            return nowMs()>=deadline?U::Code::Timeout:U::Code::OK;
        };
    };
    const U::Clock clock=nowMs;
    const auto capture=[&](const std::shared_ptr<Run> &run){
        return U::capture(run->registry->context(),run->endpoint,stopFor(run),clock);
    };
    auto first=[self beginRun:NO];if(!first)return;
    auto firstResult=capture(first);auto snapshot=firstResult.snapshot;
    if(firstResult.code!=U::Code::OK||!snapshot)return;
    out.complete=snapshot->complete()&&snapshot->rows().size()==2;
    auto context=first->registry->context();auto found=U::find(snapshot,context,first->endpoint,button,stopFor(first),clock);
    out.find=found.code==U::Code::OK&&found.state==U::MatchState::Candidate&&found.indexes.size()==1;
    if(out.find){
        const auto rect=snapshot->rows()[found.indexes[0]].rect;const U::Point point{rect.x+rect.width/2,rect.y+rect.height/2};
        const auto at=U::at(snapshot,context,first->endpoint,point,stopFor(first),clock);
        out.pointCandidate=at.code==U::Code::OK&&at.state==U::MatchState::Candidate&&at.indexes==found.indexes;
        const auto tap=U::proveTap(snapshot,context,first->endpoint,point,U::HitVerifier{},U::InputVerifier{},U::Stop{},stopFor(first),clock);
        out.tapRefused=tap.code==U::Code::Unsupported&&!tap.admitted&&!tap.dispatched;
    }
    out.present=U::waitElement(snapshot,context,first->endpoint,button,false,stopFor(first),clock).satisfied;
    [self revokeRun];self.fixtureButton.hidden=YES;[self.view setNeedsLayout];[self.view layoutIfNeeded];
    const auto stale=U::find(snapshot,context,first->endpoint,button,stopFor(first),clock);
    out.staleRefused=stale.code!=U::Code::OK&&stale.indexes.empty();
    auto hidden=[self beginRun:NO];if(!hidden)return;
    auto hiddenResult=capture(hidden);if(hiddenResult.code!=U::Code::OK||!hiddenResult.snapshot)return;
    const auto gone=U::waitElement(hiddenResult.snapshot,hidden->registry->context(),hidden->endpoint,button,true,stopFor(hidden),clock);
    out.hiddenGone=self.fixtureButton.hidden&&hiddenResult.snapshot->complete()&&hiddenResult.snapshot->rows().size()==1&&
        gone.code==U::Code::OK&&gone.satisfied&&gone.state==U::WaitState::AbsentInCompletePublicScope;
    [self revokeRun];self.fixtureButton.hidden=NO;[self.view setNeedsLayout];[self.view layoutIfNeeded];
    auto shown=[self beginRun:NO];if(!shown)return;
    auto shownResult=capture(shown);if(shownResult.code!=U::Code::OK||!shownResult.snapshot)return;
    out.reappeared=!self.fixtureButton.hidden&&shownResult.snapshot->complete()&&shownResult.snapshot->rows().size()==2&&
        U::waitElement(shownResult.snapshot,shown->registry->context(),shown->endpoint,button,false,stopFor(shown),clock).satisfied;
    [self revokeRun];auto mixed=[self beginRun:YES];if(!mixed)return;
    auto mixedResult=capture(mixed);if(mixedResult.code!=U::Code::OK||!mixedResult.snapshot)return;
    out.mixedRows=mixedResult.snapshot->rows().size();out.mixedExcluded=mixedResult.snapshot->excluded();
    out.partial=!mixedResult.snapshot->complete()&&out.mixedRows==2&&out.mixedExcluded==3;
    const auto unknown=U::waitElement(mixedResult.snapshot,mixed->registry->context(),mixed->endpoint,missing,true,stopFor(mixed),clock);
    out.partialAbsenceUnknown=unknown.code==U::Code::OK&&!unknown.satisfied&&unknown.state==U::WaitState::Unknown;
    out.protectedNeverRead=mixed->excludedClassifications==3&&mixed->excludedReads==0&&mixed->publicReads==2;
    [self revokeRun];
    // Real app embedder entry point. Only these two locally created public
    // controls participate. The mixed/secure fixtures above are not inputs.
    __weak THUIReadinessPanelController *weakPanel=self;
    out.embeddedReads=TLinkJSSDK::OwnAppUIKit::withPublicControls(@"com.tlinkauto.testhost",self,
        @[self.fixtureButton,self.fixtureLabel],true,^BOOL{
            THUIReadinessPanelController *panel=weakPanel;
            return panel&&panel->_testing&&panel->_appeared&&panel.session.length!=0;
        },^BOOL(UIView *view){
            THUIReadinessPanelController *panel=weakPanel;
            return panel&&(view==panel.fixtureButton||view==panel.fixtureLabel);
        },deadline,[](JSContext *js,JSValue *api){
            // Fixed bundled consumer; no script text from input, file, or network.
            JSValue *probe=[js evaluateScript:@"(function(a){var s=a.ui.snapshot(),f=a.ui.find('button');"
                "if(!s.ok||s.value.rows.length!==2||!s.value.complete||!f.ok||f.value.state!=='candidate')return false;"
                "var b=f.value.rows[0].bounds,p=a.ui.at(b.x+b.width/2,b.y+b.height/2),e=a.observe.element('button'),g=a.observe.elementGone('image');"
                "var named=a.ui.find({text:'PUBLIC BUTTON',match:'exact'}),id=a.observe.element({identifier:'public-button',match:'exact'}),"
                "absent=a.observe.elementGone({text:'not-present',match:'exact'});"
                "return p.ok&&p.value.state==='candidate'&&p.value.hitVerified===false&&e.ok&&e.value.satisfied&&g.ok&&g.value.satisfied&&"
                "g.value.state==='absent_in_complete_registered_scope'&&named.ok&&named.value.state==='present'&&named.value.complete&&"
                "named.value.candidate.role==='button'&&id.ok&&id.value.satisfied&&absent.ok&&absent.value.satisfied&&"
                "s.value.deviceQualified===false&&typeof a.ui.tap==='undefined';})"];
            return !js.exception&&[[probe callWithArguments:@[api]] toBool]&&!js.exception;
        },@[@{@"label":@"Public button",@"identifier":@"public-button"},@{@"label":@"Public label",@"identifier":@"public-label"}]);
    // The native app-side broker responder uses the same public declaration
    // and classifier as the JS consumer; no extra IPC listener in TestHost.
    namespace B=TLinkJSSDK::UIBroker;
    B::Request request;request.nonce=1;request.op=B::Op::Find;
    request.selector.role=U::Role::Button;request.selector.identifier="public-button";request.selector.mode=B::S::Mode::Exact;
    const auto broker=B::respondPublicControls(@"com.tlinkauto.testhost",self,
        @[self.fixtureButton,self.fixtureLabel],true,^BOOL{
            THUIReadinessPanelController *panel=weakPanel;return panel&&panel->_testing&&panel->_appeared&&panel.session.length!=0;
        },^BOOL(UIView *view){
            THUIReadinessPanelController *panel=weakPanel;return panel&&(view==panel.fixtureButton||view==panel.fixtureLabel);
        },deadline,request,@[@{@"label":@"Public button",@"identifier":@"public-button"},@{@"label":@"Public label",@"identifier":@"public-label"}]);
    out.nativeBrokerReads=broker.code==U::Code::OK&&broker.state==B::State::Present&&broker.complete&&
        broker.rows.size()==1&&broker.rows[0].role==U::Role::Button;
    out.localPeer=B::probeLocalPeerToken(); // Same-process kernel observation only, not a listener or grant.
    out.noEffect=_fixtureTaps==taps;out.withinDeadline=nowMs()<deadline;
}
- (void)runChecks {
    if(!NSThread.isMainThread||_testing)return;
    [self revokeRun];_testing=YES;self.session=NSUUID.UUID.UUIDString;Checks result;
    @try{try{[self performChecks:result];}catch(...){}}
    @catch(__unused NSException *exception){}
    @finally{[self revokeRun];self.session=nil;_testing=NO;self.fixtureButton.hidden=NO;[self.view setNeedsLayout];}
    self.resultLabel.text=[NSString stringWithFormat:
        @"%@ (local only)\ncomplete=%d find=%d point_candidate=%d present=%d\nhide_gone=%d reappear=%d stale_refused=%d\npartial=%d absence_unknown=%d protected_no_read=%d\ntap_refused=%d no_effect=%d within_deadline=%d embedded_js_reads=%d native_broker_reads=%d\nlocal_peer_token=%@ deviceQualified=false\nLocal active scene + protected data only; no system lock claim.",
        result.passed()?@"PASS":@"NOT QUALIFIED",result.complete,result.find,result.pointCandidate,result.present,
        result.hiddenGone,result.reappeared,result.staleRefused,result.partial,result.partialAbsenceUnknown,result.protectedNeverRead,
        result.tapRefused,result.noEffect,result.withinDeadline,result.embeddedReads,result.nativeBrokerReads,
        result.localPeer==TLinkJSSDK::UIBroker::LocalPeerProbe::Verified?@"verified":
        result.localPeer==TLinkJSSDK::UIBroker::LocalPeerProbe::Unsupported?@"unsupported":@"unverified"];
}
@end

UIViewController *THCreateUIReadinessPanel(void){
    THUIReadinessPanelController *panel=[THUIReadinessPanelController new];
    panel.modalPresentationStyle=UIModalPresentationFullScreen;return panel;
}
