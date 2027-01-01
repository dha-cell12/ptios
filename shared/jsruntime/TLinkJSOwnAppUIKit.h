#pragma once
#import <UIKit/UIKit.h>
#include "TLinkJSOwnAppReadBindings.h"
#include <array>
#include <chrono>
#include <unistd.h>

namespace TLinkJSSDK { namespace OwnAppUIKit {
namespace R=OwnAppRead;namespace U=UIReady;namespace L=UILocalHost;
constexpr size_t MaxControls=8,MaxDepth=32;
using Consent=BOOL (^)(void);
using PublicClass=BOOL (^)(UIView *); // Explicit purpose-specific app classification; no default.
enum class ControlSource { View, Accessibility };
inline uint64_t monotonicMs(){return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(
    std::chrono::steady_clock::now().time_since_epoch()).count());}
struct ScopeLifetime {
    std::atomic<bool> revoked{false};
    NSMutableArray *__strong observers=[NSMutableArray array];
    ~ScopeLifetime(){revoked.store(true);for(id observer in observers)[NSNotificationCenter.defaultCenter removeObserver:observer];}
};
struct ViewLayout {bool visible=false;U::Rect rect;U::Role role=U::Role::Invalid;};
struct Layout {
    CGRect bounds=CGRectZero,sceneBounds=CGRectZero;
    CGFloat scale=0;UIInterfaceOrientation orientation=UIInterfaceOrientationUnknown;
    std::array<ViewLayout,MaxControls> views{};
};
inline bool same(const Layout &a,const Layout &b,size_t count){
    if(!CGRectEqualToRect(a.bounds,b.bounds)||!CGRectEqualToRect(a.sceneBounds,b.sceneBounds)||
        a.scale!=b.scale||a.orientation!=b.orientation)return false;
    for(size_t i=0;i<count;++i){
        if(a.views[i].visible!=b.views[i].visible||a.views[i].role!=b.views[i].role||
            (a.views[i].visible&&!U::sameRect(a.views[i].rect,b.views[i].rect)))return false;
    }
    return true;
}
inline U::Role approvedRole(UIView *view,PublicClass publicClass){
    if(!view||!publicClass||!publicClass(view)||[view conformsToProtocol:@protocol(UITextInput)])return U::Role::Invalid;
    if([view isKindOfClass:UIButton.class])return U::Role::Button;
    if([view isKindOfClass:UILabel.class])return U::Role::StaticText;
    return U::Role::Invalid;
}
inline bool activeControllerChain(UIViewController *owner,UIWindow *window){
    UIViewController *child=nil;
    size_t depth=0;
    for(UIViewController *node=owner;node&&depth++<MaxDepth;){
        if(node.isBeingDismissed||node.isBeingPresented||
            (node.presentedViewController&&node.presentedViewController!=child))return false;
        if(node==window.rootViewController)return true;
        UIViewController *parent=node.parentViewController?:node.presentingViewController;
        if(!parent||parent==node)return false;
        child=node;node=parent;
    }
    return false;
}
inline bool layoutForPublicView(UIView *view,UIView *root,UIWindow *window,PublicClass klass,
    const std::function<bool()> &active,ViewLayout &out,ControlSource source=ControlSource::View){
    out={};
    // Reclassify this exact native object before geometry. Only walk the
    // supplied view's bounded ancestry to prove containment; never enumerate children.
    if(!active())return false;
    const auto role=approvedRole(view,klass);
    if(role==U::Role::Invalid||!active()||view.window!=window)return false;
    bool inside=false,whole=false,hidden=false;size_t depth=0;
    for(UIView *node=view;node&&depth++<MaxDepth;node=node.superview){
        if([node conformsToProtocol:@protocol(UITextInput)])return false;
        if(node==root)inside=true;
        if(node==window){whole=true;break;}
    }
    if(!inside||!whole)return false;
    depth=0;
    for(UIView *node=view;node&&depth++<MaxDepth;node=node.superview){
        if(node.hidden||node.alpha<=0)hidden=true;
        if(!CGAffineTransformIsIdentity(node.transform))return false;
        if(node==window)break;
    }
    if(hidden)return true;
    depth=0;
    for(UIView *node=view;node&&depth++<MaxDepth;node=node.superview){
        const CGRect local=[view convertRect:view.bounds toView:node];
        if(CGRectIsNull(local)||CGRectIsEmpty(local)||CGRectIsInfinite(local)||!CGRectContainsRect(node.bounds,local))return false;
        if(node==window)break;
    }
    CGRect r=[view convertRect:view.bounds toView:window];
    const CGRect w=window.bounds;
    if(source==ControlSource::Accessibility){
        const auto canRead=[&]{
            return active()&&approvedRole(view,klass)==role&&active()&&view.window==window&&
                (view==root||[view isDescendantOfView:root]);
        };
        if(!canRead())return false;
        // Explicitly hidden descendants are outside the registered AX scope.
        // A parent exposed as an element may have custom container semantics.
        UIView *ancestor=view.superview;
        for(depth=0;ancestor&&depth++<MaxDepth;ancestor=ancestor.superview){
            if([ancestor conformsToProtocol:@protocol(UITextInput)]||!canRead())return false;
            if(ancestor.accessibilityElementsHidden)return true;
            if(!canRead()||ancestor.isAccessibilityElement)return false;
            if(ancestor==window)break;
        }
        if(ancestor!=window||!canRead())return false;
        if(!view.isAccessibilityElement)return true;
        if(!canRead())return false;
        const UIAccessibilityTraits traits=view.accessibilityTraits;
        const UIAccessibilityTraits semantic=traits & ~(UIAccessibilityTraitSelected|UIAccessibilityTraitNotEnabled);
        const UIAccessibilityTraits expected=role==U::Role::Button?UIAccessibilityTraitButton:UIAccessibilityTraitStaticText;
        // An exposed but unrecognized role makes the scope unavailable. It
        // must not disappear from a successful complete selector response.
        if(semantic!=expected||!canRead())return false;
        const CGRect screenFrame=view.accessibilityFrame;
        if(!std::isfinite(screenFrame.origin.x)||!std::isfinite(screenFrame.origin.y)||
            !std::isfinite(screenFrame.size.width)||!std::isfinite(screenFrame.size.height)||
            CGRectIsInfinite(screenFrame)||CGRectIsEmpty(screenFrame)||!canRead())return false;
        const CGRect axFrame=[window convertRect:screenFrame fromCoordinateSpace:window.screen.coordinateSpace];
        if(!CGRectContainsRect(r,axFrame))return false;
        r=axFrame;
    }
    out={true,{r.origin.x-w.origin.x,r.origin.y-w.origin.y,r.size.width,r.size.height},role};
    return U::validRect(out.rect,{w.size.width,w.size.height,1});
}
// In-process only. Invoke directly from a deliberate host UI action on main,
// with trusted bundled consumer code. On return all escaped JS methods refuse
// further access. owner and view callbacks are supplied by native app source,
// never by the JS consumer, a socket, notification payload or a settings file.
using ScopeConsumer=std::function<bool(const std::shared_ptr<L::Registry> &,const U::Owner &,const U::EndpointPtr &,
    const U::Stop &,const U::Clock &,uint64_t,const std::vector<R::DeclaredFields> &)>;
API_AVAILABLE(ios(13.0))
inline bool withPublicScope(NSString *expectedBundle,UIViewController *owner,NSArray<UIView *> *reviewed,
    bool completeRegisteredScope,Consent consent,PublicClass klass,uint64_t deadline,const ScopeConsumer &use,
    NSArray<NSDictionary *> *publicNames=nil,ControlSource source=ControlSource::View){
    if(!NSThread.isMainThread||!owner||!expectedBundle.length||!reviewed||reviewed.count>MaxControls||!consent||!klass||!use)return false;
    if(source!=ControlSource::View&&source!=ControlSource::Accessibility)return false;
    @autoreleasepool{@try{try{
        const uint64_t now=monotonicMs();if(now>=deadline||deadline-now>U::MaxDeadlineMs||!consent())return false;
        NSBundle *bundle=NSBundle.mainBundle;
        if(![bundle.bundleIdentifier isEqualToString:expectedBundle]||![bundle.bundleURL.pathExtension isEqualToString:@"app"]||
            ![[bundle objectForInfoDictionaryKey:@"CFBundlePackageType"] isEqual:@"APPL"])return false;
        UIView *root=owner.viewIfLoaded;UIWindow *window=root.window;UIWindowScene *scene=window.windowScene;
        if(!root||!window||!scene)return false;
        NSArray<UIView *> *views=[reviewed copy];const size_t count=views.count;
        if(count>MaxControls||(publicNames&&publicNames.count!=count))return false;
        for(size_t i=0;i<count;++i){
            for(size_t j=0;j<i;++j)if(views[i]==views[j])return false;
        }
        auto life=std::make_shared<ScopeLifetime>();std::weak_ptr<ScopeLifetime> weak=life;
        for(NSNotificationName name in @[UIApplicationWillResignActiveNotification,UIApplicationDidEnterBackgroundNotification,
            UIApplicationProtectedDataWillBecomeUnavailable,UISceneWillDeactivateNotification,UISceneDidEnterBackgroundNotification,
            UISceneDidDisconnectNotification,UIWindowDidResignKeyNotification]){
            id observer=[NSNotificationCenter.defaultCenter addObserverForName:name object:nil queue:nil usingBlock:^(__unused NSNotification *note){
                if(auto live=weak.lock())live->revoked.store(true,std::memory_order_release);
            }];
            if(!observer)return false;
            [life->observers addObject:observer];
        }
        const U::Stop stop=[life,consent,deadline]{
            if(!NSThread.isMainThread)return U::Code::OwnerMismatch;
            if(life->revoked.load(std::memory_order_acquire))return U::Code::Cancelled;
            if(monotonicMs()>=deadline)return U::Code::Timeout;
            return consent()?U::Code::OK:U::Code::PermissionDenied;
        };
        const std::function<bool()> active=[=]{
            return stop()==U::Code::OK&&owner.viewIfLoaded==root&&root.window==window&&window.windowScene==scene&&
                window.isKeyWindow&&!window.hidden&&window.alpha>0&&activeControllerChain(owner,window)&&
                UIApplication.sharedApplication.applicationState==UIApplicationStateActive&&UIApplication.sharedApplication.protectedDataAvailable&&
                scene.activationState==UISceneActivationStateForegroundActive&&scene.interfaceOrientation!=UIInterfaceOrientationUnknown&&window.screen==scene.screen;
        };
        auto layout=[=](Layout &out){
            if(!active())return false;
            out.bounds=window.bounds;out.sceneBounds=scene.coordinateSpace.bounds;out.scale=window.screen.scale;out.orientation=scene.interfaceOrientation;
            if(!U::validGeometry({out.bounds.size.width,out.bounds.size.height,1})||!U::validGeometry({out.sceneBounds.size.width,out.sceneBounds.size.height,1})||
                !std::isfinite(out.scale)||out.scale<=0)return false;
            for(size_t i=0;i<count;++i)if(!layoutForPublicView(views[i],root,window,klass,active,out.views[i],source))return false;
            return stop()==U::Code::OK;
        };
        Layout pinned;if(!layout(pinned))return false;
        const uint64_t nonce=L::newNativeIdentity();static const uint64_t process=L::newNativeIdentity();
        if(!nonce||!process)return false;
        U::Owner approved{"own-app",std::to_string(nonce),nonce};
        U::Context native;native.owner=approved;native.target=expectedBundle.UTF8String?:"";native.pid=getpid();native.birth=process;
        native.scene=nonce;native.sceneGeneration=native.observationGeneration=native.authorityEpoch=native.privacyEpoch=nonce;
        native.geometry={pinned.bounds.size.width,pinned.bounds.size.height,nonce};
        // In-process only: unlocked here means local protected data is available in the active app.
        // Nonces denote this object/process lifetime, not system-wide peer identities.
        native.ready=native.authorized=native.unlocked=native.foreground=native.readOnlyNoActivation=native.secureClassifier=native.ordinaryApp=U::Proof::Verified;
        auto registry=L::Registry::create(native,[=](U::Context &out){
            Layout live;if(!layout(live)||!same(live,pinned,count))return U::Code::ContextChanged;
            out=native;return U::Code::OK;
        },[]{return NSThread.isMainThread!=NO;});
        if(!registry)return false;
        struct Retire {std::shared_ptr<L::Registry> registry;~Retire(){registry->close();}} retire{registry};
        std::vector<R::DeclaredFields> declared;
        for(size_t i=0;i<count;++i){
            if(!pinned.views[i].visible)continue;
            if(!active())return false;
            UIView *view=views[i];const auto role=pinned.views[i].role;
            if(role==U::Role::Invalid||approvedRole(view,klass)!=role||!active())return false;
            U::Token token=0;
            auto code=registry->registerView([=](U::Classification &out){
                if(stop()!=U::Code::OK)return U::Code::Cancelled;
                out=approvedRole(view,klass)==role?U::Classification::Public:U::Classification::Unknown;
                return U::Code::OK;
            },[=](U::PublicRow &out){
                ViewLayout live;
                if(stop()!=U::Code::OK||!layoutForPublicView(view,root,window,klass,active,live,source)||
                    !live.visible||live.role!=role||!U::sameRect(live.rect,pinned.views[i].rect))return U::Code::ContextChanged;
                out={role,live.rect};return U::Code::OK;
            },token);
            if(code!=U::Code::OK||!token)return false;
            R::DeclaredFields fields;fields.token=token;fields.visible=U::Proof::Verified;
            // The caller may declare stable, reviewed public constants for
            // this control. No UILabel.text, accessibilityValue or arbitrary
            // attribute is accessed here. An omitted field remains unknown.
            if(publicNames){
                NSDictionary *names=publicNames[i];
                if(![names isKindOfClass:NSDictionary.class]||names.count>2)return false;
                for(id key in names){
                    if(![key isKindOfClass:NSString.class])return false;
                    if([key isEqual:@"label"]){
                        if(!R::S::textValue(names[key],fields.label.value))return false;
                        fields.label.known=true;
                        // A declared label is not evidence about the AX value.
                        // Leave a nonmatching AX text query unknown unless proved.
                        fields.value.known=source==ControlSource::View;
                    }else if([key isEqual:@"identifier"]){
                        if(!R::S::textValue(names[key],fields.identifier.value))return false;
                        fields.identifier.known=true;
                    }else return false;
                }
            }
            declared.push_back(std::move(fields));
        }
        auto endpoint=registry->endpoint(completeRegisteredScope);if(!endpoint)return false;
        U::Clock clock=monotonicMs;
        if(!use(registry,approved,endpoint,stop,clock,deadline,declared))return false;
        // Guard retains a context reference; keep the value alive until check.
        const auto finalContext=registry->context();
        U::Guard finalGuard(finalContext,endpoint,stop,clock);
        return finalGuard.check()==U::Code::OK;
    }catch(...){return false;}}@catch(__unused NSException *e){return false;}}
}
// Original public JavaScript entry point; both native and JS consumers now
// use the single scoped app provider, without duplicate UIKit traversal.
API_AVAILABLE(ios(13.0))
inline bool withPublicControls(NSString *expectedBundle,UIViewController *owner,NSArray<UIView *> *reviewed,
    bool completeRegisteredScope,Consent consent,PublicClass klass,uint64_t deadline,const R::Consumer &use,
    NSArray<NSDictionary *> *publicNames=nil,ControlSource source=ControlSource::View){
    if(!use)return false;
    return withPublicScope(expectedBundle,owner,reviewed,completeRegisteredScope,consent,klass,deadline,
        [&](const std::shared_ptr<L::Registry> &registry,const U::Owner &approved,const U::EndpointPtr &endpoint,
            const U::Stop &stop,const U::Clock &clock,uint64_t limit,const std::vector<R::DeclaredFields> &declared){
                return R::withReadAPI(registry,approved,endpoint,stop,clock,limit,use,declared);
        },publicNames,source);
}
}}
