#import <Foundation/Foundation.h>
#import <JavaScriptCore/JavaScriptCore.h>
#include "../shared/jsruntime/TLinkJSAppBindings.h"
#include "../shared/jsruntime/TLinkJSAppDarwin.h"
#include "../shared/jsruntime/TLinkJSDeviceDarwin.h"
#include "../shared/TLinkAppQueriesDarwin.h"
#include "../shared/TLinkRootfullLicensePolicy.h"
#include "../shared/TLinkLicenseVerifier.h"
#include "../shared/jsruntime/TLinkJSAppCachedAuthority.h"
#include "../shared/jsruntime/TLinkJSSDKBootstrap.h"
#include <cassert>
#include <cstdio>
#include <stdexcept>
namespace A=TLinkJSSDK::App;
namespace Q=TLinkAppQueries;
static unsigned queries=0,infoQueries=0,stateQueries=0,listQueries=0,licenseCalls=0,supportChecks=0,mode=0;
static unsigned cachedCalls=0,livePolls=0,guardCreations=0,workloadChecks=0,supportFailAt=0,cachedFailAt=0;
static bool licensed=true;
static bool infoLicensed=true;
static bool stateLicensed=true;
static bool listLicensed=true;
static bool foregroundLicensed=true;
static bool nativeSupport=true;
static A::Code callerStop=A::Code::OK;
static uint64_t observedBudgetDeadline=0;
static void observeBudget(){const auto budget=TLinkCurrentNativeBudget();assert(budget&&budget->deadline());observedBudgetDeadline=budget->deadline();}
BOOL TLinkRootfullLicenseTaskAllowed(NSInteger task,NSString **error){assert(task==25||task==33||task==32||task==53||task==34);(void)error;++licenseCalls;
    return licensed&&(task!=33||infoLicensed)&&(task!=32||stateLicensed)&&(task!=53||listLicensed)&&(task!=34||foregroundLicensed);}
BOOL TLinkLicenseFeatureAllowed(NSString *feature,NSString **error){assert([feature isEqual:@"automation"]);(void)error;++licenseCalls;return licensed;}
BOOL TLinkLicenseCachedAutomationAllowed(void){++cachedCalls;return licensed&&cachedCalls!=cachedFailAt?YES:NO;}
BOOL TLinkRootfullLicenseCachedAutomationTaskAllowed(NSInteger task){
    assert(task==25||task==33||task==32||task==53);++cachedCalls;
    return licensed&&cachedCalls!=cachedFailAt&&(task!=33||infoLicensed)&&(task!=32||stateLicensed)&&(task!=53||listLicensed)?YES:NO;
}
TLinkLicenseAutomationAuthorization TLinkLicenseAutomationAuthorizationForOwner(NSString *owner){
    assert(owner.length);++guardCreations;NSString *bound=[owner copy];
    return [^BOOL(NSString *candidate){++livePolls;return [bound isEqual:candidate]&&licensed?YES:NO;} copy];
}
static void probeNative(const std::function<bool()> &stop){
    for(unsigned i=0;i<workloadChecks;++i)assert(!stop());
    // Deliberately keep building an observation after the operation saw revocation:
    // restoring the authority must not unlatch it or publish partial evidence.
    if(mode==6){licensed=false;assert(stop());licensed=true;assert(stop());}
    if(mode==7)nativeSupport=false;
}
static void collect(void *,Q::RunningObservation &out,const std::function<bool()> &stop){
    ++queries;observeBudget();assert(!stop());
    if(mode==1)return;
    if(mode==2)@throw [NSException exceptionWithName:@"fixture" reason:@"provider" userInfo:nil];
    if(mode==3)throw std::runtime_error("fixture");
    if(mode==4){callerStop=A::Code::Cancelled;return;}
    if(mode==5){licensed=false;return;}
    probeNative(stop);
    for(int i=0;i<2;++i){
        Q::Running r;r.kind=Q::Kind::Application;r.before={i?"test.second":"test.fixture",12+i,100};r.after=r.before;
        r.executableName="Runner";r.registeredBefore=r.registeredAfter=r.observedBefore=r.observedAfter="/private/Fixture.app/Runner";
        assert(out.rows.add(r));
    }
}
TLinkAppQueryProvider TLinkDarwinAppQueryProvider(){TLinkAppQueryProvider provider;provider.runningSupport=Q::Support::Reported;provider.running=collect;return provider;}
namespace TLinkJSSDK { namespace App { namespace Darwin {
Code support(Operation){++supportChecks;return nativeSupport&&supportChecks!=supportFailAt?Code::OK:Code::Unsupported;}
Code readInfo(const std::string &bundleId,Info &out,const std::function<bool()> &stop){
    ++infoQueries;observeBudget();if(stop())return Code::Cancelled;
    if(mode==2)@throw [NSException exceptionWithName:@"fixture" reason:@"metadata" userInfo:nil];
    if(mode==3)throw std::runtime_error("fixture");
    if(mode==4){callerStop=Code::Cancelled;return Code::OK;}
    if(mode==5){licensed=false;return Code::OK;}
    probeNative(stop);
    out.bundleId=bundleId;out.name={true,"Fixture"};out.shortVersion={true,"1.2"};return Code::OK;
}
Code readState(const std::string &bundleId,State &out,const std::function<bool()> &stop){
    ++stateQueries;observeBudget();if(stop())return Code::Cancelled;
    if(mode==2)@throw [NSException exceptionWithName:@"fixture" reason:@"state" userInfo:nil];
    if(mode==3)throw std::runtime_error("fixture");
    if(mode==4){callerStop=Code::Cancelled;return Code::OK;}
    if(mode==5){licensed=false;return Code::OK;}
    probeNative(stop);
    out.bundleId=bundleId;out.runningObserved=mode!=1;out.pid=out.runningObserved?12:0;return Code::OK;
}
Code readList(size_t limit,Catalog &out,const std::function<bool()> &stop){
    ++listQueries;observeBudget();assert(limit>=1&&limit<=64);if(stop())return Code::Cancelled;
    if(mode==2)@throw [NSException exceptionWithName:@"fixture" reason:@"catalog" userInfo:nil];
    if(mode==3)throw std::runtime_error("fixture");
    if(mode==4){callerStop=Code::Cancelled;return Code::OK;}
    if(mode==5){licensed=false;return Code::OK;}
    probeNative(stop);
    out={};if(mode!=1)out.bundles={"test.fixture"};return Code::OK;
}
}}}
// Generated from the current production registration blocks, not predecessors.
#include "SDKAppRootRegistration.inc"
#include "SDKAppTrollRegistration.inc"
static NSDictionary *query(const A::ProviderPtr &provider,id options=@{@"limit":@64}){
    return A::invoke(options,provider,[]{return callerStop;});
}
int main(){@autoreleasepool{
    assert(!queries&&!infoQueries&&!stateQueries&&!listQueries&&!licenseCalls&&!supportChecks&&!cachedCalls&&!livePolls&&!guardCreations); // Registration never probes apps.
    TLinkRegisterSDKAppRunningRoot();
    auto provider=A::nativeProvider("rootfull","native","fixture-direct");assert(provider);
    auto installed=A::endpointSnapshot();assert(installed->authorizeFrontmost&&installed->frontmostSupport&&installed->frontmost);
    foregroundLicensed=false;assert(installed->authorizeFrontmost()==A::Code::LicenseRequired);foregroundLicensed=true;
    assert(installed->authorizeFrontmost()==A::Code::OK);
    NSDictionary *catalog=A::invokeList(@{@"limit":@1},provider,[]{return callerStop;});
    assert([catalog[@"ok"] boolValue]&&[catalog[@"value"][@"items"] count]==1&&listQueries==1);
    assert([catalog[@"value"][@"items"][0] count]==1&&!catalog[@"raw"]&&!catalog[@"parts"]&&![catalog[@"value"][@"complete"] boolValue]);
    for(id options in @[@{},@{@"limit":@YES},@{@"limit":@65},@{@"limit":@1,@"includeInfo":@YES},
        @{@"limit":[NSDecimalNumber decimalNumberWithString:@"1.000000000000000001"]},NSNull.null])
        assert([A::invokeList(options,provider,[]{return callerStop;})[@"code"] isEqual:@"invalid_argument"]);
    assert(listQueries==1);listLicensed=false;
    assert([A::invokeList(@{@"limit":@1},provider,[]{return callerStop;})[@"code"] isEqual:@"license_required"]&&listQueries==1);listLicensed=true;
    mode=1;catalog=A::invokeList(@{@"limit":@1},provider,[]{return callerStop;});mode=0;
    assert([catalog[@"ok"] boolValue]&&[catalog[@"value"][@"items"] count]==0&&![catalog[@"value"][@"complete"] boolValue]);
    {auto parent=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(5),32);TLinkNativeBudgetScope scope(parent);
        assert([A::invokeList(@{@"limit":@1},provider,[]{return callerStop;})[@"code"] isEqual:@"output_limit"]);assert(TLinkCurrentNativeBudget()==parent);}
    NSDictionary *state=A::invokeState(@"test.fixture",provider,[]{return callerStop;});
    assert([state[@"ok"] boolValue]&&[state[@"value"][@"running"] boolValue]&&[state[@"value"][@"pid"] intValue]==12&&stateQueries==1);
    assert(!state[@"raw"]&&!state[@"parts"]&&!state[@"value"][@"path"]&&![state[@"value"][@"complete"] boolValue]);
    for(id bid in @[@1,@YES,@{},NSNull.null,@"../fixture",@"test..fixture",@"test.é"])
        assert([A::invokeState(bid,provider,[]{return callerStop;})[@"code"] isEqual:@"invalid_argument"]);
    assert(stateQueries==1);stateLicensed=false;
    assert([A::invokeState(@"test.fixture",provider,[]{return callerStop;})[@"code"] isEqual:@"license_required"]&&stateQueries==1);stateLicensed=true;
    mode=1;state=A::invokeState(@"test.fixture",provider,[]{return callerStop;});mode=0;
    assert([state[@"ok"] boolValue]&&state[@"value"][@"running"]==NSNull.null&&state[@"value"][@"pid"]==NSNull.null);
    NSDictionary *metadata=A::invokeInfo(@"test.fixture",provider,[]{return callerStop;});
    assert([metadata[@"ok"] boolValue]&&[metadata[@"value"][@"schema"] isEqual:@"app_info_v2"]&&infoQueries==1);
    assert(metadata[@"value"][@"bundleVersion"]==NSNull.null&&!metadata[@"raw"]&&!metadata[@"parts"]&&!metadata[@"value"][@"state"]);
    for(id bid in @[@1,@YES,@{},NSNull.null,@"../fixture",@"test..fixture",@"test.é"])
        assert([A::invokeInfo(bid,provider,[]{return callerStop;})[@"code"] isEqual:@"invalid_argument"]);
    assert(infoQueries==1);
    infoLicensed=false;assert([A::invokeInfo(@"test.fixture",provider,[]{return callerStop;})[@"code"] isEqual:@"license_required"]&&infoQueries==1);
    assert(provider->availability()==A::Code::OK);infoLicensed=true;
    {auto parent=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(5),32);TLinkNativeBudgetScope scope(parent);
        assert([A::invokeInfo(@"test.fixture",provider,[]{return callerStop;})[@"code"] isEqual:@"output_limit"]);assert(TLinkCurrentNativeBudget()==parent);}
    {auto parent=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(5),32);TLinkNativeBudgetScope scope(parent);
        assert([A::invokeState(@"test.fixture",provider,[]{return callerStop;})[@"code"] isEqual:@"output_limit"]);assert(TLinkCurrentNativeBudget()==parent);}
    NSDictionary *reply=query(provider,@{@"limit":@1});
    assert([reply[@"ok"] boolValue]&&queries==1&&[reply[@"value"][@"items"] count]==1);
    assert([reply[@"value"][@"truncated"] boolValue]&&![reply[@"value"][@"complete"] boolValue]);
    assert(!reply[@"raw"]&&!reply[@"parts"]&&!reply[@"value"][@"items"][0][@"path"]);
    assert([reply[@"value"][@"items"][0][@"state"] isEqual:@"unknown"]);
    const unsigned before=queries;
    for(id options in @[@{},@{@"limit":@YES},@{@"limit":@1,@"raw":@25},@{@"limit":@65},@{@"limit":@1.5},
        @{@"limit":[NSDecimalNumber decimalNumberWithString:@"1.000000000000000001"]},NSNull.null])
        assert([query(provider,options)[@"code"] isEqual:@"invalid_argument"]);
    assert(queries==before);
    {auto parent=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(5),32);TLinkNativeBudgetScope scope(parent);
        assert([query(provider)[@"code"] isEqual:@"output_limit"]);assert(TLinkCurrentNativeBudget()==parent);}
    {auto parent=std::make_shared<TLinkNativeBudget>(nullptr,1,32768);TLinkNativeBudgetScope scope(parent);
        const unsigned old=queries;assert([query(provider)[@"code"] isEqual:@"timeout"]&&queries==old);}
    for(unsigned fault:{2u,3u,4u,5u}){
        mode=fault;callerStop=A::Code::OK;licensed=true;reply=query(provider);
        assert([reply[@"code"] isEqual:fault==4?@"cancelled":fault==5?@"license_required":@"backend_unavailable"]);
        assert(!Q::pending()&&!Q::bindingPending()&&!TLinkCurrentNativeBudget());
    }
    for(unsigned fault:{2u,3u,4u,5u}){
        mode=fault;callerStop=A::Code::OK;licensed=true;
        metadata=A::invokeInfo(@"test.fixture",provider,[]{return callerStop;});
        assert([metadata[@"code"] isEqual:fault==4?@"cancelled":fault==5?@"license_required":@"backend_unavailable"]);
        assert(!Q::pending()&&!Q::bindingPending()&&!TLinkCurrentNativeBudget());
    }
    for(unsigned fault:{2u,3u,4u,5u}){
        mode=fault;callerStop=A::Code::OK;licensed=true;
        state=A::invokeState(@"test.fixture",provider,[]{return callerStop;});
        assert([state[@"code"] isEqual:fault==4?@"cancelled":fault==5?@"license_required":@"backend_unavailable"]);
        assert(!Q::pending()&&!Q::bindingPending()&&!TLinkCurrentNativeBudget());
    }
    for(unsigned fault:{2u,3u,4u,5u}){
        mode=fault;callerStop=A::Code::OK;licensed=true;
        catalog=A::invokeList(@{@"limit":@1},provider,[]{return callerStop;});
        assert([catalog[@"code"] isEqual:fault==4?@"cancelled":fault==5?@"license_required":@"backend_unavailable"]);
        assert(!Q::pending()&&!Q::bindingPending()&&!TLinkCurrentNativeBudget());
    }
    licensed=true;callerStop=A::Code::OK;mode=1;reply=query(provider);
    assert([reply[@"ok"] boolValue]&&![reply[@"value"][@"complete"] boolValue]&&[reply[@"value"][@"items"] count]==0);
    TLinkRegisterSDKAppRunningRoot();assert([query(provider)[@"code"] isEqual:@"context_changed"]);
    NSString *root=[NSTemporaryDirectory() stringByAppendingPathComponent:NSUUID.UUID.UUIDString];
    @try{
        [[NSFileManager defaultManager] createDirectoryAtPath:root withIntermediateDirectories:YES attributes:nil error:nil];
        NSDictionary *manifest=@{@"name":@"App fixture",@"runtime":@"javascriptcore",@"apiVersion":@2,@"entry":@"main.js",
            @"coordinateSpace":@"native-pixels",@"execution":@"auto",@"profile":@"rich",@"requiredCapabilities":@[@"app.running",@"app.info",@"app.state",@"app.list",@"wait.app"],@"optionalCapabilities":@[]};
        [[NSJSONSerialization dataWithJSONObject:manifest options:0 error:nil] writeToFile:[root stringByAppendingPathComponent:@"manifest.json"] atomically:YES];
        [@"this.reply=device.app.running({limit:1}); this.metadata=device.app.info('test.fixture'); this.state=device.app.state('test.fixture'); this.catalog=device.app.list({limit:1}); this.invalid=device.app.running({limit:true}); this.wait=device.wait.app('test.fixture',{timeoutMs:0});" writeToFile:[root stringByAppendingPathComponent:@"main.js"] atomically:YES encoding:NSUTF8StringEncoding error:nil];
        NSError *error=nil;TLinkJSManifest *bundle=[TLinkJSManifest openBundle:root error:&error];assert(bundle);
        for(NSString *platform in @[@"rootfull",@"trollstore"]){
            if([platform isEqual:@"rootfull"])TLinkRegisterSDKAppRunningRoot();else TLinkRegisterSDKAppRunningTroll();
            mode=0;licensed=true;const unsigned initial=queries,initialInfo=infoQueries,initialState=stateQueries,initialList=listQueries;JSContext *context=[JSContext new];
            assert(TLinkJSSDKRun(context,bundle,platform,@"native",@"fixture",^NSString *{return nil;},
                ^(NSString *level,NSString *message){(void)level;(void)message;},^BOOL{return YES;}));
            assert([context[@"reply"][@"ok"] toBool]&&queries==initial+1&&[[context[@"invalid"][@"code"] toString] isEqual:@"invalid_argument"]);
            assert([context[@"metadata"][@"ok"] toBool]&&infoQueries==initialInfo+1&&[context[@"metadata"][@"value"][@"bundleVersion"] isNull]);
            assert([context[@"state"][@"ok"] toBool]&&[context[@"state"][@"value"][@"running"] toBool]&&stateQueries==initialState+2);
            assert([context[@"wait"][@"ok"] toBool]&&[context[@"wait"][@"value"][@"attempts"] toInt32]==1);
            assert([context[@"catalog"][@"ok"] toBool]&&listQueries==initialList+1);
            JSValue *late=[context[@"device"][@"app"] invokeMethod:@"running" withArguments:@[]];
            assert([[late[@"code"] toString] isEqual:@"cancelled"]&&queries==initial+1);
            JSValue *lateInfo=[context[@"device"][@"app"] invokeMethod:@"info" withArguments:@[@"test.fixture"]];
            assert([[lateInfo[@"code"] toString] isEqual:@"cancelled"]&&infoQueries==initialInfo+1);
            JSValue *lateState=[context[@"device"][@"app"] invokeMethod:@"state" withArguments:@[@"test.fixture"]];
            assert([[lateState[@"code"] toString] isEqual:@"cancelled"]&&stateQueries==initialState+2);
            JSValue *lateWait=[context[@"device"][@"wait"] invokeMethod:@"app" withArguments:@[@"test.fixture"]];
            assert([[lateWait[@"code"] toString] isEqual:@"cancelled"]&&stateQueries==initialState+2);
            JSValue *lateList=[context[@"device"][@"app"] invokeMethod:@"list" withArguments:@[]];
            assert([[lateList[@"code"] toString] isEqual:@"cancelled"]&&listQueries==initialList+1);
            if([platform isEqual:@"rootfull"]){
                infoLicensed=false;JSContext *infoDenied=[JSContext new];
                assert(!TLinkJSSDKRun(infoDenied,bundle,platform,@"native",@"info-denied",^NSString *{return nil;},
                    ^(NSString *level,NSString *message){(void)level;(void)message;},^BOOL{return YES;}));
                assert(infoDenied.exception&&[infoDenied[@"reply"] isUndefined]&&queries==initial+1&&infoQueries==initialInfo+1);infoLicensed=true;
                stateLicensed=false;JSContext *stateDenied=[JSContext new];
                assert(!TLinkJSSDKRun(stateDenied,bundle,platform,@"native",@"state-denied",^NSString *{return nil;},
                    ^(NSString *level,NSString *message){(void)level;(void)message;},^BOOL{return YES;}));
                assert(stateDenied.exception&&[stateDenied[@"reply"] isUndefined]&&stateQueries==initialState+2);stateLicensed=true;
                listLicensed=false;JSContext *listDenied=[JSContext new];
                assert(!TLinkJSSDKRun(listDenied,bundle,platform,@"native",@"list-denied",^NSString *{return nil;},
                    ^(NSString *level,NSString *message){(void)level;(void)message;},^BOOL{return YES;}));
                assert(listDenied.exception&&[listDenied[@"reply"] isUndefined]&&listQueries==initialList+1);listLicensed=true;
            }
            licensed=false;JSContext *denied=[JSContext new];
            assert(!TLinkJSSDKRun(denied,bundle,platform,@"native",@"denied",^NSString *{return nil;},
                ^(NSString *level,NSString *message){(void)level;(void)message;},^BOOL{return YES;}));
            assert(denied.exception&&[denied[@"reply"] isUndefined]&&queries==initial+1);licensed=true;
        }
        TLinkRegisterSDKAppRunningRoot();const unsigned initial=queries;
        nativeSupport=false;const unsigned initialInfo=infoQueries,initialState=stateQueries;
        JSContext *missing=[JSContext new];
        assert(!TLinkJSSDKRun(missing,bundle,@"rootfull",@"native",@"missing-classes",^NSString *{return nil;},
            ^(NSString *level,NSString *message){(void)level;(void)message;},^BOOL{return YES;}));
        assert(missing.exception&&[missing[@"reply"] isUndefined]&&queries==initial&&infoQueries==initialInfo&&stateQueries==initialState);
        nativeSupport=true;
        NSDictionary *feature=TLinkJSSDKCapabilities(@"rootfull",@"helper")[@"features"][@"app.running"];
        assert([feature[@"apiAvailable"] boolValue]&&![feature[@"backendAvailable"] boolValue]&&[feature[@"qualification"] isEqual:@"not_run"]);
        assert(![TLinkJSSDKCapabilities(@"rootfull",@"helper")[@"features"][@"app.info"][@"backendAvailable"] boolValue]);
        assert(![TLinkJSSDKCapabilities(@"rootfull",@"helper")[@"features"][@"app.state"][@"backendAvailable"] boolValue]);
        assert(![TLinkJSSDKCapabilities(@"rootfull",@"helper")[@"features"][@"app.list"][@"backendAvailable"] boolValue]);
        JSContext *helper=[JSContext new];
        assert(!TLinkJSSDKRun(helper,bundle,@"rootfull",@"helper",@"no-app-rpc",^NSString *{return nil;},
            ^(NSString *level,NSString *message){(void)level;(void)message;},^BOOL{return YES;}));
        assert(helper.exception&&[helper[@"reply"] isUndefined]&&queries==initial);
        [@"throw new Error('fixture');" writeToFile:[root stringByAppendingPathComponent:@"main.js"] atomically:YES encoding:NSUTF8StringEncoding error:nil];
        TLinkJSManifest *throwing=[TLinkJSManifest openBundle:root error:&error];assert(throwing);
        JSContext *failed=[JSContext new];
        assert(!TLinkJSSDKRun(failed,throwing,@"rootfull",@"native",@"entry-error",^NSString *{return nil;},
            ^(NSString *level,NSString *message){(void)level;(void)message;},^BOOL{return YES;}));
        assert(failed.exception&&queries==initial);
    }@finally{[[NSFileManager defaultManager] removeItemAtPath:root error:nil];}
    assert(!Q::pending()&&!Q::bindingPending()&&!TLinkCurrentNativeBudget());
    // Inspect real native child budget creation without wall-clock sleeps.
    TLinkRegisterSDKAppRunningRoot();const auto deadlineProvider=A::nativeProvider("rootfull","native","fixture-deadline");
    licensed=true;callerStop=A::Code::OK;mode=0;
    auto verifyDeadline=[&](auto call,uint64_t ceilingNs){
        const uint64_t started=TLinkNativeNowNs();observedBudgetDeadline=0;
        assert([call()[@"ok"] boolValue]);const uint64_t finished=TLinkNativeNowNs();
        assert(observedBudgetDeadline>=started+ceilingNs&&observedBudgetDeadline<=finished+ceilingNs&&!TLinkCurrentNativeBudget());
    };
    auto bulkRunning=[&]{return query(deadlineProvider);};
    auto bulkList=[&]{return A::invokeList(@{@"limit":@1},deadlineProvider,[]{return callerStop;});};
    auto targetedInfo=[&]{return A::invokeInfo(@"test.fixture",deadlineProvider,[]{return callerStop;});};
    auto targetedState=[&]{return A::invokeState(@"test.fixture",deadlineProvider,[]{return callerStop;});};
    verifyDeadline(bulkRunning,2000000000ULL);verifyDeadline(bulkList,2000000000ULL);
    verifyDeadline(targetedInfo,500000000ULL);verifyDeadline(targetedState,500000000ULL);
    {auto parent=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(1.0),32768);TLinkNativeBudgetScope scope(parent);
        assert([bulkRunning()[@"ok"] boolValue]&&observedBudgetDeadline==parent->deadline()&&TLinkCurrentNativeBudget()==parent);
        assert([bulkList()[@"ok"] boolValue]&&observedBudgetDeadline==parent->deadline()&&TLinkCurrentNativeBudget()==parent);}
    assert(!TLinkCurrentNativeBudget()&&!Q::pending()&&!Q::bindingPending());
    // Real registration/adapters on both platforms: per-operation full support
    // and cached policy activation are bounded independent of callback count.
    const std::string platforms[]{"rootfull","trollstore"};
    for(const auto &platform:platforms){
        if(platform=="rootfull")TLinkRegisterSDKAppRunningRoot();else TLinkRegisterSDKAppRunningTroll();
        const auto p=A::nativeProvider(platform,"native",platform=="rootfull"?"fixture-workload":"42:1");assert(p);
        const A::Stop allowed=[]{return callerStop;};
        const std::function<NSDictionary *()> calls[]{
            [&]{return query(p,@{@"limit":@1});},
            [&]{return A::invokeList(@{@"limit":@1},p,allowed);},
            [&]{return A::invokeInfo(@"test.fixture",p,allowed);},
            [&]{return A::invokeState(@"test.fixture",p,allowed);}
        };
        NSArray *schemas=@[@"app_running_v2",@"app_list_v2",@"app_info_v2",@"app_state_v2"];
        for(NSUInteger i=0;i<schemas.count;++i){
            mode=0;nativeSupport=true;licensed=true;workloadChecks=0;
            NSDictionary *baseline=calls[i]();assert([baseline[@"ok"] boolValue]);
            const unsigned full=licenseCalls,cached=cachedCalls,support=supportChecks,live=livePolls;
            workloadChecks=i<2?4096:512;
            NSDictionary *heavy=calls[i]();
            assert([heavy[@"ok"] boolValue]&&[heavy[@"value"][@"schema"] isEqual:schemas[i]]);
            assert(supportChecks==support+4&&cachedCalls==cached+4&&licenseCalls==full);
            assert(livePolls>=live+workloadChecks+4);
            NSMutableDictionary *a=[baseline[@"value"] mutableCopy],*b=[heavy[@"value"] mutableCopy];
            [a removeObjectsForKeys:@[@"startedMonoMs",@"completedMonoMs"]];
            [b removeObjectsForKeys:@[@"startedMonoMs",@"completedMonoMs"]];
            assert([a isEqualToDictionary:b]);
            workloadChecks=0;
            // Transient revocation observed by an inner callback must remain
            // latched even when the provider recovers before returning data.
            mode=6;NSDictionary *revoked=calls[i]();
            assert(![revoked[@"ok"] boolValue]&&[revoked[@"code"] isEqual:@"license_required"]&&!revoked[@"value"]&&licensed);
            // A support change during observation must prevent publication.
            mode=7;NSDictionary *unsupported=calls[i]();
            assert(![unsupported[@"ok"] boolValue]&&[unsupported[@"code"] isEqual:@"unsupported"]&&!unsupported[@"value"]);
            mode=0;nativeSupport=true;
            // Independently fail the pre- and post-serialization support
            // rejoin; a boxed result must never escape these boundaries.
            for(unsigned offset:{3u,4u}){
                supportFailAt=supportChecks+offset;
                NSDictionary *failed=calls[i]();
                assert(![failed[@"ok"] boolValue]&&[failed[@"code"] isEqual:@"unsupported"]&&!failed[@"value"]);
                assert(supportChecks==supportFailAt);supportFailAt=0;
            }
            for(unsigned offset:{3u,4u}){
                cachedFailAt=cachedCalls+offset;
                NSDictionary *failed=calls[i]();
                assert(![failed[@"ok"] boolValue]&&[failed[@"code"] isEqual:@"license_required"]&&!failed[@"value"]);
                assert(cachedCalls==cachedFailAt);cachedFailAt=0;
            }
            assert(!TLinkCurrentNativeBudget()&&!Q::pending()&&!Q::bindingPending());
        }
    }
    puts("SDK v2 app Foundation/JSCore and current Root/Troll registration fixtures PASS; bounded workload support/cached authority, live revocation and exact publication rejoin; helper unsupported, device unqualified.");
}return 0;}
