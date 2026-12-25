#include "../shared/TLinkClipboardMetadataBindings.h"
#include "../shared/TLinkFrameLifecycle.h"
#include "../shared/TLinkRootfullLicensePolicy.h"
#include "../shared/TLinkLicenseVerifier.h"
#include "../pccontrol/TLinkTaskContext.h"
#include "../pccontrol/jsruntime/TLinkJSNativeRequest.h"
#include "../pccontrol/jsruntime/TLinkJSNativeResponse.h"
#import <JavaScriptCore/JavaScriptCore.h>
#include <cassert>
#include <cstdio>
namespace C=TLinkClipboardMetadata;
static unsigned licenseCalls=0,defaultBoardProbes=0;
// Test-only macOS stand-in for the default dynamic factory. The actual OS
// clipboard is never linked or queried; a probe would violate closed policy.
@interface UIPasteboard:NSObject
+ (id)generalPasteboard;
@end
@implementation UIPasteboard
+ (id)generalPasteboard{++defaultBoardProbes;return nil;}
@end
static bool licenseAllowed=true;
static std::function<void()> licenseHook;
BOOL TLinkRootfullLicenseTaskAllowed(NSInteger task,NSString **error){(void)error;assert(task==24);++licenseCalls;if(licenseHook)licenseHook();return licenseAllowed;}
BOOL TLinkLicenseFeatureAllowed(NSString *feature,NSString **error){(void)error;assert([feature isEqual:@"automation"]);++licenseCalls;if(licenseHook)licenseHook();return licenseAllowed;}
#include "../pccontrol/jsruntime/TLinkClipboardMetadataRoot.inc"
@interface TLinkFixtureClipboardSession:NSObject
@property(nonatomic,copy) NSString *sessionId;
@property(nonatomic,assign) NSInteger currentRun;
@property(nonatomic,assign) uint64_t frameRunGeneration;
@property(nonatomic,assign) BOOL frameRunOpen;
@property(nonatomic,assign) BOOL stopRequested;
@end
@implementation TLinkFixtureClipboardSession
@end
#define TLinkScriptSession TLinkFixtureClipboardSession
#include "ClipboardOwnerUnderTest.inc"
#include "../stream-app/streamd/TLinkClipboardMetadataTroll.inc"
#undef TLinkScriptSession
@interface TLinkFixtureClipboardBridge:NSObject
@property(nonatomic,weak) id host;
- (TLinkJSNativeResponse *)execute:(TLinkJSNativeRequest *)request context:(TLinkTaskExecutionContext *)context;
@end
@implementation TLinkFixtureClipboardBridge
- (TLinkJSNativeResponse *)execute:(TLinkJSNativeRequest *)request context:(TLinkTaskExecutionContext *)context{
    NSString *method=request.method;NSArray *args=request.arguments;
#include "ClipboardRootDispatchUnderTest.inc"
    return [TLinkJSNativeResponse responseWithValue:TLinkClipboardInfoFailure(@"unexpected_fixture_method")];
}
@end
@interface TLinkFixtureClipboardActor:NSObject<TLinkAppQueryActor>
@property(nonatomic,assign) BOOL running;
@property(nonatomic,copy) NSString *runId;
@property(nonatomic,assign) BOOL aborted;
@property(nonatomic,strong) TLinkTaskExecutionContext *taskContext;
@property(nonatomic,strong) TLinkFixtureClipboardBridge *bridge;
- (NSDictionary *)executeNativeRequest:(NSString *)method arguments:(NSArray *)arguments;
@end
@implementation TLinkFixtureClipboardActor
- (BOOL)isAborted{return self.aborted;}
- (NSDictionary *)executeNativeRequest:(NSString *)method arguments:(NSArray *)arguments{
    TLinkJSNativeRequest *request=[[TLinkJSNativeRequest alloc] initWithMethod:method arguments:arguments];
    return [self.bridge execute:request context:self.taskContext].value;
}
@end
@protocol TLinkFixtureClipboardExport<JSExport>
- (NSDictionary *)clipboardInfo:(JSValue *)unused;
@end
@interface TLinkFixtureClipboardDevice:NSObject<TLinkFixtureClipboardExport>
@property(nonatomic,weak) TLinkFixtureClipboardActor *runtime;
@property(nonatomic,copy) NSString *appQueryRunId;
@end
@implementation TLinkFixtureClipboardDevice
#include "ClipboardRootJSUnderTest.inc"
@end
static TLinkTaskExecutionContext *context(){TLinkTaskExecutionContext *c=[TLinkTaskExecutionContext new];c.cancellationToken=[TLinkCancellationToken new];c.defaultTimeoutSeconds=5;c.defaultMaxOutputBytes=16384;return c;}
static NSDictionary *eval(JSContext *js,NSString *code){JSValue *value=[js evaluateScript:code];assert(!js.exception);return [value toDictionary];}
static void failed(NSDictionary *reply,NSString *error){assert(![reply[@"ok"] boolValue]&&[reply[@"error"] isEqual:error]);}
static void unsupported(NSDictionary *reply){
    assert([reply[@"ok"] boolValue]);NSDictionary *m=reply[@"clipboardInfo"];
    assert([m[@"schema"] isEqual:@"clipboard_info_v1"]&&[m[@"availability"] isEqual:@"unsupported"]&&[m[@"status"] isEqual:@"partial"]);
    assert([m[@"source"] isEqual:@"not_observed"]&&[m[@"accessPolicy"] isEqual:@"runtime_context_unqualified"]);
    assert([m[@"availabilityReason"] isEqual:@"no_trusted_foreground_metadata_context"]&&[m[@"readOnly"] isEqual:@YES]);
    assert([m[@"complete"] isEqual:@NO]&&[m[@"verified"] isEqual:@NO]);
    assert(m[@"changeCount"]==NSNull.null&&m[@"itemCount"]==NSNull.null&&m[@"reportedEmpty"]==NSNull.null&&m[@"samplesAgree"]==NSNull.null);
    assert([m[@"representationKinds"] count]==0&&![m[@"representationKindsKnown"] boolValue]);
    assert(![m[@"contentIncluded"] boolValue]&&![m[@"rawTypeIdentifiersIncluded"] boolValue]&&![m[@"deviceQualified"] boolValue]);
    NSData *json=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];assert(json&&json.length<=4096);
}
static JSContext *troll(TLinkFixtureClipboardSession *session){
    JSContext *context=[JSContext new];JSValue *device=[JSValue valueWithNewObjectInContext:context];__weak TLinkFixtureClipboardSession *weakSession=session;
    NSString *appQuerySession=[session.sessionId copy];NSInteger appQueryRun=session.currentRun;uint64_t appQueryGeneration=session.frameRunGeneration;
#include "ClipboardTrollJSUnderTest.inc"
    context[@"device"]=device;return context;
}
int main(){@autoreleasepool{
    assert(NSClassFromString(@"UIPasteboard")==UIPasteboard.class);
    NSDictionary *caps=TLinkClipboardInfoCapabilities(YES),*absent=TLinkClipboardInfoCapabilities(NO);
    assert([caps[@"apiAvailable"] isEqual:@YES]&&[absent[@"apiAvailable"] isEqual:@NO]);
    for(NSString *key in @[@"metadataReadSupported",@"remoteSupported",@"deviceQualified",@"contentReadSupported",@"imageDimensionsSupported",@"postWriteVerificationSupported"]){
        assert([caps[key] isEqual:@NO]&&[absent[key] isEqual:@NO]);
    }
    TLinkFixtureClipboardActor *actor=[TLinkFixtureClipboardActor new];actor.running=YES;actor.runId=@"run-A";actor.taskContext=context();
    actor.bridge=[TLinkFixtureClipboardBridge new];actor.bridge.host=actor;
    TLinkFixtureClipboardDevice *device=[TLinkFixtureClipboardDevice new];device.runtime=actor;device.appQueryRunId=actor.runId;
    JSContext *js=[JSContext new];js[@"device"]=device;
    assert([[[js evaluateScript:@"typeof device.appQueryRunId"] toString] isEqual:@"undefined"]);
    unsupported(eval(js,@"device.clipboardInfo()"));unsupported(eval(js,@"device.clipboardInfo(null)"));
    for(NSString *code in @[@"device.clipboardInfo(true)",@"device.clipboardInfo({allow:true})",@"device.clipboardInfo('text')",@"device.clipboardInfo([])",@"device.clipboardInfo(function(){})"]){
        const auto before=licenseCalls;failed(eval(js,code),@"clipboard_info_invalid_request");assert(licenseCalls==before);
    }
    const auto before=licenseCalls;failed(eval(js,@"device.clipboardInfo({get allow(){throw 1;}})"),@"clipboard_info_invalid_request");assert(licenseCalls==before&&!js.exception);
    {C::BindingAdmission a,b;failed(eval(js,@"device.clipboardInfo()"),@"clipboard_info_busy");assert(licenseCalls==before);}
    licenseAllowed=false;failed(eval(js,@"device.clipboardInfo()"),@"clipboard_info_license_required");licenseAllowed=true;
    licenseHook=[]{throw 1;};failed(eval(js,@"device.clipboardInfo()"),@"clipboard_info_failed");licenseHook={};assert(!C::bindingPending());
    licenseHook=[]{[NSException raise:@"fixture" format:@"policy exception"];};failed(eval(js,@"device.clipboardInfo()"),@"clipboard_info_failed");licenseHook={};
    licenseHook=[actor]{actor.runId=@"run-B";};failed(eval(js,@"device.clipboardInfo()"),@"clipboard_info_cancelled");licenseHook={};
    const auto stale=licenseCalls;failed(eval(js,@"device.clipboardInfo()"),@"clipboard_info_cancelled");assert(licenseCalls==stale);actor.runId=@"run-A";
    licenseHook=[actor]{[actor.taskContext.cancellationToken cancel];};failed(eval(js,@"device.clipboardInfo()"),@"clipboard_info_cancelled");licenseHook={};actor.taskContext=context();
    actor.taskContext=nil;failed(eval(js,@"device.clipboardInfo()"),@"clipboard_info_context_missing");actor.taskContext=context();
    {auto parent=std::make_shared<TLinkNativeBudget>(nullptr,1,16384);[actor.taskContext setNativeBudget:parent];failed(eval(js,@"device.clipboardInfo()"),@"clipboard_info_timeout");[actor.taskContext setNativeBudget:TLinkNativeBudgetPtr{}];}
    {auto parent=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(5),32);[actor.taskContext setNativeBudget:parent];failed(eval(js,@"device.clipboardInfo()"),@"clipboard_info_response_too_large");[actor.taskContext setNativeBudget:TLinkNativeBudgetPtr{}];}
    TLinkFixtureClipboardSession *session=[TLinkFixtureClipboardSession new];session.sessionId=@"session-A";session.currentRun=1;session.frameRunGeneration=2;session.frameRunOpen=YES;
    JSContext *ts=troll(session);unsupported(eval(ts,@"device.clipboardInfo()"));failed(eval(ts,@"device.clipboardInfo({allow:true})"),@"clipboard_info_invalid_request");
    licenseAllowed=false;failed(eval(ts,@"device.clipboardInfo()"),@"clipboard_info_license_required");licenseAllowed=true;
    licenseHook=[session]{++session.frameRunGeneration;};failed(eval(ts,@"device.clipboardInfo()"),@"clipboard_info_cancelled");licenseHook={};failed(eval(ts,@"device.clipboardInfo()"),@"clipboard_info_cancelled");
    ts=troll(session);licenseHook=[session]{session.sessionId=@"session-B";};failed(eval(ts,@"device.clipboardInfo()"),@"clipboard_info_cancelled");licenseHook={};
    ts=troll(session);licenseHook=[session]{session.currentRun=2;};failed(eval(ts,@"device.clipboardInfo()"),@"clipboard_info_cancelled");licenseHook={};
    ts=troll(session);licenseHook=[session]{session.stopRequested=YES;};failed(eval(ts,@"device.clipboardInfo()"),@"clipboard_info_cancelled");licenseHook={};session.stopRequested=NO;
    session.frameRunOpen=NO;failed(eval(ts,@"device.clipboardInfo()"),@"clipboard_info_cancelled");session.frameRunOpen=YES;
    {auto parent=std::make_shared<TLinkNativeBudget>(nullptr,1,16384);TLinkNativeBudgetScope scope(parent);failed(eval(ts,@"device.clipboardInfo()"),@"clipboard_info_timeout");assert(TLinkCurrentNativeBudget()==parent);}
    {auto parent=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(5),32);TLinkNativeBudgetScope scope(parent);failed(eval(ts,@"device.clipboardInfo()"),@"clipboard_info_response_too_large");assert(TLinkCurrentNativeBudget()==parent);}
    assert(!sTLinkFrameRequestOwner&&!TLinkCurrentNativeBudget()&&!C::pending()&&!C::bindingPending()&&!defaultBoardProbes);
    puts("C1b Foundation/JSCore passed: current Root/Troll local dispatch, pinned caller/session/run/generation, license/busy/fault/stop/parent controls and redacted unsupported response. Runtime policy stays closed; no OS clipboard probe or device qualification.");
}}
