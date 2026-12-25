#include "../pccontrol/TLinkScreenDescribeCleanup.inc" // Actual numeric cleanup primitive.
// Compile the actual Root D1 adapter against current capture/store/geometry and
// actual task-context implementation. Only task policy/AX/vendor OCR are doubled.
#import "../pccontrol/TesseractOCRTask.h"
#include "DescribeOwnerFieldsUnderTest.inc"
static bool describeRootOCRTimeout=false;
static unsigned describeRootTracked=0;
static std::shared_ptr<TLinkNativeCancellation> describeRootCancellation;
static NSDictionary *TLinkExecuteNativeFrameCapture(const TLinkNativeFrameCaptureRequest &input,TLinkTaskExecutionContext *context){
    TLinkTaskExecutionContext *call=TLinkNativeCallContext(context,false,false);TLinkNativeBudgetScope scope([call nativeBudget]);
    uint32_t published=0;TLinkNativeFrameCaptureValue value;NSError *error=nil;
    if(!captureStoredFrame(input,published,value,&error))return TLinkDescribeFailure(@"capture_failed");
    return TLinkNativeFrameCaptureResult(value);
}
static NSDictionary *TLinkExecuteNativeFrameOCR(const TLinkNativeFrameOCRRequest &input,TLinkTaskExecutionContext *context){
    TLinkTaskExecutionContext *call=TLinkNativeCallContext(context,false,false);TLinkNativeBudgetScope scope([call nativeBudget]);
    if(TLinkNativeStopped())return TLinkDescribeFailure(@"ocr_timeout");
    auto frame=zx_snapshotFrame(input.frameId);if(!frame&&TLinkNativeStopped())return TLinkDescribeFailure(@"ocr_timeout");
    assert(frame&&frame->width==input.width&&frame->height==input.height&&frame->bgra[0]==23);
    if(describeRootCancellation){describeRootCancellation->cancel();assert([call nativeBudget]->stopped());return TLinkDescribeFailure(@"cancelled");}
    if(describeRootOCRTimeout){[call nativeBudget]->waitNs(100000000);return TLinkDescribeFailure(@"ocr_timeout");}
    return @{@"ok":@YES,@"text":@"FRAME A",@"confidence":@99};
}
@protocol TLinkInProcessFacadeInterface <NSObject>
- (void)trackFrameId:(int)identifier;
- (void)untrackFrameId:(int)identifier;
@end
@interface DescribeRootHost:NSObject <TLinkInProcessFacadeInterface>
@end
@implementation DescribeRootHost
- (void)trackFrameId:(int)identifier{assert(identifier>0);++describeRootTracked;}
- (void)untrackFrameId:(int)identifier{assert(identifier>0);if(describeRootTracked)--describeRootTracked;}
@end
@interface DescribeRootBridge:NSObject
@property(nonatomic,strong) id host;
- (NSDictionary *)executeRawPayload:(NSString *)wire context:(TLinkTaskExecutionContext *)context;
- (NSDictionary *)screenDescription:(NSDictionary *)options context:(TLinkTaskExecutionContext *)context;
@end
@implementation DescribeRootBridge
- (NSDictionary *)executeRawPayload:(NSString *)wire context:(TLinkTaskExecutionContext *)context{
    TLinkTaskExecutionContext *call=TLinkNativeCallContext(context,false,true);TLinkNativeBudgetScope scope([call nativeBudget]);
    NSString *body=nil;
    if([wire hasPrefix:@"25"]){NSError *error=nil;body=TLinkRootScreenGeometry([wire substringFromIndex:2],call,&error);
        if(!body)return TLinkDescribeFailure(@"geometry_failed");
    }else{
        NSDictionary *reply=[wire hasPrefix:@"77"]?@{@"ok":@YES,@"foreground_probe":@{@"ok":@YES,@"bundle_id":@"testhost",@"pid":@12,@"source":@"fixture"}}:
            @{@"ok":@YES,@"bundle_id":@"testhost",@"pid":@12,@"partial":@NO,@"truncated":@NO,@"elements":@[@{@"label":@"FRAME A"}]};
        body=[[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil] base64EncodedStringWithOptions:0];
    }
    return @{@"ok":@YES,@"raw":[NSString stringWithFormat:@"0;;%@\r\n",body]};
}
#include "../pccontrol/jsruntime/TLinkScreenDescribeRoot.inc"
@end
static void rootDescribeCases(){
    clearCaptureFixtureFrames();DescribeRootBridge *bridge=[DescribeRootBridge new];bridge.host=[DescribeRootHost new];
    TLinkTaskExecutionContext *context=[TLinkTaskExecutionContext new];context.ownerSessionId=@"describe";context.ownerRunId=@"1";context.ownerRuntime=@"js";
    NSDictionary *reply=[bridge screenDescription:@{@"ocr":@YES} context:context];assert([reply[@"ok"] boolValue]);
    assert([reply[@"ocr"][@"text"] isEqual:@"FRAME A"]&&gImageMemory.stats().frames==0&&!describeRootTracked);
    describeRootOCRTimeout=true;reply=[bridge screenDescription:@{@"ocr":@YES,@"ocrTimeoutMs":@25} context:context];describeRootOCRTimeout=false;
    assert([reply[@"ok"] boolValue]&&![reply[@"ocr"][@"ok"] boolValue]&&gImageMemory.stats().frames==0);
    describeRootCancellation=std::make_shared<TLinkNativeCancellation>();
    {auto parent=std::make_shared<TLinkNativeBudget>(describeRootCancellation,TLinkNativeDeadline(5),65536);TLinkNativeBudgetScope scope(parent);
        [context setNativeBudget:parent];reply=[bridge screenDescription:@{@"ocr":@YES} context:context];
        assert(![reply[@"ok"] boolValue]&&gImageMemory.stats().frames==0);[context setNativeBudget:TLinkNativeBudgetPtr{}];}
    describeRootCancellation.reset();
    reply=[bridge screenDescription:@{@"retainFrame":@YES} context:context];assert([reply[@"ok"] boolValue]&&describeRootTracked==1);
    TLinkNativeFrameReleaseRequest release;release.frameId=[reply[@"capture"][@"sourceFrameId"] unsignedIntValue];releaseStoredFrames(release);describeRootTracked=0;
    clearCaptureFixtureFrames();
    {auto first=frameFixture(zx_nowMs(),5000),replacement=frameFixture(zx_nowMs(),5000);const uint32_t identifier=publishFrame(first);
        std::shared_ptr<const void> snapshot=first;
        dispatch_sync(zx_imageQueue(),^{gFrameStore[identifier]=replacement;});
        assert(!TLinkReleaseDescribeFrame(identifier,snapshot)&&zx_snapshotFrame(identifier).get()==replacement.get());
        TLinkNativeFrameReleaseRequest cleanup;cleanup.frameId=identifier;releaseStoredFrames(cleanup);
        first.reset();snapshot.reset();replacement.reset();}
    clearCaptureFixtureFrames();puts("D1 Root adapter passed: actual current capture/store/geometry/task context and parent deadlines, production D1 routing, source frame OCR, default release and retained tracking; policy/AX/OCR providers doubled.");
}
