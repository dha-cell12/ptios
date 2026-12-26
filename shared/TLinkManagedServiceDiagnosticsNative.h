#ifndef TLINK_MANAGED_SERVICE_DIAGNOSTICS_NATIVE_H
#define TLINK_MANAGED_SERVICE_DIAGNOSTICS_NATIVE_H
#import <Foundation/Foundation.h>
#include <sys/types.h>
#include "TLinkManagedServiceDiagnostics.h"
#include "TLinkDiagnosticLogQueryNative.h"

static inline uint64_t SCServiceDiagnosticNow(){return TLinkNativeNowNs()/1000000;}
static inline NSString *SCServiceDiagnosticText(const char *value){return [NSString stringWithUTF8String:value];}
// Strict, unique, complete tokens; do not mistake a marker prefix or a failed
// task reply for evidence. Uses only the already bounded supervisor response.
static inline bool SCServiceDiagnosticMarker(NSString *status,NSString *key,NSString *value){
    if(![status isKindOfClass:NSString.class]||status.length>65536||![status hasPrefix:@"0;;"])return false;
    auto space=[](unichar c){return c==' '||c=='\t'||c=='\r'||c=='\n';};
    unsigned matches=0;bool exact=false;
    for(NSUInteger i=3;i<status.length;){
        while(i<status.length&&space([status characterAtIndex:i]))++i;
        NSUInteger start=i;while(i<status.length&&!space([status characterAtIndex:i]))++i;
        if(i==start)break;
        NSRange range=NSMakeRange(start,i-start);
        if(range.length>=key.length&&[status compare:key options:NSLiteralSearch range:NSMakeRange(start,key.length)]==NSOrderedSame){
            ++matches;exact=range.length==value.length&&[status compare:value options:NSLiteralSearch range:range]==NSOrderedSame;
        }
    }
    return matches==1&&exact;
}
static inline void SCServiceDiagnosticProbe(TLinkManagedServiceDiagnostics::Store &store,NSDictionary *hello,NSString *status,pid_t legacyPid,
    bool versionMatches,bool pathMatches,bool kernelPath,bool reportedPath,NSString *serviceMarker,NSString *vpnMarker) noexcept {
    using namespace TLinkManagedServiceDiagnostics;
    @try{try{
        Probe p;p.response=status.length!=0;p.statusValid=[status isKindOfClass:NSString.class]&&status.length<=65536&&[status hasPrefix:@"0;;"];p.legacyVersionMatches=versionMatches;p.pathMatches=pathMatches;p.kernelPath=kernelPath;p.reportedPath=reportedPath;
        if([hello isKindOfClass:NSDictionary.class]){
            id runtime=hello[@"runtime"],service=hello[@"service"];uint64_t n=0;
            p.identityDeclared=[runtime isKindOfClass:NSString.class]&&[runtime isEqual:@"trollstore"]&&[service isKindOfClass:NSString.class]&&[service isEqual:@"streamd"];
            if(TLinkDiagnosticLogInteger(hello[@"pid"],2,INT32_MAX,n)&&int32_t(n)==legacyPid)p.pid=int32_t(n);
            if(p.identityDeclared&&p.pid&&TLinkDiagnosticLogInteger(hello[@"service_version"],1,9999,n)){p.versionKnown=true;p.version=uint32_t(n);}
        }
        uint32_t required=0;
        // Parse only the supervisor's own fixed, bounded required marker.
        if([serviceMarker hasPrefix:@"serviceVersion="]&&serviceMarker.length>15&&serviceMarker.length<=19){
            for(NSUInteger i=15;i<serviceMarker.length;++i){unichar c=[serviceMarker characterAtIndex:i];
                if(c<'0'||c>'9'){required=0;break;}
                required=required*10+uint32_t(c-'0');
            }
        }
        p.exactVersionMarkers=required&&SCServiceDiagnosticMarker(status,@"serviceVersion=",serviceMarker)&&SCServiceDiagnosticMarker(status,@"vpnPhase=",vpnMarker);
        store.probe(p,required,SCServiceDiagnosticNow());
    }catch(...){store.unknown(Cause::ObservationFailed,SCServiceDiagnosticNow());}}@catch(NSException *exception){(void)exception;store.unknown(Cause::ObservationFailed,SCServiceDiagnosticNow());}
}
static inline NSString *SCServiceDiagnosticVersion(id value){
    if(![value isKindOfClass:NSString.class])return nil;
    NSString *text=value;if(!text.length||text.length>32)return nil;
    unsigned components=1,digits=0;
    for(NSUInteger i=0;i<text.length;++i){unichar c=[text characterAtIndex:i];
        if(c>='0'&&c<='9'){++digits;continue;}
        if(c!='.'||!digits||++components>3)return nil;
        digits=0;
    }
    return digits?[text copy]:nil;
}
static inline NSDictionary *SCServiceDiagnosticPackageValues(id identifier,id version,id build){
    if(![identifier isKindOfClass:NSString.class]||![identifier isEqual:@"com.tlinkauto.streamcontrol"])
        return @{@"status":@"unavailable",@"source":@"own_bundle_info",@"bundleId":[NSNull null],@"version":[NSNull null],@"build":[NSNull null]};
    NSString *v=SCServiceDiagnosticVersion(version),*b=SCServiceDiagnosticVersion(build);
    return @{@"status":v&&b?@"available":@"partial",@"source":@"own_bundle_info",@"bundleId":@"com.tlinkauto.streamcontrol",
        @"version":v?(id)v:[NSNull null],@"build":b?(id)b:[NSNull null]};
}
static inline NSDictionary *SCServiceDiagnosticPackage(){
    NSBundle *bundle=[NSBundle mainBundle];NSString *identifier=bundle.bundleIdentifier;
    if(![identifier isEqual:@"com.tlinkauto.streamcontrol"])return SCServiceDiagnosticPackageValues(identifier,nil,nil);
    return SCServiceDiagnosticPackageValues(identifier,[bundle objectForInfoDictionaryKey:@"CFBundleShortVersionString"],[bundle objectForInfoDictionaryKey:@"CFBundleVersion"]);
}
static inline NSDictionary *SCServiceDiagnosticResult(const TLinkManagedServiceDiagnostics::Observation &observation,uint64_t now,NSDictionary *package){
    using namespace TLinkManagedServiceDiagnostics;
    const bool ageKnown=observation.observed&&now>=observation.observedMs;
    return @{@"schema":@"managed_service_diagnostics_v1",@"version":@1,@"status":@"partial",@"scope":@"streamcontrol_local",@"service":@"streamd",
        @"source":@"existing_supervisor_observation",@"observedState":SCServiceDiagnosticText(name(observation.phase)),@"reason":SCServiceDiagnosticText(name(observation.cause)),
        @"lastAction":SCServiceDiagnosticText(name(observation.action)),@"actionFailure":SCServiceDiagnosticText(name(observation.actionFailure)),@"identity":SCServiceDiagnosticText(name(observation.identity)),
        @"observedMonoMs":observation.observed?(id)@(observation.observedMs):[NSNull null],@"ageMs":ageKnown?(id)@(now-observation.observedMs):[NSNull null],
        @"freshObservation":@(fresh(observation,now)),@"currentlyVerified":@NO,@"liveProbePerformed":@NO,
        @"observedPid":observation.pid>1?(id)@(observation.pid):[NSNull null],@"reportedServiceVersion":observation.versionKnown?(id)@(observation.version):[NSNull null],
        @"uptimeAtObservationMs":observation.uptimeKnown?(id)@(observation.uptimeMs):[NSNull null],@"uptimeSource":observation.uptimeKnown?@"since_owned_spawn_observation":@"unknown",
        @"package":package,@"remoteSupported":@NO,@"mutationsSupported":@NO,@"otherServicesSupported":@NO,@"projectMetadataSupported":@NO};
}
static inline NSDictionary *SCServiceDiagnosticSnapshot(const TLinkManagedServiceDiagnostics::Store &store){
    @try{try{
        auto parent=TLinkCurrentNativeBudget();auto budget=parent?std::make_shared<TLinkNativeBudget>(TLinkNativeDeadline(.25),parent):
            std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(.25),4096);
        TLinkNativeBudgetScope scope(budget);
        if(budget->stopped())return nil;
        TLinkManagedServiceDiagnostics::Admission admission;if(!admission)return nil;
        TLinkManagedServiceDiagnostics::Observation observation;if(!store.snapshot(observation))return nil;
        NSDictionary *result=SCServiceDiagnosticResult(observation,SCServiceDiagnosticNow(),SCServiceDiagnosticPackage());
        NSData *wire=[NSJSONSerialization dataWithJSONObject:result options:0 error:nil];
        if(budget->stopped()||!wire||wire.length>4096||!budget->outputAllowed(wire.length)||budget->stopped())return nil;
        return result;
    }catch(...){return nil;}}@catch(NSException *exception){(void)exception;return nil;}
}
#endif
