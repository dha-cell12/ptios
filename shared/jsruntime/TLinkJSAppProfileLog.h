#pragma once
#import <Foundation/Foundation.h>
#include "TLinkJSAppCore.h"
#include "../TLinkAppQueriesProfile.h"

namespace TLinkJSSDK { namespace App {
namespace Profile=TLinkAppQueryProfile;
inline bool diagnosticLogAllowed(BOOL (^mayLog)(void))noexcept{
    @try{try{return mayLog&&mayLog();}catch(...){return false;}}
    @catch(__unused NSException *exception){return false;}
}
inline NSString *profileOutcome(NSDictionary *reply){
    id candidate=[reply isKindOfClass:NSDictionary.class]?reply[@"code"]:nil;
    if(![candidate isKindOfClass:NSString.class])return @"backend_unavailable";
    for(Code code:{Code::OK,Code::InvalidArgument,Code::Unsupported,Code::LicenseRequired,Code::PermissionDenied,
        Code::Busy,Code::Cancelled,Code::Timeout,Code::OutputLimit,Code::OwnerMismatch,Code::ContextChanged,
        Code::BackendUnavailable,Code::Expired}){
        NSString *known=[NSString stringWithUTF8String:name(code)];
        if([candidate isEqual:known])return known;
    }
    return @"backend_unavailable";
}
inline NSString *profileLine(Operation op,const Profile::Snapshot &profile,NSDictionary *reply){
    const bool listing=op==Operation::AppList;
    if(!listing&&op!=Operation::AppRunning)return nil;
    NSMutableDictionary *stages=[NSMutableDictionary dictionaryWithCapacity:Profile::StageCount];
    NSMutableDictionary *counts=[NSMutableDictionary dictionaryWithCapacity:Profile::CounterCount];
    for(size_t i=0;i<Profile::StageCount;++i){
        const auto &value=profile.stages[i];
        stages[[NSString stringWithUTF8String:Profile::name(static_cast<Profile::Stage>(i))]]=
            @{@"us":@(value.ns/1000),@"calls":@(value.calls)};
    }
    for(size_t i=0;i<Profile::CounterCount;++i){
        counts[[NSString stringWithUTF8String:Profile::name(static_cast<Profile::Counter>(i))]]=@(profile.counters[i]);
    }
    NSDictionary *summary=@{@"schema":@"sdk_app_query_profile_v1",@"operation":listing?@"app.list":@"app.running",
        @"status":profileOutcome(reply),@"elapsedUs":@(profile.totalNs/1000),@"ceilingMs":@(observationCeilingMs(op)),
        @"stageTimes":@"inclusive",@"stages":stages,@"counters":counts};
    NSData *bytes=[NSJSONSerialization dataWithJSONObject:summary options:0 error:nil];
    if(!bytes.length||bytes.length>3072)return nil;
    NSString *json=[[NSString alloc] initWithData:bytes encoding:NSUTF8StringEncoding];
    return json.length?[@"[PTIOS_APP_QUERY_PROFILE_V1] " stringByAppendingString:json]:nil;
}
// Local run-log telemetry only. No new API/route/permissions, no result shape
// changes, no raw values from the reply except a whitelisted status code.
// Profile overhead is limited to the existing log sink's quota; logging is
// best-effort and must never cause a query to retry or change its outcome.
template<class Query>inline NSDictionary *profiledBulk(Operation op,Profile::LogQuota &quota,
    BOOL (^mayLog)(void),void (^log)(NSString *,NSString *),Query query){
    const bool bulk=op==Operation::AppList||op==Operation::AppRunning;
    const bool enabled=bulk&&log&&diagnosticLogAllowed(mayLog)&&quota.claim();
    if(!enabled){
        Profile::Scope disabled(false);
        return query();
    }
    Profile::Scope scope;
    NSDictionary *reply=query();
    const auto snapshot=scope.finish();
    if(diagnosticLogAllowed(mayLog)){
        @try{try{
            NSString *line=profileLine(op,snapshot,reply);
            if(line.length)log(@"info",line);
        }catch(...){}}
        @catch(__unused NSException *exception){}
    }
    return reply;
}
}
}
