#import <Foundation/Foundation.h>
#include "../shared/TLinkManagedServiceDiagnosticsNative.h"
#include <cassert>
#include <cstdio>
using namespace TLinkManagedServiceDiagnostics;
static NSString *const marker=@"serviceVersion=23";
static NSString *const vpn=@"vpnPhase=5";
static NSString *const status=@"0;;runtime=trollstore serviceVersion=23 vpnPhase=5\r\n";
static NSDictionary *hello(id pid,id version){
    return @{@"runtime":@"trollstore",@"service":@"streamd",@"pid":pid,@"service_version":version,@"launch_executable_path":@"/private/path-not-reported", @"secret":@"private-not-reported"};
}
static Observation read(Store &store){Observation v;assert(store.snapshot(v));return v;}
static void probeCases(){
    Store store;
    SCServiceDiagnosticProbe(store,hello(@42,@23),status,42,true,true,true,false,marker,vpn);
    auto v=read(store);assert(v.phase==Phase::Healthy&&v.pid==42&&v.versionKnown&&v.version==23&&!v.uptimeKnown);
    SCServiceDiagnosticProbe(store,hello(@42,@23),status,42,true,true,false,true,marker,vpn);
    v=read(store);assert(v.phase==Phase::Unknown&&v.identity==Identity::ReportedPath&&!v.pid&&!v.versionKnown);
    SCServiceDiagnosticProbe(store,hello(@42,@23),status,42,true,false,true,false,marker,vpn);
    v=read(store);assert(v.phase==Phase::Stale&&v.cause==Cause::PathMismatch&&!v.pid);
    SCServiceDiagnosticProbe(store,hello(@42,@22),status,42,true,true,true,false,marker,vpn);
    v=read(store);assert(v.phase==Phase::Stale&&v.cause==Cause::VersionMismatch&&v.version==22);
    for(NSString *bad in @[@"0;;serviceVersion=230 vpnPhase=5",@"0;;serviceVersion=23 serviceVersion=23 vpnPhase=5",@"0;;serviceVersion=23 vpnPhase=50",@"0;;serviceVersion=23 vpnPhase=5 vpnPhase=6"]){
        SCServiceDiagnosticProbe(store,hello(@42,@23),bad,42,true,true,true,false,marker,vpn);
        assert(read(store).phase==Phase::Unknown&&read(store).cause==Cause::VersionUnverified);
    }
    SCServiceDiagnosticProbe(store,hello(@42,@23),@"-1;;serviceVersion=23 vpnPhase=5",42,true,true,true,false,marker,vpn);
    assert(read(store).phase==Phase::Unknown&&read(store).cause==Cause::ObservationFailed);
    for(id bad in @[@0,@1,@YES,@(-1),@42.5,@4294967338ULL,@"42",[NSNull null],[NSDecimalNumber decimalNumberWithString:@"42.0000000000000001"]]){
        SCServiceDiagnosticProbe(store,hello(bad,@23),status,42,true,true,true,false,marker,vpn);
        assert(read(store).phase==Phase::Unknown&&!read(store).pid);
    }
    for(id bad in @[@YES,@23.5,@"23",[NSNull null],[NSDecimalNumber decimalNumberWithString:@"23.0000000000000001"]]){
        SCServiceDiagnosticProbe(store,hello(@42,bad),status,42,true,true,true,false,marker,vpn);
        assert(read(store).phase==Phase::Unknown&&!read(store).versionKnown);
    }
    SCServiceDiagnosticProbe(store,@{@"runtime":@"other",@"service":@"other",@"pid":@42,@"service_version":@23},status,42,true,true,true,false,marker,vpn);
    assert(read(store).phase==Phase::Unknown&&!read(store).pid);
    SCServiceDiagnosticProbe(store,nil,@"",0,false,true,false,false,marker,vpn);
    assert(read(store).phase==Phase::Unknown&&read(store).cause==Cause::NoResponse);
}
static NSDictionary *packageValues(id identifier,id version,id build){return SCServiceDiagnosticPackageValues(identifier,version,build);}
static void packageCases(){
    NSString *own=@"com.tlinkauto.streamcontrol";
    NSDictionary *package=packageValues(own,@"0.0.1",@"1");
    assert([package[@"status"] isEqual:@"available"]&&[package[@"version"] isEqual:@"0.0.1"]&&[package[@"build"] isEqual:@"1"]);
    for(id invalid in @[@0,@YES,[NSNull null],@"",@"1.",@".1",@"1..2",@"1.2.3.4",@"1 x",@"-1",@"secret",@"123456789012345678901234567890123"]){
        package=packageValues(own,invalid,@"1");
        assert([package[@"status"] isEqual:@"partial"]&&package[@"version"]==[NSNull null]);
    }
    package=packageValues(@"com.other.app",@"12.3",@"14");
    assert([package[@"status"] isEqual:@"unavailable"]&&package[@"bundleId"]==[NSNull null]&&package[@"version"]==[NSNull null]&&package[@"build"]==[NSNull null]);
    package=packageValues(nil,nil,nil);assert([package[@"status"] isEqual:@"unavailable"]);
}
static void snapshotCases(){
    Store store;NSDictionary *initial=SCServiceDiagnosticSnapshot(store);assert(initial);
    assert([initial[@"schema"] isEqual:@"managed_service_diagnostics_v1"]&&[initial[@"observedState"] isEqual:@"unknown"]&&initial[@"observedPid"]==[NSNull null]);
    SCServiceDiagnosticProbe(store,hello(@42,@23),status,42,true,true,true,false,marker,vpn);
    NSDictionary *result=SCServiceDiagnosticSnapshot(store);
    assert([result[@"observedState"] isEqual:@"healthy"]&&[result[@"observedPid"] intValue]==42&&[result[@"freshObservation"] boolValue]);
    for(NSString *key in @[@"currentlyVerified",@"liveProbePerformed",@"remoteSupported",@"mutationsSupported",@"otherServicesSupported",@"projectMetadataSupported"])assert(result[key]&&![result[key] boolValue]);
    NSData *wire=[NSJSONSerialization dataWithJSONObject:result options:0 error:nil];
    NSString *json=[[NSString alloc] initWithData:wire encoding:NSUTF8StringEncoding];
    assert(wire.length<=4096&&![json containsString:@"private-not-reported"]&&![json containsString:@"path-not-reported"]);
    auto expired=std::make_shared<TLinkNativeBudget>(nullptr,1,4096);
    {TLinkNativeBudgetScope scope(expired);assert(!SCServiceDiagnosticSnapshot(store)&&TLinkCurrentNativeBudget()==expired);}
    auto small=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(1),16);
    {TLinkNativeBudgetScope scope(small);assert(!SCServiceDiagnosticSnapshot(store)&&small->reason()==TLinkNativeStop::OutputLimit&&TLinkCurrentNativeBudget()==small);}
    {Admission a,b;assert(a&&b&&!SCServiceDiagnosticSnapshot(store));}
    assert(!TLinkCurrentNativeBudget()&&!activeSnapshots()&&SCServiceDiagnosticSnapshot(store));
}
int main(){@autoreleasepool{
    probeCases();packageCases();snapshotCases();
    puts("M1a Foundation passed: strict observed identity/version, exact markers, fixed own-bundle plist fields, stale/unknown and parent/admission refusal; no device or service access.");
}}
