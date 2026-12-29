#include "../shared/TLinkAppQueriesJS.h"
#include "../shared/jsruntime/TLinkJSAppInfoDarwin.h"
#include "../shared/jsruntime/TLinkJSAppStateDarwin.h"
#include "../shared/TLinkFrameLifecycle.h"
#include "../shared/TLinkRootfullLicensePolicy.h"
#include "../shared/TLinkLicenseVerifier.h"
#include "../shared/jsruntime/TLinkJSAppCachedAuthority.h"
#include "../pccontrol/TLinkTaskContext.h"
#include "../pccontrol/jsruntime/TLinkJSNativeRequest.h"
#include "../pccontrol/jsruntime/TLinkJSNativeResponse.h"
#include <cassert>
#include <cstdio>
static bool licenseAllowed=true;
static unsigned licenseCalls=0,providerCalls=0;
static std::function<void()> licenseHook,providerHook;
BOOL TLinkRootfullLicenseTaskAllowed(NSInteger task,NSString **error){(void)error;assert(task==25);++licenseCalls;if(licenseHook)licenseHook();return licenseAllowed;}
BOOL TLinkLicenseFeatureAllowed(NSString *feature,NSString **error){(void)error;assert([feature isEqual:@"automation"]);++licenseCalls;if(licenseHook)licenseHook();return licenseAllowed;}
// This fixture exercises the independent A2 legacy JS/native route. It must
// never instantiate or invoke the SDK-v2-only direct authorization guard.
BOOL TLinkLicenseCachedAutomationAllowed(void){assert(false&&"legacy route entered direct cached authority");return NO;}
BOOL TLinkRootfullLicenseCachedAutomationTaskAllowed(NSInteger task){(void)task;assert(false&&"legacy route entered direct Root authority");return NO;}
TLinkLicenseAutomationAuthorization TLinkLicenseAutomationAuthorizationForOwner(NSString *owner){(void)owner;assert(false&&"legacy route entered owner guard");return nil;}
static void running(void *,TLinkAppQueries::RunningObservation &out,const std::function<bool()> &stop){
    ++providerCalls;assert(TLinkCurrentNativeBudget());if(providerHook)providerHook();
    TLinkAppQueries::Running r;r.kind=TLinkAppQueries::Kind::Application;r.before={"test.fixture",12,100};r.after=r.before;
    r.executableName="Fixture";r.registeredBefore=r.registeredAfter=r.observedBefore=r.observedAfter="/private/test.app/Fixture";
    assert(out.rows.add(r));(void)stop();
}
TLinkAppQueryProvider TLinkDarwinAppQueryProvider(void){TLinkAppQueryProvider p;p.runningSupport=TLinkAppQueries::Support::Reported;p.running=running;return p;}
namespace TLinkJSSDK { namespace App { namespace Darwin {
Code readInfo(const std::string &,Info &,const std::function<bool()> &){return Code::Unsupported;}
Code readState(const std::string &,State &,const std::function<bool()> &){return Code::Unsupported;}
Code readList(size_t,Catalog &,const std::function<bool()> &){return Code::Unsupported;}
Code support(Operation){return Code::OK;}
}}}
#include "../pccontrol/jsruntime/TLinkAppQueriesRoot.inc"
@interface TLinkFixtureAppSession:NSObject
@property(nonatomic,copy) NSString *sessionId;
@property(nonatomic,assign) NSInteger currentRun;
@property(nonatomic,assign) uint64_t frameRunGeneration;
@property(nonatomic,assign) BOOL frameRunOpen;
@property(nonatomic,assign) BOOL stopRequested;
@end
@implementation TLinkFixtureAppSession
@end
// Root and TrollStore use different production session classes. Rename only
// the fixture's TS class, not the owner/run/generation implementation.
#define TLinkScriptSession TLinkFixtureAppSession
#include "AppQueryOwnerUnderTest.inc"
#include "../stream-app/streamd/TLinkAppQueriesTroll.inc"
#undef TLinkScriptSession
@interface TLinkFixtureQueryBridge:NSObject
@property(nonatomic,weak) id host;
- (TLinkJSNativeResponse *)execute:(TLinkJSNativeRequest *)request context:(TLinkTaskExecutionContext *)context;
@end
@implementation TLinkFixtureQueryBridge
- (TLinkJSNativeResponse *)execute:(TLinkJSNativeRequest *)request context:(TLinkTaskExecutionContext *)context{
    NSString *method=request.method;NSArray *args=request.arguments;
#include "AppQueryRootDispatchUnderTest.inc"
    return [TLinkJSNativeResponse responseWithValue:TLinkAppQueryFailure(@"unexpected_fixture_method")];
}
@end
@interface TLinkFixtureQueryActor:NSObject<TLinkAppQueryActor>
@property(nonatomic,assign) BOOL running;
@property(nonatomic,copy) NSString *runId;
@property(nonatomic,assign) BOOL aborted;
@property(nonatomic,strong) TLinkTaskExecutionContext *taskContext;
@property(nonatomic,strong) TLinkFixtureQueryBridge *bridge;
- (NSDictionary *)executeNativeRequest:(NSString *)method arguments:(NSArray *)arguments;
@end
@implementation TLinkFixtureQueryActor
- (BOOL)isAborted{return self.aborted;}
- (NSDictionary *)executeNativeRequest:(NSString *)method arguments:(NSArray *)arguments{
    TLinkJSNativeRequest *request=[[TLinkJSNativeRequest alloc] initWithMethod:method arguments:arguments];
    return [self.bridge execute:request context:self.taskContext].value;
}
@end
@protocol TLinkFixtureQueryExport<JSExport>
- (NSDictionary *)listRunningApps:(JSValue *)options;
JSExportAs(canHandleURL,- (NSDictionary *)canHandleURL:(JSValue *)url options:(JSValue *)options);
@end
@interface TLinkFixtureQueryDevice:NSObject<TLinkFixtureQueryExport>
@property(nonatomic,weak) TLinkFixtureQueryActor *runtime;
@property(nonatomic,copy) NSString *appQueryRunId;
@end
@implementation TLinkFixtureQueryDevice
#include "AppQueryRootJSUnderTest.inc"
@end
static TLinkTaskExecutionContext *context(){TLinkTaskExecutionContext *c=[TLinkTaskExecutionContext new];
    c.cancellationToken=[TLinkCancellationToken new];c.defaultTimeoutSeconds=5;c.defaultMaxOutputBytes=65536;return c;}
static void assertFailure(NSDictionary *reply,NSString *error,unsigned line){
    const bool matched=![reply[@"ok"] boolValue]&&[reply[@"error"] isEqual:error];
    if(!matched){
        fprintf(stderr,"A2b2 binding line %u: expected ok=false error=%s, actual ok=%s error=%s status=%s\n",
            line,error.UTF8String,[[reply[@"ok"] description] UTF8String]?:"<missing>",
            [[reply[@"error"] description] UTF8String]?:"<missing>",[[reply[@"query"][@"status"] description] UTF8String]?:"<missing>");
        fflush(stderr);
    }
    assert(matched);
}
#define failed(reply,error) assertFailure((reply),(error),__LINE__)
static NSDictionary *eval(JSContext *js,NSString *code){JSValue *value=[js evaluateScript:code];assert(!js.exception);return [value toDictionary];}
static JSContext *troll(TLinkFixtureAppSession *session){
    JSContext *context=[JSContext new];JSValue *device=[JSValue valueWithNewObjectInContext:context];__weak TLinkFixtureAppSession *weakSession=session;
    NSInteger appQueryRun=session.currentRun;uint64_t appQueryGeneration=session.frameRunGeneration;
    NSString *appQuerySession=[session.sessionId copy];
#include "AppQueryTrollJSUnderTest.inc"
    context[@"device"]=device;return context;
}
int main(){@autoreleasepool{
    TLinkFixtureQueryActor *actor=[TLinkFixtureQueryActor new];actor.running=YES;actor.runId=@"run-A";actor.taskContext=context();
    actor.bridge=[TLinkFixtureQueryBridge new];actor.bridge.host=actor;
    TLinkFixtureQueryDevice *device=[TLinkFixtureQueryDevice new];device.runtime=actor;device.appQueryRunId=actor.runId;
    JSContext *js=[JSContext new];js[@"device"]=device;
    assert([[[js evaluateScript:@"typeof device.appQueryRunId"] toString] isEqual:@"undefined"]);
    NSDictionary *reply=eval(js,@"device.listRunningApps({limit:1})");assert([reply[@"ok"] boolValue]&&[reply[@"query"][@"items"] count]==1);
    {TLinkAppQueries::BindingAdmission a,b;const unsigned before=licenseCalls;failed(eval(js,@"device.listRunningApps()"),@"app_query_busy");assert(licenseCalls==before);}
    reply=eval(js,@"device.canHandleURL('DEMO://host/path?secret=value')");assert([reply[@"ok"] boolValue]&&[reply[@"query"][@"status"] isEqual:@"unsupported"]&&reply[@"query"][@"canHandle"]==NSNull.null);
    for(NSString *script in @[@"device.listRunningApps([])",@"device.listRunningApps(function(){})",@"device.listRunningApps({limit:true})",
        @"device.listRunningApps({limit:0})",@"device.listRunningApps({limit:65})",@"device.listRunningApps({limit:1.5})",@"device.listRunningApps({limit:NaN})",
        @"device.listRunningApps({limit:1,extra:1})",@"device.listRunningApps({limit:{valueOf:function(){throw 1;}}})",
        @"device.canHandleURL(1)",@"device.canHandleURL('demo:bad%xx')",@"device.canHandleURL('demo:é')"]){
        const unsigned n=providerCalls;failed(eval(js,script),@"app_query_invalid_request");assert(providerCalls==n);
    }
    const unsigned before=providerCalls;licenseAllowed=false;failed(eval(js,@"device.listRunningApps()"),@"app_query_license_required");assert(providerCalls==before);licenseAllowed=true;
    licenseHook=[]{throw 1;};failed(eval(js,@"device.listRunningApps()"),@"app_query_failed");licenseHook={};assert(!TLinkAppQueries::bindingPending());
    licenseHook=[]{[NSException raise:@"fixture" format:@"license callback"];};failed(eval(js,@"device.listRunningApps()"),@"app_query_failed");licenseHook={};assert(!TLinkAppQueries::bindingPending());
    licenseHook=[actor]{actor.runId=@"run-B";};failed(eval(js,@"device.listRunningApps()"),@"app_query_cancelled");licenseHook={};assert(providerCalls==before);
    actor.runId=@"run-A";providerHook=[actor]{[actor.taskContext.cancellationToken cancel];};failed(eval(js,@"device.listRunningApps()"),@"app_query_cancelled");providerHook={};actor.taskContext=context();
    // A getter cannot move the old device object's request into a new run.
    js[@"replaceRun"]=^{actor.runId=@"run-B";};failed(eval(js,@"device.listRunningApps({get limit(){replaceRun();return 1;}})"),@"app_query_cancelled");actor.runId=@"run-A";
    actor.taskContext=nil;failed(eval(js,@"device.listRunningApps()"),@"app_query_context_missing");actor.taskContext=context();
    {auto parent=std::make_shared<TLinkNativeBudget>(nullptr,1,65536);[actor.taskContext setNativeBudget:parent];failed(eval(js,@"device.listRunningApps()"),@"app_query_timeout");[actor.taskContext setNativeBudget:TLinkNativeBudgetPtr{}];}
    {auto parent=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(5),32);[actor.taskContext setNativeBudget:parent];failed(eval(js,@"device.listRunningApps()"),@"app_query_response_too_large");[actor.taskContext setNativeBudget:TLinkNativeBudgetPtr{}];}
    TLinkFixtureAppSession *session=[TLinkFixtureAppSession new];session.sessionId=@"fixture-session";session.currentRun=1;session.frameRunGeneration=2;session.frameRunOpen=YES;
    JSContext *ts=troll(session);reply=eval(ts,@"device.listRunningApps()" );assert([reply[@"ok"] boolValue]);
    licenseAllowed=false;failed(eval(ts,@"device.listRunningApps()"),@"app_query_license_required");licenseAllowed=true;
    licenseHook=[session]{++session.frameRunGeneration;};failed(eval(ts,@"device.listRunningApps()"),@"app_query_cancelled");licenseHook={};
    const unsigned old=providerCalls;failed(eval(ts,@"device.listRunningApps()"),@"app_query_cancelled");assert(providerCalls==old);
    ts=troll(session);providerHook=[session]{session.stopRequested=YES;};failed(eval(ts,@"device.listRunningApps()"),@"app_query_cancelled");providerHook={};session.stopRequested=NO;
    ts=troll(session);providerHook=[session]{session.currentRun=2;};failed(eval(ts,@"device.listRunningApps()"),@"app_query_cancelled");providerHook={};
    ts=troll(session);reply=eval(ts,@"device.canHandleURL('demo:private')");assert([reply[@"query"][@"status"] isEqual:@"unsupported"]);
    {auto parent=std::make_shared<TLinkNativeBudget>(nullptr,1,65536);TLinkNativeBudgetScope scope(parent);failed(eval(ts,@"device.listRunningApps()"),@"app_query_timeout");assert(TLinkCurrentNativeBudget()==parent);}
    {auto parent=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(5),32);TLinkNativeBudgetScope scope(parent);failed(eval(ts,@"device.listRunningApps()"),@"app_query_response_too_large");assert(TLinkCurrentNativeBudget()==parent);}
    session.frameRunOpen=NO;failed(eval(ts,@"device.listRunningApps()"),@"app_query_cancelled");session.frameRunOpen=YES;
    licenseHook=[session]{session.sessionId=@"different-session";};failed(eval(ts,@"device.listRunningApps()"),@"app_query_cancelled");licenseHook={};
    assert(!sTLinkFrameRequestOwner&&!TLinkCurrentNativeBudget()&&!TLinkAppQueries::pending()&&!TLinkAppQueries::bindingPending());
    puts("A2b2 Foundation/JSCore passed: current Root/Troll JS and native dispatch/actor/license adapters, pinned pre-getter run/generation, denied/stopped/stale bindings, parent deadline/output and TLS/admission restoration. Provider/license doubled; Apple package/device qualification remains outstanding.");
}}
