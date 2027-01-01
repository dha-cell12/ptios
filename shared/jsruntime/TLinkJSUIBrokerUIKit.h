#pragma once
#include "TLinkJSOwnAppUIKit.h"
#include "TLinkJSUIBrokerApp.h"
#include "TLinkJSUIBrokerIO.h"

namespace TLinkJSSDK { namespace UIBroker {
// Worker-side handler for an already authenticated connection. Native app
// code supplies a read-only, owned callback (typically respondPublicControls)
// that checks its active scene and consent and clips its own local deadline.
// Stop runs only on the worker. The continuous clock must be thread-safe.
inline Handle mainThreadHandler(uint64_t deadline,const U::Stop &workerStop,const U::Clock &continuousClock,const Handle &nativeRead){
    if(!workerStop||!continuousClock||!nativeRead)return {};
    return [deadline,workerStop,continuousClock,nativeRead](const Request &request){
        if(NSThread.isMainThread)return error(request,U::Code::OwnerMismatch);
        Post post=[](const std::function<void()> &work){
            const std::function<void()> owned=work;
            dispatch_async(dispatch_get_main_queue(),^{if(NSThread.isMainThread)owned();});return true;
        };

        Handle guarded=[nativeRead](const Request &r){
            @try{return nativeRead(r);}@catch(__unused NSException *e){return error(r,U::Code::BackendUnavailable);}
        };
        return handoff(request,deadline,workerStop,continuousClock,post,guarded);
    };
}
// App-owned main-thread entry for a native broker request. The host supplies
// explicit local consent, exact views/scene and stable reviewed names; the
// request controls only a bounded typed read. This method is not a listener.
// A cross-process caller must still authenticate the peer, rejoin its run
// approval and schedule this method on main without blocking that run loop.
API_AVAILABLE(ios(13.0))
inline Reply respondPublicControls(NSString *expectedBundle,UIViewController *owner,NSArray<UIView *> *reviewed,
    bool completeRegisteredScope,OwnAppUIKit::Consent consent,OwnAppUIKit::PublicClass klass,uint64_t localDeadline,
    const Request &request,NSArray<NSDictionary *> *publicNames=nil,
    OwnAppUIKit::ControlSource source=OwnAppUIKit::ControlSource::View){
    Reply pending=error(request,U::Code::PermissionDenied);
    @autoreleasepool{@try{try{
        if(!NSThread.isMainThread)return error(request,U::Code::OwnerMismatch);
        const bool ok=OwnAppUIKit::withPublicScope(expectedBundle,owner,reviewed,completeRegisteredScope,consent,klass,localDeadline,
            [&](const std::shared_ptr<UILocalHost::Registry> &registry,const U::Owner &approved,const U::EndpointPtr &endpoint,
                const U::Stop &stop,const U::Clock &clock,uint64_t limit,const std::vector<OwnAppRead::DeclaredFields> &declared){
                const auto context=registry->context();
                if(!validRequest(request,context.geometry)){pending=error(request,U::Code::InvalidArgument);return true;}
                auto session=OwnAppRead::Session::open(registry,approved,endpoint,stop,clock,limit);
                if(!session)return false;
                pending=respond(*session,request,context,declared,S::nativeMatcher(request.selector));
                const bool live=session->live();session->close();return live;
            },publicNames,source);
        return ok?pending:error(request,U::Code::PermissionDenied);
    }catch(...){return error(request,U::Code::BackendUnavailable);}}@catch(__unused NSException *e){return error(request,U::Code::BackendUnavailable);}}
}
}}
