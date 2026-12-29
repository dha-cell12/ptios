#pragma once
#include "TLinkJSAppCore.h"
#include "TLinkJSWaitAppProbe.h"
#include "../TLinkAppQueriesNative.h"

namespace TLinkJSSDK { namespace App {
inline NSDictionary *failure(Code code){return @{@"ok":@NO,@"code":[NSString stringWithUTF8String:name(code)],
    @"error":@"App observation unavailable",@"retryable":@NO};}
inline Code stopped(NSString *code){
    if(!code)return Code::OK;
    for(Code value:{Code::Cancelled,Code::Timeout,Code::OutputLimit,Code::LicenseRequired,Code::PermissionDenied,
        Code::OwnerMismatch,Code::ContextChanged,Code::BackendUnavailable})if([code isEqual:[NSString stringWithUTF8String:name(value)]])return value;
    return Code::Cancelled;
}
inline Code availability(const ProviderPtr &provider,Operation operation=Operation::AppRunning){
    @try{try{return provider?provider->availability(operation):Code::Unsupported;}catch(...){return Code::BackendUnavailable;}}
    @catch(__unused NSException *exception){return Code::BackendUnavailable;}
}
inline Code observationAvailability(const ProviderPtr &provider,Operation operation){
    @try{try{return provider?provider->observationAvailability(operation):Code::Unsupported;}catch(...){return Code::BackendUnavailable;}}
    @catch(__unused NSException *exception){return Code::BackendUnavailable;}
}
template<class Query,class Box>inline NSDictionary *invokePrepared(Operation operation,const ProviderPtr &provider,const Stop &stop,Query query,Box box,size_t maxReplyBytes=32768,uint64_t absoluteCeilingNs=0,size_t preflightReplyBytes=0){
    @try{try{
        if(!stop)return failure(Code::Cancelled);
        Code code=stop();if(code!=Code::OK)return failure(code);
        if(!provider)return failure(Code::Unsupported);
        auto parent=TLinkCurrentNativeBudget();
        const uint64_t directDeadline=TLinkNativeDeadline(double(observationCeilingMs(operation))/1000.0);
        const uint64_t deadline=absoluteCeilingNs?std::min(directDeadline,absoluteCeilingNs):directDeadline;
        auto budget=parent?std::make_shared<TLinkNativeBudget>(deadline,parent):
            std::make_shared<TLinkNativeBudget>(nullptr,deadline,maxReplyBytes);
        TLinkNativeBudgetScope scope(budget);
        const Stop check=[&]{
            TLinkAppQueryProfile::Span profile(TLinkAppQueryProfile::Stage::Control);
            const Code caller=stop();if(caller!=Code::OK)return caller;
            switch(budget->reason()){
                case TLinkNativeStop::Cancelled:return Code::Cancelled;case TLinkNativeStop::Deadline:return Code::Timeout;
                case TLinkNativeStop::OutputLimit:return Code::OutputLimit;case TLinkNativeStop::None:return Code::OK;
            }return Code::Cancelled;
        };
        if(preflightReplyBytes){code=check();if(code!=Code::OK)return failure(code);
            if(!budget->outputAllowed(preflightReplyBytes))return failure(Code::OutputLimit);}
        TLinkAppQueries::BindingAdmission binding;if(!binding)return failure(Code::Busy);
        const auto result=query(check,binding);if(result.code!=Code::OK)return failure(result.code);
        NSDictionary *reply=nil;{
            TLinkAppQueryProfile::Span profile(TLinkAppQueryProfile::Stage::Serialize);
            reply=@{@"ok":@YES,@"code":@"ok",@"value":box(result)};
        }
        code=check();if(code!=Code::OK)return failure(code);
        code=observationAvailability(provider,operation);if(code!=Code::OK)return failure(code);
        NSData *encoded=nil;{
            TLinkAppQueryProfile::Span profile(TLinkAppQueryProfile::Stage::Serialize);
            encoded=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];
        }
        if(!encoded||encoded.length>maxReplyBytes||!budget->outputAllowed(encoded.length))return failure(Code::OutputLimit);
        code=observationAvailability(provider,operation);if(code!=Code::OK)return failure(code);
        code=check();return code==Code::OK?reply:failure(code);
    }catch(...){return failure(Code::BackendUnavailable);}}
    @catch(__unused NSException *exception){return failure(Code::BackendUnavailable);}
}
inline bool readLimit(id input,size_t &limit){
    return [input isKindOfClass:NSDictionary.class]&&[input count]==1&&TLinkAppQueryLimit(input[@"limit"],limit);
}
inline NSDictionary *invoke(id input,const ProviderPtr &provider,const Stop &stop){
    @try{try{
        size_t limit=0;
        if(!readLimit(input,limit))return failure(Code::InvalidArgument);
        return invokePrepared(Operation::AppRunning,provider,stop,[&](const Stop &check,const TLinkAppQueries::BindingAdmission &binding){
            return provider->runningUnderBinding(limit,check,nowMs,binding);
        },[](const Result &result)->NSDictionary *{
            NSMutableArray *items=[NSMutableArray arrayWithCapacity:result.inventory.apps.size()];
            for(const auto &app:result.inventory.apps)[items addObject:@{
                @"bundleId":[NSString stringWithUTF8String:app.bundleId.c_str()],@"pid":@(app.pid),@"state":@"unknown"}];
            return @{@"schema":@"app_running_v2",@"status":@"partial",@"complete":@NO,@"verified":@NO,@"deviceQualified":@NO,
                @"atomic":@NO,@"cache":@"none",@"source":@"corroborated_registry_process_observation",
                @"startedMonoMs":@(result.startedMs),@"completedMonoMs":@(result.completedMs),@"items":items,
                @"rejectedCount":@(result.inventory.rejected),@"ambiguousCount":@(result.inventory.ambiguous),
                @"truncated":@(result.inventory.truncated),@"warnings":@[@"incomplete_observation_not_absence",@"device_qualification_pending"]};
        });
    }catch(...){return failure(Code::BackendUnavailable);}}
    @catch(__unused NSException *exception){return failure(Code::BackendUnavailable);}
}
inline id fieldValue(const InfoField &field){
    return field.known?(id)[[NSString alloc] initWithBytes:field.value.data() length:field.value.size() encoding:NSUTF8StringEncoding]:NSNull.null;
}
inline bool readBundleId(id input,std::string &out){
    out.clear();
    if(![input isKindOfClass:NSString.class]||[input length]<1||[input length]>TLinkAppQueries::MaxBundle)return false;
    NSData *bytes=[input dataUsingEncoding:NSASCIIStringEncoding allowLossyConversion:NO];
    if(!bytes||bytes.length<1||bytes.length>TLinkAppQueries::MaxBundle)return false;
    out.assign(static_cast<const char *>(bytes.bytes),bytes.length);return TLinkAppQueries::bundle(out);
}
inline NSDictionary *invokeInfo(id input,const ProviderPtr &provider,const Stop &stop){
    @try{try{
        std::string bundleId;if(!readBundleId(input,bundleId))return failure(Code::InvalidArgument);
        return invokePrepared(Operation::AppInfo,provider,stop,[&](const Stop &check,const TLinkAppQueries::BindingAdmission &binding){
            return provider->infoUnderBinding(bundleId,check,nowMs,binding);
        },[](const Result &result)->NSDictionary *{
            return @{@"schema":@"app_info_v2",@"status":@"partial",@"complete":@NO,@"verified":@NO,@"deviceQualified":@NO,
                @"atomic":@NO,@"cache":@"none",@"source":@"launchservices_registration",@"registrationStatus":@"corroborated_observation",
                @"bundleId":[NSString stringWithUTF8String:result.info.bundleId.c_str()],@"name":fieldValue(result.info.name),
                @"shortVersion":fieldValue(result.info.shortVersion),@"bundleVersion":fieldValue(result.info.bundleVersion),
                @"startedMonoMs":@(result.startedMs),@"completedMonoMs":@(result.completedMs)};
        });
    }catch(...){return failure(Code::BackendUnavailable);}}
    @catch(__unused NSException *exception){return failure(Code::BackendUnavailable);}
}
inline NSDictionary *invokeState(id input,const ProviderPtr &provider,const Stop &stop){
    @try{try{
        std::string bundleId;if(!readBundleId(input,bundleId))return failure(Code::InvalidArgument);
        return invokePrepared(Operation::AppState,provider,stop,[&](const Stop &check,const TLinkAppQueries::BindingAdmission &binding){
            return provider->stateUnderBinding(bundleId,check,nowMs,binding);
        },[](const Result &result)->NSDictionary *{
            const auto &state=result.state;
            return @{@"schema":@"app_state_v2",@"status":@"partial",@"complete":@NO,@"verified":@NO,@"deviceQualified":@NO,
                @"atomic":@NO,@"cache":@"none",@"source":@"corroborated_registered_process_observation",
                @"bundleId":[NSString stringWithUTF8String:state.bundleId.c_str()],
                @"state":state.runningObserved?@"running_observed":@"unknown",@"running":state.runningObserved?(id)@YES:NSNull.null,
                @"pid":state.runningObserved?(id)@(state.pid):NSNull.null,@"startedMonoMs":@(result.startedMs),@"completedMonoMs":@(result.completedMs),
                @"warnings":@[@"unobserved_is_not_stopped",@"device_qualification_pending"]};
        });
    }catch(...){return failure(Code::BackendUnavailable);}}
    @catch(__unused NSException *exception){return failure(Code::BackendUnavailable);}
}
inline NSDictionary *invokeFrontmost(id input,const ProviderPtr &provider,const Stop &stop){
    @try{try{
        if(![input isKindOfClass:NSArray.class]||[input count]!=0)return failure(Code::InvalidArgument);
        return invokePrepared(Operation::AppFrontmost,provider,stop,[&](const Stop &check,const TLinkAppQueries::BindingAdmission &binding){
            return provider->frontmostUnderBinding(check,nowMs,binding);
        },[](const Result &result)->NSDictionary *{
            const auto &sample=result.foreground.sample;
            return @{@"schema":@"app_frontmost_v2",@"status":@"partial",@"complete":@NO,@"verified":@NO,@"deviceQualified":@NO,
                @"atomic":@NO,@"cache":@"none",@"source":[NSString stringWithUTF8String:frontmostSourceName(sample.source)],
                @"bundleId":sample.observed?(id)[NSString stringWithUTF8String:sample.bundleId.c_str()]:NSNull.null,
                @"state":sample.observed?@"foreground_observed":@"unknown",
                @"consistency":sample.observed?@"endpoint_samples_equal_unverified":@"unknown",
                @"startedMonoMs":@(result.startedMs),@"firstObservedMonoMs":@(result.foreground.firstMs),
                @"observedMonoMs":@(result.foreground.lastMs),@"completedMonoMs":@(result.completedMs),
                @"warnings":@[@"foreground_bundle_only_not_ui_state",@"device_qualification_pending"]};
        },1024);
    }catch(...){return failure(Code::BackendUnavailable);}}
    @catch(__unused NSException *exception){return failure(Code::BackendUnavailable);}
}
inline bool readWaitAppDeadline(id value,uint64_t &out){
    if(![value isKindOfClass:NSNumber.class]||CFGetTypeID((__bridge CFTypeRef)value)==CFBooleanGetTypeID())return false;
    constexpr double maxExact=9007199254740991.0;
    const double number=[value doubleValue];if(!std::isfinite(number)||number<0||number>maxExact||std::floor(number)!=number)return false;
    if([value isKindOfClass:NSDecimalNumber.class]){
        const NSDecimal actual=[(NSDecimalNumber *)value decimalValue];
        const NSDecimal expected=[[NSDecimalNumber decimalNumberWithMantissa:uint64_t(number) exponent:0 isNegative:NO] decimalValue];
        if(NSDecimalIsNotANumber(&actual)||NSDecimalCompare(&actual,&expected)!=NSOrderedSame)return false;
    }
    out=uint64_t(number);return true;
}
inline NSDictionary *invokeWaitAppProbe(id bundle,id mode,id deadline,const ProviderPtr &provider,const Stop &stop){
    @autoreleasepool{@try{try{
        std::string requested;WaitAppMode selected;uint64_t deadlineMs=0;
        if(!readBundleId(bundle,requested)||![mode isKindOfClass:NSString.class]||!readWaitAppDeadline(deadline,deadlineMs))return failure(Code::InvalidArgument);
        if([mode isEqual:@"running"])selected=WaitAppMode::Running;
        else if([mode isEqual:@"foreground"])selected=WaitAppMode::Foreground;
        else return failure(Code::InvalidArgument);
        if(!stop)return failure(Code::Cancelled);
        const Code entered=stop();if(entered!=Code::OK)return failure(entered);
        const auto absolute=appWaitProbeDeadline(deadlineMs,TLinkNativeNowNs());if(absolute.code!=Code::OK)return failure(absolute.code);
        return invokePrepared(waitAppOperation(selected),provider,stop,[&](const Stop &check,const TLinkAppQueries::BindingAdmission &binding){
            return observeWaitAppUnderBinding(*provider,requested,selected,check,binding);
        },[](const WaitAppResult &result)->NSNumber *{return @(result.matched);},MaxWaitAppProbeReplyBytes,absolute.ceilingNs,37);
    }catch(...){return failure(Code::BackendUnavailable);}}
    @catch(__unused NSException *exception){return failure(Code::BackendUnavailable);}}
}
inline NSDictionary *invokeList(id input,const ProviderPtr &provider,const Stop &stop){
    @try{try{
        size_t limit=0;if(!readLimit(input,limit))return failure(Code::InvalidArgument);
        return invokePrepared(Operation::AppList,provider,stop,[&](const Stop &check,const TLinkAppQueries::BindingAdmission &binding){
            return provider->listUnderBinding(limit,check,nowMs,binding);
        },[](const Result &result)->NSDictionary *{
            NSMutableArray *items=[NSMutableArray arrayWithCapacity:result.catalog.bundles.size()];
            for(const auto &bid:result.catalog.bundles)[items addObject:@{@"bundleId":[NSString stringWithUTF8String:bid.c_str()]}];
            return @{@"schema":@"app_list_v2",@"status":@"partial",@"complete":@NO,@"verified":@NO,@"deviceQualified":@NO,
                @"atomic":@NO,@"cache":@"none",@"scope":@"registered_primary_apps",@"source":@"corroborated_primary_registration_inventory",
                @"items":items,@"rejectedCount":@(result.catalog.rejected),@"ambiguousCount":@(result.catalog.ambiguous),
                @"truncated":@(result.catalog.truncated),@"startedMonoMs":@(result.startedMs),@"completedMonoMs":@(result.completedMs),
                @"warnings":@[@"incomplete_observation_not_absence",@"device_qualification_pending"]};
        });
    }catch(...){return failure(Code::BackendUnavailable);}}
    @catch(__unused NSException *exception){return failure(Code::BackendUnavailable);}
}
}}
