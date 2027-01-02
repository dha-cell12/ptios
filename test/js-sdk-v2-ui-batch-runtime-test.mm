#import <Foundation/Foundation.h>
// Same include order as the shipping SDK bootstrap.
#include "../shared/jsruntime/TLinkJSDeferredReadinessBindings.h"
#include "../shared/jsruntime/TLinkJSUIBatchBindings.h"
#include "../shared/jsruntime/TLinkJSUIForegroundDarwin.h"
#include <cassert>
#include <cstdio>

namespace U=TLinkJSSDK::UIReady;
namespace B=TLinkJSSDK::UIBatch;
// Controlled Foundation stand-ins for the exact scene getter path. Nothing
// here binds an actual OS scene, AXRuntime, or native injector.
static bool fixtureForeignDisplay=false,fixtureBadFrame=false,fixtureBackground=false;
static bool fixtureNoBase=false,fixtureDirect=false,fixtureWrongDirect=false,fixtureSceneDisplayOnly=false;
static id fixtureWrongScene;
static int fixturePID=123;
@interface TLinkSceneFixture : NSObject
- (NSString *)bundleIdentifier;
- (NSString *)_baseSceneIdentifier;
- (id)mainScene;
- (NSString *)display;
- (NSUInteger)unsignedInteger;
- (NSString *)identifier;
- (int)pid;
- (BOOL)isValid;
- (BOOL)isForeground;
- (BOOL)isBackgrounded;
- (NSInteger)interfaceOrientation;
- (CGRect)frame;
- (NSString *)displayConfiguration;
- (id)clientProcess;
- (id)settings;
- (double)invalidInteger;
@end
@implementation TLinkSceneFixture
- (NSString *)bundleIdentifier{return @"example.alpha";}
- (NSString *)_baseSceneIdentifier{return fixtureNoBase?nil:@"fixture-scene";}
- (id)mainScene{return fixtureDirect?(fixtureWrongDirect?fixtureWrongScene:self):nil;}
- (NSString *)display{return fixtureSceneDisplayOnly?@"main":nil;}
- (NSUInteger)unsignedInteger{return 123;}
- (NSString *)identifier{return @"fixture-scene";}
- (int)pid{return fixturePID;}
- (BOOL)isValid{return YES;}
- (BOOL)isForeground{return !fixtureBackground;}
- (BOOL)isBackgrounded{return fixtureBackground;}
- (NSInteger)interfaceOrientation{return 1;}
- (CGRect)frame{return CGRectMake(0,0,fixtureBadFrame?413:414,736);}
- (NSString *)displayConfiguration{return fixtureSceneDisplayOnly?nil:fixtureForeignDisplay?@"other":@"main";}
- (id)clientProcess{return self;}
- (id)settings{return self;}
- (double)invalidInteger{return 1;}
@end
static TLinkSceneFixture *fixtureScene;
@interface SpringBoard : NSObject
+ (id)sharedApplication;
- (id)_accessibilityFrontMostApplication;
- (int)_frontMostAppOrientation;
@end
@implementation SpringBoard
+ (id)sharedApplication{static SpringBoard *app; if(!app)app=[SpringBoard new];return app;}
- (id)_accessibilityFrontMostApplication{return fixtureScene;}
- (int)_frontMostAppOrientation{return 1;}
@end
@interface FBSceneManager : NSObject
+ (id)sharedInstance;
- (id)sceneWithIdentifier:(NSString *)identifier;
@end
@implementation FBSceneManager
+ (id)sharedInstance{static FBSceneManager *manager;if(!manager)manager=[FBSceneManager new];return manager;}
- (id)sceneWithIdentifier:(NSString *)identifier{return [identifier isEqual:@"fixture-scene"]?fixtureScene:nil;}
@end
@interface UIScreen : NSObject
+ (id)mainScreen;
- (NSString *)displayConfiguration;
@end
@implementation UIScreen
+ (id)mainScreen{static UIScreen *screen;if(!screen)screen=[UIScreen new];return screen;}
- (NSString *)displayConfiguration{return @"main";}
@end
static void sceneEvidence(){
    fixtureScene=[TLinkSceneFixture new];fixtureWrongScene=[TLinkSceneFixture new];U::Context context;context.target="example.alpha";context.pid=123;
    context.geometry={414,736,7};
    const U::Stop running=[](){return U::Code::OK;};
    bool verified=false;B::SceneStage stage=B::SceneStage::NotAttempted;B::Foreground::ScenePin first,second;
    assert(B::Foreground::observeScene("rootfull",context,running,verified,&stage,&first)==U::Code::OK&&verified&&stage==B::SceneStage::Verified);
    assert(first.valid());
    fixtureNoBase=true;fixtureDirect=true;fixtureSceneDisplayOnly=true;
    assert(B::Foreground::observeScene("rootfull",context,running,verified,&stage,&second)==U::Code::OK&&verified&&stage==B::SceneStage::Verified);
    assert(B::Foreground::sameScene(first,second));second.scene=fixtureWrongScene;assert(!B::Foreground::sameScene(first,second));
    fixtureNoBase=false;fixtureWrongDirect=true;
    assert(B::Foreground::observeScene("rootfull",context,running,verified,&stage)==U::Code::Unverified&&!verified&&stage==B::SceneStage::SceneLookup);
    fixtureDirect=false;fixtureWrongDirect=false;fixtureSceneDisplayOnly=false;
    fixturePID=124;assert(B::Foreground::observeScene("rootfull",context,running,verified,&stage)==U::Code::Unverified&&!verified&&stage==B::SceneStage::Target);fixturePID=123;
    fixtureBadFrame=true;assert(B::Foreground::observeScene("rootfull",context,running,verified,&stage)==U::Code::Unverified&&!verified&&stage==B::SceneStage::Frame);fixtureBadFrame=false;
    fixtureForeignDisplay=true;assert(B::Foreground::observeScene("rootfull",context,running,verified,&stage)==U::Code::Unverified&&!verified&&stage==B::SceneStage::Display);fixtureForeignDisplay=false;
    fixtureBackground=true;assert(B::Foreground::observeScene("rootfull",context,running,verified)==U::Code::Unverified&&!verified);fixtureBackground=false;
    assert(B::Foreground::observeScene("trollstore",context,running,verified)==U::Code::Unsupported&&!verified);
    assert(B::Foreground::observeScene("rootfull",context,[]{return U::Code::Cancelled;},verified)==U::Code::Cancelled&&!verified);
    int64_t n=0;assert(B::Foreground::sceneInteger(fixtureScene,@"unsignedInteger",n)&&n==123);
    assert(!B::Foreground::sceneInteger(fixtureScene,@"invalidInteger",n));
    assert(!B::Foreground::sceneObject(fixtureScene,@"pid"));
}
int main(){
    @autoreleasepool {
        sceneEvidence();
        // Native reader/linkage is compiled here, but a missing registration,
        // unauthorized context, or malformed target never touches AXRuntime.
        B::Request req;
        assert(B::request(@"snapshot",@"example.alpha",NSNull.null,req)&&req.bundle=="example.alpha");
        assert(B::request(@"find",@"example.beta",@{@"role":@"button",@"text":@"start",@"match":@"exact"},req));
        assert(B::request(@"at",@"example.alpha",@{@"x":@10,@"y":@20,@"space":@"ui-points"},req));
        assert(!B::request(@"at",@"example.alpha",@{@"x":@10,@"y":@20,@"space":@"touch-pixels"},req));
        assert(!B::request(@"snapshot",@"com.apple.springboard",NSNull.null,req));
        assert(!B::request(@"find",@"example.alpha",@{@"text":@"",@"extra":@YES},req));
        U::Code status=U::Code::OK;
        auto native=TLinkJSSDK::AXPublicControl::NativeSource::open({}, {}, {},status);
        assert(!native&&status!=U::Code::OK);
        const U::Owner owner{"fixture","run",1};
        assert([B::invoke(@"snapshot",@"example.alpha",NSNull.null,owner,{},[]{return U::Code::OK;})[@"code"] isEqual:@"unsupported"]);
        unsigned calls=0;
        const B::ScopeFactory refused=[&](const U::Owner &,const std::string &,const U::Stop &,B::NativeScope &){
            ++calls;return U::Code::PermissionDenied;
        };
        NSDictionary *response=B::invoke(@"snapshot",@"example.beta",NSNull.null,owner,
            B::nativeFactory(refused),[]{return U::Code::OK;});
        assert([response[@"code"] isEqual:@"permission_denied"]&&calls==1);
    }
    std::puts("Native AX common batch Foundation: target parsing, unsupported/no-scope and denied no-access PASS.");
}
