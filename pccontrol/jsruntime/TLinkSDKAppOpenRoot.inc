// P5c SDK v2 native launch lane. The old Task11 route remains unchanged.
#include "../../shared/jsruntime/TLinkJSAppOpenCore.h"
#include "../../shared/TLinkRootfullLicensePolicy.h"
#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#include <dlfcn.h>

namespace TLinkSDKRootAppOpen {
namespace Open=TLinkJSSDK::AppOpen;
using Launch=int(*)(CFStringRef,Boolean);
struct Library {
    void *handle=nullptr;
    Launch launch=nullptr;
};
static const Library &systemLibrary(){
    // One immutable resolution of the exact system framework and symbol; keep
    // the handle pinned for process lifetime. Never use the legacy global.
    static const Library library=[]{
        Library value;
        value.handle=dlopen("/System/Library/PrivateFrameworks/SpringBoardServices.framework/SpringBoardServices",RTLD_LAZY|RTLD_LOCAL);
        if(value.handle)value.launch=reinterpret_cast<Launch>(dlsym(value.handle,"SBSLaunchApplicationWithIdentifier"));
        return value;
    }();
    return library;
}
static Open::Code support(){
    @autoreleasepool{
        @try{try{return systemLibrary().launch?Open::Code::OK:Open::Code::Unsupported;}
        catch(...){return Open::Code::BackendUnavailable;}}
        @catch(__unused NSException *exception){return Open::Code::BackendUnavailable;}
    }
}
static Open::Code authority(){
    @autoreleasepool{
        @try{try{
            return TLinkRootfullLicenseTaskAllowed(19,nullptr)&&TLinkRootfullLicenseTaskAllowed(11,nullptr)?
                Open::Code::OK:Open::Code::LicenseRequired;
        }catch(...){return Open::Code::BackendUnavailable;}}
        @catch(__unused NSException *exception){return Open::Code::BackendUnavailable;}
    }
}
// Runs synchronously on the bounded worker owned by the shared admission core.
// Resolver injection is private to this TU/fixture, never a public endpoint.
template<class Resolve> static Open::Result launchOne(const Open::Owner &owner,const Open::Plan &plan,
    const Open::Stop &check,const Open::Stop &commit,const Resolve &resolve){
    bool attempted=false;
    @autoreleasepool{
        @try{try{
            if(!owner.valid())return {Open::Code::OwnerMismatch,false};
            if(!TLinkAppQueries::bundle(plan.bundleId))return {Open::Code::InvalidArgument,false};
            if(!check||!commit)return {Open::Code::Cancelled,false};
            if([NSThread isMainThread])return {Open::Code::BackendUnavailable,false};
            auto code=check();if(code!=Open::Code::OK)return {code,false};
            const Launch launch=resolve();if(!launch)return {Open::Code::Unsupported,false};
            NSString *bundle=[[NSString alloc] initWithBytes:plan.bundleId.data() length:plan.bundleId.size()
                encoding:NSUTF8StringEncoding];
            if(!bundle)return {Open::Code::InvalidArgument,false};
            code=authority();if(code!=Open::Code::OK)return {code,false};
            if(!owner.valid())return {Open::Code::OwnerMismatch,false};
            // Last caller/owner admission check immediately before the only
            // launch call. A return code or throw after this point can never
            // trigger a fallback or a second dispatch.
            code=check();if(code!=Open::Code::OK)return {code,false};
            const Open::Code allowed=commit();if(allowed!=Open::Code::OK)return {allowed,false};
            attempted=true;
            const int result=launch((__bridge CFStringRef)bundle,false);
            return {result==0?Open::Code::OK:Open::Code::OutcomeUncertain,true};
        }catch(...){return {attempted?Open::Code::OutcomeUncertain:Open::Code::BackendUnavailable,attempted};}}
        @catch(__unused NSException *exception){
            return {attempted?Open::Code::OutcomeUncertain:Open::Code::BackendUnavailable,attempted};
        }
    }
}
}
__attribute__((constructor)) static void TLinkRegisterSDKAppOpenRoot(){
    namespace Open=TLinkJSSDK::AppOpen;
    Open::Endpoint endpoint;endpoint.platform=Open::Platform::Rootfull;
    endpoint.support=TLinkSDKRootAppOpen::support;endpoint.authorize=TLinkSDKRootAppOpen::authority;
    endpoint.launch=[](const Open::Owner &owner,const Open::Plan &plan,const Open::Stop &check,const Open::Stop &commit)->Open::Result{
        return TLinkSDKRootAppOpen::launchOne(owner,plan,check,commit,[]{return TLinkSDKRootAppOpen::systemLibrary().launch;});
    };
    Open::installEndpoint(std::move(endpoint));
}
