#pragma once
#include "TLinkJSAXProbeCore.h"
#include "TLinkJSAppBindings.h"
#include "../TLinkAXExistingReadLane.h"
#import <Foundation/Foundation.h>
#import <dlfcn.h>
#include <sys/sysctl.h>
#include <sys/proc.h>
#include <unistd.h>

// Compiled only in the native runtime image that owns the legacy AX core.
#include "../TLinkAXV1ButtonBindings.h"

namespace TLinkJSSDK { namespace AXProbe {
inline bool birth(pid_t pid,Identity &out){
    out={};
    if(pid<=0||pid==getpid()||TLinkNativeStopped())return false;
    int mib[]={CTL_KERN,KERN_PROC,KERN_PROC_PID,pid};
    struct kinfo_proc row={};size_t size=sizeof(row);
    if(sysctl(mib,4,&row,&size,nullptr,0)!=0||size!=sizeof(row)||row.kp_proc.p_pid!=pid||TLinkNativeStopped())return false;
    const auto started=row.kp_proc.p_starttime;
    out={pid,started.tv_sec,started.tv_usec};return out.valid();
}
// This dedicated, explicit qualification call does not initialize AX, change
// global Accessibility state or replace the calling identity. The only AX
// request is V1's application-root element-list attribute. The retained list
// is type-checked and released without enumerating, counting, or reading a
// single child attribute. Provider allocation is not bounded by this code.
// Sample only the two Boolean system states from a library already loaded
// in this process; unknown is not false, and neither value proves grants.
inline void sampleSwitches(NativeReport &report,const App::Stop &stop){
    if(stop()!=Code::OK)return;
    void *library=dlopen("/usr/lib/libAccessibility.dylib",RTLD_NOLOAD|RTLD_LAZY|RTLD_LOCAL);
    if(!library)return;
    @try{
        using Get=Boolean (*)(void);
        const auto read=[&](const char *name){
            if(stop()!=Code::OK)return Switch::Unknown;
            const auto fn=reinterpret_cast<Get>(dlsym(library,name));
            if(!fn)return Switch::Unknown;
            const Boolean value=fn();
            if(stop()!=Code::OK)return Switch::Unknown;
            return value?Switch::On:Switch::Off;
        };
        report.application=read("_AXSApplicationAccessibilityEnabled");
        report.automation=read("_AXSAutomationEnabled");
    }@finally{dlclose(library);}
}
inline id boxedSwitch(Switch value){
    if(value==Switch::Unknown)return NSNull.null;
    return value==Switch::On?@YES:@NO;
}
inline NativeReport requestRoot(const Identity &identity,const App::Stop &stop){
    TLinkAXExistingReadLane::ReadLease lease(TLinkAXExistingReadLane::preparationGate());
    const auto admission=lease.admission();
    if(admission==TLinkAXExistingReadLane::ReadAdmission::Busy)return Read::Busy;
    if(admission==TLinkAXExistingReadLane::ReadAdmission::LegacyPrepared)return Read::LegacyPrepared;
    if(stop()!=Code::OK)return Read::InvalidReply;
    void *handle=dlopen("/System/Library/PrivateFrameworks/AXRuntime.framework/AXRuntime",
        RTLD_NOLOAD|RTLD_LAZY|RTLD_LOCAL);
    if(!handle)return Read::NotLoaded;
    NativeReport report;
    const auto finish=[&](Read status){report.status=status;return report;};
    CFTypeRef root=nullptr,value=nullptr;
    @try{
        const auto symbols=TLinkAXExistingReadLane::resolve(handle,[](void *h,const char *s){return dlsym(h,s);});
        if(!symbols.createApp||!symbols.copyAttribute||!symbols.setTimeout)return finish(Read::MissingSymbols);
        const auto budget=TLinkCurrentNativeBudget();
        if(!budget||stop()!=Code::OK)return finish(Read::InvalidReply);
        sampleSwitches(report,stop);
        if(stop()!=Code::OK)return finish(Read::InvalidReply);
        using Create=CFTypeRef (*)(pid_t);
        using Copy=int (*)(CFTypeRef,CFStringRef,CFTypeRef *);
        using Timeout=int (*)(CFTypeRef,float);
        Identity current;
        report.step=NativeStep::RootCreation;
        if(!birth(static_cast<pid_t>(identity.pid),current)||!equal(identity,current))return finish(Read::InvalidReply);
        root=reinterpret_cast<Create>(symbols.createApp)(static_cast<pid_t>(identity.pid));
        if(!root)return finish(Read::RootUnavailable);
        double remaining=0;
        const auto valid=[&]{
            if(stop()!=Code::OK||!birth(static_cast<pid_t>(identity.pid),current)||!equal(identity,current))return false;
            remaining=budget->remainingSeconds(0.1);
            return remaining>0;
        };
        return readOnce(report,valid,[&]{
            return reinterpret_cast<Timeout>(symbols.setTimeout)(root,static_cast<float>(remaining));
        },[&]{
            const int rc=reinterpret_cast<Copy>(symbols.copyAttribute)(root,(CFStringRef)(uintptr_t)3015,&value);
            return CopyReceipt{rc,rc==0&&value&&CFGetTypeID(value)==CFArrayGetTypeID()};
        });
    }@finally{
        if(value)CFRelease(value);
        if(root)CFRelease(root);
        dlclose(handle);
    }
}
inline NativeReport requestPreparedButton(const Identity &identity,NSString *bundle,NSString *digit,const App::Stop &stop){
    using namespace TLinkAXExistingReadLane;
    NativeReport report(Read::LegacyPrepared);
    Identity current;
    if(!calculatorTarget(bundle.UTF8String?:"")||digit.length!=1||!calculatorDigit(digit.UTF8String?:"")||
        stop()!=Code::OK||!birth(static_cast<pid_t>(identity.pid),current)||!equal(identity,current))return report;
    const NSInteger native=TLinkAXReadPreparedCalculatorButton(static_cast<pid_t>(identity.pid),bundle,digit);
    if(stop()!=Code::OK||!birth(static_cast<pid_t>(identity.pid),current)||!equal(identity,current))return report;
    report.legacyButton=native>=1&&native<=9?preparedButtonResult(static_cast<int>(native)):PreparedButtonResult::Failed;
    return report;
}
inline NSDictionary *invoke(NSString *bundle,const App::ProviderPtr &provider,const App::Stop &caller,const App::Stop &authority,
    NSString *digit=nil){
    @try{try{
        std::string target;if(!App::readBundleId(bundle,target)||!supportedTarget(target))return App::failure(Code::InvalidArgument);
        if(digit&&(!TLinkAXExistingReadLane::calculatorTarget(target)||
            digit.length!=1||!TLinkAXExistingReadLane::calculatorDigit(digit.UTF8String?:"")))return App::failure(Code::InvalidArgument);
        if(!provider||!caller||!authority)return App::failure(Code::Unsupported);
        auto parent=TLinkCurrentNativeBudget();
        const auto ceiling=TLinkNativeDeadline(2.5);
        auto budget=parent?std::make_shared<TLinkNativeBudget>(ceiling,parent):
            std::make_shared<TLinkNativeBudget>(nullptr,ceiling,2048);
        TLinkNativeBudgetScope binding(budget);
        const App::Stop stop=[&]{
            const Code code=caller();if(code!=Code::OK)return code;
            switch(budget->reason()){
                case TLinkNativeStop::None:return Code::OK;
                case TLinkNativeStop::Deadline:return Code::Timeout;
                case TLinkNativeStop::OutputLimit:return Code::OutputLimit;
                case TLinkNativeStop::Cancelled:return Code::Cancelled;
            }
            return Code::BackendUnavailable;
        };
        static std::atomic<bool> busy{false};
        bool expected=false;
        if(!busy.compare_exchange_strong(expected,true,std::memory_order_acq_rel))return App::failure(Code::Busy);
        struct Retire {std::atomic<bool> &flag;~Retire(){flag.store(false,std::memory_order_release);}} retire{busy};
        Guard guard(stop,authority);
        const auto failed=[](Code code,Phase phase)->NSDictionary *{
            NSMutableDictionary *reply=[App::failure(code) mutableCopy];
            reply[@"phase"]=[NSString stringWithUTF8String:phaseName(phase)];
            return reply;
        };
        const Context context=[&](const std::string &id,Identity &out,const App::Stop &poll){
            const auto foreground=provider->frontmost(poll);
            if(foreground.code!=Code::OK)return foreground.code;
            if(!foreground.foreground.sample.observed||foreground.foreground.sample.bundleId!=id)return Code::ContextChanged;
            const auto state=provider->state(id,poll);
            if(state.code!=Code::OK)return state.code;
            if(!state.state.runningObserved||state.state.bundleId!=id||state.state.pid<=0)return Code::ContextChanged;
            if(!birth(static_cast<pid_t>(state.state.pid),out))return Code::ContextChanged;
            const auto confirmed=provider->frontmost(poll);
            if(confirmed.code!=Code::OK)return confirmed.code;
            return App::equalFrontmost(foreground.foreground.sample,confirmed.foreground.sample)?Code::OK:Code::ContextChanged;
        };
        const auto result=probe(target,guard,context,[&](const Identity &id,const App::Stop &checkpoint){
            if(digit)return requestPreparedButton(id,bundle,digit,checkpoint);
            return requestRoot(id,checkpoint);
        });
        if(result.code!=Code::OK)return failed(result.code,result.phase);
        using Result=TLinkAXExistingReadLane::PreparedButtonResult;
        if(digit&&buttonCode(result.native.legacyButton)!=Code::OK)
            return failed(buttonCode(result.native.legacyButton),Phase::RootRead);
        NSDictionary *reply=digit?@{@"ok":@YES,@"code":@"ok",@"value":@{
            @"schema":@"sdk_v2_prepared_calculator_button_v1",
            @"found":@(result.native.legacyButton==Result::Found),
            @"matchCount":@(result.native.legacyButton==Result::Found?1:0),
            @"backend":@"legacy_v1_native_selector",@"scope":@"calculator_ascii_digit_button",
            @"activationPerformed":@NO,@"metadataIncluded":@NO,@"productionTreeAuthorized":@NO,@"deviceQualified":@NO
        }}:@{@"ok":@YES,@"code":@"ok",@"value":@{
            @"schema":@"sdk_v2_ax_root_probe_v1",@"status":[NSString stringWithUTF8String:readName(result.read)],
            @"rootReadObserved":@(result.read==Read::Observed),@"foregroundEndpointSamples":@YES,
            @"activationPerformed":@NO,@"elementMetadataRead":@NO,@"treeAuthorized":@NO,
            @"privacyClassifierVerified":@NO,@"deviceQualified":@NO,
            @"nativeEvidence":@{
                @"schema":@"sdk_v2_ax_native_evidence_v1",
                @"step":[NSString stringWithUTF8String:nativeStepName(result.native.step)],
                @"timeoutCode":result.native.timeoutAttempted?(id)@(result.native.timeoutCode):NSNull.null,
                @"rootCode":result.native.copyAttempted?(id)@(result.native.copyCode):NSNull.null,
                @"applicationAccessibilityEnabled":boxedSwitch(result.native.application),
                @"automationEnabled":boxedSwitch(result.native.automation),
                @"switchesReadOnly":@YES}}};
        const Code final=guard.checkpoint();if(final!=Code::OK)return failed(final,Phase::Publish);
        const auto data=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];
        if(!data||!budget->outputAllowed(data.length))return failed(Code::OutputLimit,Phase::Publish);
        const Code published=guard.checkpoint();return published==Code::OK?reply:failed(published,Phase::Publish);
    }catch(...){return App::failure(Code::BackendUnavailable);}}
    @catch(__unused NSException *exception){return App::failure(Code::BackendUnavailable);}
}
}}
