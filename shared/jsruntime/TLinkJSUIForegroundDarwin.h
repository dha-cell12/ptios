#pragma once
#include "TLinkJSUIBatchBindings.h"
#include "TLinkJSAXProbeBindings.h"
#include "TLinkJSScreenDarwin.h"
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
