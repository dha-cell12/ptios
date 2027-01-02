#pragma once
#include "TLinkJSUIBatchBindings.h"
#include "TLinkJSAXProbeBindings.h"
#include "TLinkJSScreenDarwin.h"
#include "TLinkJSCoordinateBasisDarwin.h"
#include "TLinkJSTouchNative.h"
#import <notify.h>
#include <atomic>

namespace TLinkJSSDK { namespace UIBatch { namespace Foreground {
// This is a foreground-process observation, not an invented scene mapping.
// The scope cannot authorize an effect; UI tap needs a separate verified
// scene/input mapper, which is not currently registered on either platform.
inline bool screenUnlocked(){
    for(const char *name:{"com.apple.springboard.lockstate","com.apple.springboard.hasBlankedScreen"}){
        int token=0;if(notify_register_check(name,&token)!=NOTIFY_STATUS_OK)return false;
        uint64_t state=1;const auto status=notify_get_state(token,&state);notify_cancel(token);
        if(status!=NOTIFY_STATUS_OK||state)return false;
    }
    return true;
}
inline U::Code convert(App::Code code){
    switch(code){
        case App::Code::OK:return U::Code::OK;
        case App::Code::Cancelled:return U::Code::Cancelled;
        case App::Code::Timeout:return U::Code::Timeout;
        case App::Code::OutputLimit:return U::Code::OutputLimit;
        case App::Code::ContextChanged:return U::Code::ContextChanged;
        case App::Code::OwnerMismatch:return U::Code::OwnerMismatch;
        case App::Code::PermissionDenied:case App::Code::LicenseRequired:return U::Code::PermissionDenied;
        case App::Code::Unsupported:return U::Code::Unsupported;
        default:return U::Code::BackendUnavailable;
    }
}
inline App::Code appStop(const U::Stop &stop){
    if(!stop)return App::Code::Cancelled;
    switch(stop()){
        case U::Code::OK:return App::Code::OK;
        case U::Code::Cancelled:return App::Code::Cancelled;
        case U::Code::Timeout:return App::Code::Timeout;
        case U::Code::OutputLimit:return App::Code::OutputLimit;
        case U::Code::PermissionDenied:return App::Code::PermissionDenied;
        default:return App::Code::ContextChanged;
    }
}
inline uint64_t nextIdentity(){
    static std::atomic<uint64_t> next{0};
    auto prior=next.load(std::memory_order_relaxed);
    while(prior<9007199254740991ULL){
        if(next.compare_exchange_weak(prior,prior+1,std::memory_order_relaxed))return prior+1;
    }return 0;
}
// The actual local injector's registration specifies fixed UIKit render
// pixels. Observe its raster without acquiring a lease or emitting input.
// UIKit independently supplies forward/reverse coordinate-space probes.
inline U::Code observeRaster(const std::string &platform,const U::Context &context,const U::Stop &stop,RasterObservation &out){
    out={};
    if(!stop)return U::Code::Cancelled;
    auto code=stop();if(code!=U::Code::OK)return code;
    const auto endpoint=T::nativeEndpointSnapshot();
    if(!endpoint.generation||endpoint.rasterBasis!=T::RasterBasis::FixedUIKitRenderPixels||
        !endpoint.geometry||!endpoint.authorize||
        !((platform=="rootfull"&&endpoint.platform==T::NativePlatform::Rootfull)||
          (platform=="trollstore"&&endpoint.platform==T::NativePlatform::TrollStore)))return U::Code::Unsupported;
    // Absence of input entitlement does not turn a read-only AX hit into
    // an error and never results in a touch lease.
    if(endpoint.authorize()!=T::Code::OK)return U::Code::Unsupported;
    double width=0,height=0;
    if(!endpoint.geometry(width,height))return U::Code::Unverified;
    const auto before=TLinkGeometryObserve();
    code=stop();if(code!=U::Code::OK)return code;
    if(!before.sample.valid||before.generation!=context.geometry.generation)return U::Code::ContextChanged;
    namespace CB=CoordinateBasis;
    if(!CB::coordinateBasisSupported())return U::Code::Unsupported;
    __block CB::Basis basis;__block bool observed=false;
    const dispatch_block_t read=^{
        @try{try{
            if(TLinkNativeStopped())return;
            Class<TLinkBasisScreen> factory=(Class<TLinkBasisScreen>)NSClassFromString(@"UIScreen");
            id<TLinkBasisScreen> screen=[factory mainScreen];
            id<TLinkBasisSpace> ui=[screen coordinateSpace],fixed=[screen fixedCoordinateSpace];
            CB::Sample first,second;
            if(!CB::readSample(ui,fixed,first)||TLinkNativeStopped())return;
            if([factory mainScreen]!=screen||[screen coordinateSpace]!=ui||[screen fixedCoordinateSpace]!=fixed||
                !CB::readSample(ui,fixed,second)||TLinkNativeStopped())return;
            if([factory mainScreen]!=screen||[screen coordinateSpace]!=ui||[screen fixedCoordinateSpace]!=fixed)return;
            observed=CB::coherent(first,second,basis);
        }catch(...){observed=false;}}
        @catch(__unused NSException *e){observed=false;}
    };
    if([NSThread isMainThread])read();else TLinkNativeDispatchSync(dispatch_get_main_queue(),read);
    code=stop();if(code!=U::Code::OK)return code;
    if(!observed)return U::Code::Unverified;
    const auto after=TLinkGeometryObserve();
    code=stop();if(code!=U::Code::OK)return code;
    if(!after.sample.valid||before.generation!=after.generation||!TLinkScreenGeometry::equal(before.sample,after.sample))
        return U::Code::ContextChanged;
    const auto last=T::nativeEndpointSnapshot();double currentWidth=0,currentHeight=0;
    if(last.generation!=endpoint.generation||last.rasterBasis!=endpoint.rasterBasis)return U::Code::ContextChanged;
    if(endpoint.authorize()!=T::Code::OK)return U::Code::Unsupported;
    if(!endpoint.geometry(currentWidth,currentHeight)||currentWidth!=width||currentHeight!=height||
        T::nativeEndpointSnapshot().generation!=endpoint.generation)return U::Code::ContextChanged;
    code=stop();if(code!=U::Code::OK)return code;
    if(basis.fixed.width!=after.sample.fixed.width||basis.fixed.height!=after.sample.fixed.height||
        basis.ui.width!=after.sample.ui.width||basis.ui.height!=after.sample.ui.height)return U::Code::Unverified;
    RasterObservation evidence; evidence.basis=basis;evidence.scale=after.sample.scale;
    evidence.width=width;evidence.height=height;evidence.displayGeneration=after.generation;
    evidence.driverGeneration=endpoint.generation;evidence.sourceVerified=true;
    if(!validRaster(evidence,context))return U::Code::Unverified;
    out=evidence;return U::Code::OK;
}
// Root may observe an existing frontmost app's actual FBScene. Never
// create/activate a scene, iterate unrelated apps, or invent a scene ID.
// Runtime type encodings are checked before calling any private getter.
inline id sceneObject(id target,NSString *key,id argument=nil){
    if(!target||TLinkNativeStopped())return nil;
    const SEL sel=NSSelectorFromString(key);
    NSMethodSignature *sig=[target methodSignatureForSelector:sel];
    if(!sig||sig.numberOfArguments!=(argument?3:2)||sig.methodReturnType[0]!='@')return nil;
    if(argument){const char *type=[sig getArgumentTypeAtIndex:2];if(!type||type[0]!='@')return nil;}
    NSInvocation *call=[NSInvocation invocationWithMethodSignature:sig];
    call.target=target;call.selector=sel;
    if(argument){__unsafe_unretained id arg=argument;[call setArgument:&arg atIndex:2];}
    [call invoke];__unsafe_unretained id result=nil;[call getReturnValue:&result];return result;
}
inline bool sceneInteger(id target,NSString *key,int64_t &out){
    if(!target||TLinkNativeStopped())return false;
    const SEL sel=NSSelectorFromString(key);NSMethodSignature *sig=[target methodSignatureForSelector:sel];
    if(!sig||sig.numberOfArguments!=2)return false;
    const char type=sig.methodReturnType[0];
    if(type!='i'&&type!='q'&&type!='B'&&type!='c')return false;
    NSInvocation *call=[NSInvocation invocationWithMethodSignature:sig];call.target=target;call.selector=sel;[call invoke];
    if(type=='i'&&sig.methodReturnLength==sizeof(int)){int value=0;[call getReturnValue:&value];out=value;return true;}
    if(type=='q'&&sig.methodReturnLength==sizeof(int64_t)){int64_t value=0;[call getReturnValue:&value];out=value;return true;}
    if((type=='B'||type=='c')&&sig.methodReturnLength==1){unsigned char value=0;[call getReturnValue:&value];if(value>1)return false;out=value;return true;}
    return false;
}
inline bool sceneFrame(id target,CGRect &out){
    if(!target||TLinkNativeStopped())return false;
    const SEL sel=NSSelectorFromString(@"frame");NSMethodSignature *sig=[target methodSignatureForSelector:sel];
    if(!sig||sig.numberOfArguments!=2||sig.methodReturnLength!=sizeof(CGRect)||std::strcmp(sig.methodReturnType,@encode(CGRect)))return false;
    NSInvocation *call=[NSInvocation invocationWithMethodSignature:sig];call.target=target;call.selector=sel;[call invoke];[call getReturnValue:&out];return true;
}
inline U::Code observeScene(const std::string &platform,const U::Context &context,const U::Stop &stop,bool &out){
    out=false;if(platform!="rootfull")return U::Code::Unsupported;
    if(!stop)return U::Code::Cancelled;
    auto code=stop();if(code!=U::Code::OK)return code;
    __block bool observed=false;
    const dispatch_block_t read=^{
        @try{try{
            if(TLinkNativeStopped())return;
            id springboard=sceneObject(NSClassFromString(@"SpringBoard"),@"sharedApplication");
            id manager=sceneObject(NSClassFromString(@"FBSceneManager"),@"sharedInstance");
            id screen=sceneObject(NSClassFromString(@"UIScreen"),@"mainScreen");
            id mainDisplay=sceneObject(screen,@"displayConfiguration");
            if(!springboard||!manager||!mainDisplay)return;
            NSString *bundle=[NSString stringWithUTF8String:context.target.c_str()];
            id pinnedApp=nil,pinnedScene=nil;NSString *pinnedIdentifier=nil;int64_t pinnedOrientation=0;
            for(unsigned attempt=0;attempt<2;++attempt){
                if(TLinkNativeStopped())return;
                id app=sceneObject(springboard,@"_accessibilityFrontMostApplication");
                int64_t appPid=0;
                if(![sceneObject(app,@"bundleIdentifier") isEqual:bundle]||!sceneInteger(app,@"pid",appPid)||appPid!=context.pid)return;
                // On recent OS versions the base identifier is resolved by
                // FrontBoard's existing manager; no scene creation or fallback.
                id identifier=sceneObject(app,@"_baseSceneIdentifier");
                if(![identifier isKindOfClass:NSString.class]||![identifier length]||[identifier length]>512)return;
                id scene=sceneObject(manager,@"sceneWithIdentifier:",identifier);
                int64_t valid=0,pid=0,foreground=0,background=1,orientation=0,frontOrientation=0;
                if(!scene||![sceneObject(scene,@"identifier") isEqual:identifier]||!sceneInteger(scene,@"isValid",valid)||valid!=1||
                    !sceneInteger(sceneObject(scene,@"clientProcess"),@"pid",pid)||pid!=context.pid)return;
                id settings=sceneObject(scene,@"settings");
                if(!sceneInteger(settings,@"isForeground",foreground)||foreground!=1||
                    !sceneInteger(settings,@"isBackgrounded",background)||background!=0||
                    !sceneInteger(settings,@"interfaceOrientation",orientation)||orientation<1||orientation>4||
                    !sceneInteger(springboard,@"_frontMostAppOrientation",frontOrientation)||frontOrientation!=orientation)return;
                id display=sceneObject(settings,@"displayConfiguration");CGRect frame=CGRectZero;
                if(!display||![display isEqual:mainDisplay]||!sceneFrame(settings,frame)||
                    frame.origin.x!=0||frame.origin.y!=0||frame.size.width!=context.geometry.width||frame.size.height!=context.geometry.height)return;
                if(!attempt){pinnedApp=app;pinnedScene=scene;pinnedIdentifier=[identifier copy];pinnedOrientation=orientation;}
                else if(pinnedApp!=app||pinnedScene!=scene||![pinnedIdentifier isEqual:identifier]||pinnedOrientation!=orientation)return;
            }
            observed=!TLinkNativeStopped();
        }catch(...){observed=false;}}
        @catch(__unused NSException *e){observed=false;}
    };
    if([NSThread isMainThread])read();else TLinkNativeDispatchSync(dispatch_get_main_queue(),read);
    code=stop();if(code!=U::Code::OK)return code;
    out=observed;return observed?U::Code::OK:U::Code::Unverified;
}
inline U::Code open(const std::string &platform,const U::Owner &owner,const std::string &bundle,
    const U::Stop &stop,NativeScope &out){
    if(!U::validOwner(owner)||!target(bundle)||!stop)return U::Code::InvalidArgument;
    @try{try{
        if(!screenUnlocked())return U::Code::PermissionDenied;
        if(!AXPublicControl::NativeSource::policyAvailable())return U::Code::Unsupported;
        const std::string run=platform=="trollstore"?owner.session+":"+owner.run:owner.run;
        const auto appEndpoint=App::endpointSnapshot();const auto deviceEndpoint=Device::endpointSnapshot();
        const auto apps=App::nativeProvider(platform,"native",run);
        const auto device=Device::nativeProvider(platform,"native");
        if(!apps||!device)return U::Code::Unsupported;
        const App::Stop appPoll=[stop]{return appStop(stop);};
        auto front=apps->frontmost(appPoll);if(front.code!=App::Code::OK)return convert(front.code);
        if(!front.foreground.sample.observed||front.foreground.sample.bundleId!=bundle)return U::Code::ContextChanged;
        const auto state=apps->state(bundle,appPoll);if(state.code!=App::Code::OK)return convert(state.code);
        if(!state.state.runningObserved||state.state.bundleId!=bundle||state.state.pid<=0)return U::Code::ContextChanged;
        AXProbe::Identity birth;
        if(!AXProbe::birth(pid_t(state.state.pid),birth))return U::Code::ContextChanged;
        const auto confirm=apps->frontmost(appPoll);
        if(confirm.code!=App::Code::OK)return convert(confirm.code);
        if(!App::equalFrontmost(front.foreground.sample,confirm.foreground.sample))return U::Code::ContextChanged;
        const auto screen=device->geometry(appPoll);
        if(screen.code!=App::Code::OK)return convert(screen.code);
        if(!screen.screen.geometryGeneration||!Device::validScreen(screen.screen))return U::Code::Unverified;
        const uint64_t identity=nextIdentity();if(!identity)return U::Code::BackendUnavailable;
        U::Context fixed;fixed.owner=owner;fixed.target=bundle;fixed.pid=birth.pid;
        // Encode the actual process birth stamp without truncation. It is
        // independently compared using seconds+microseconds on each rejoin.
        if(birth.seconds>int64_t(UINT64_MAX/1000000)||birth.microseconds<0)return U::Code::Unverified;
        fixed.birth=uint64_t(birth.seconds)*1000000+uint64_t(birth.microseconds);
        fixed.scope=U::Scope::ForegroundProcess;fixed.provider=identity;fixed.observationGeneration=identity;
        // Local observation-lifetime epochs, never claims of an OS scene identity.
        fixed.authorityEpoch=identity;fixed.privacyEpoch=identity;
        fixed.geometry={screen.screen.ui.width,screen.screen.ui.height,screen.screen.geometryGeneration};
        fixed.ready=fixed.authorized=fixed.unlocked=fixed.foreground=fixed.readOnlyNoActivation=
            fixed.secureClassifier=fixed.ordinaryApp=U::Proof::Verified;
        if(U::readiness(fixed)!=U::Code::OK)return U::Code::Unverified;
        NativeScope scope;scope.context=fixed;
        scope.raster=[platform,fixed,stop](RasterObservation &observed){return observeRaster(platform,fixed,stop,observed);};
        scope.sceneObservation=[platform,fixed,stop](bool &observed){return observeScene(platform,fixed,stop,observed);};
        scope.live=[fixed,birth,appEndpoint,deviceEndpoint,stop](U::Context &now){
            auto code=stop();if(code!=U::Code::OK)return code;
            const bool unlocked=screenUnlocked();
            code=stop();if(code!=U::Code::OK)return code;
            if(!unlocked)return U::Code::PermissionDenied;
            AXProbe::Identity current;
            const bool sameBirth=AXProbe::birth(pid_t(birth.pid),current)&&AXProbe::equal(birth,current);
            code=stop();if(code!=U::Code::OK)return code;
            if(!sameBirth)return U::Code::ContextChanged;
            NSDictionary *front=TLinkAXCopyFrontmostContext();
            code=stop();if(code!=U::Code::OK)return code;
            if(!TLinkAXResultSucceeded(front)||![front[@"bundle_id"] isEqual:[NSString stringWithUTF8String:fixed.target.c_str()]]||
                [front[@"pid"] intValue]!=fixed.pid)return U::Code::ContextChanged;
            // Rejoin the same registered app/device endpoints and original
            // display generation. No inferred relationship to touch pixels.
            if(App::endpointSnapshot()!=appEndpoint||Device::endpointSnapshot()!=deviceEndpoint)return U::Code::ContextChanged;
            const auto display=TLinkGeometryObserve();
            code=stop();if(code!=U::Code::OK)return code;
            if(display.generation!=fixed.geometry.generation||!display.sample.valid||
                display.sample.ui.width!=fixed.geometry.width||display.sample.ui.height!=fixed.geometry.height)
                return U::Code::ContextChanged;
            code=stop();if(code==U::Code::OK)now=fixed;return code;
        };
        U::Context checked;const auto code=scope.live(checked);if(code!=U::Code::OK)return code;
        out=std::move(scope);return U::Code::OK;
    }catch(...){return U::Code::BackendUnavailable;}}
    @catch(__unused NSException *e){return U::Code::BackendUnavailable;}
}
inline void install(const std::string &platform,const std::function<U::Code(Operation)> &authority){
    Registered registration;registration.platform=platform;
    registration.liveAuthority=[authority](Operation op){
        if(!operation(op)||op==Operation::UITap||!authority)return U::Code::Unsupported;
        return authority(op);
    };
    registration.available=[live=registration.liveAuthority](Operation op){
        const auto code=live(op);if(code!=U::Code::OK)return code;
        return AXPublicControl::NativeSource::policyAvailable()?U::Code::OK:U::Code::Unsupported;
    };
    registration.authorize=[platform](const U::Owner &owner,const std::string &bundle,const U::Stop &stop,NativeScope &scope){
        return open(platform,owner,bundle,stop,scope);};
    installNativeScope(std::move(registration));
}
}}}
