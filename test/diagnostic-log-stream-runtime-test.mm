#import <Foundation/Foundation.h>
#import <dispatch/dispatch.h>
#include "../shared/TLinkDiagnosticLogQueryNative.h"
#include "../shared/TLinkDiagnosticLogStream.h"
#import "../stream-app/app/TLinkLogStore.h"
#include "apple-fixture-main-run-loop.h"
#include "diagnostic-log-stream-fixture-counter.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <new>
#include <typeinfo>
static std::atomic<unsigned> rowFault{0},liveRows{0},formattedRows{0};
struct TLinkDiagnosticStreamRow;
static std::shared_ptr<TLinkDiagnosticStreamRow> fixtureStreamRow(NSDictionary *row);
static NSData *fixtureStreamJSON(id object,bool row){
    if(row)++formattedRows;
    const unsigned fault=rowFault.load();
    if(row&&fault==1)return nil;
    if(row&&fault==2)[NSException raise:@"stream-fixture" format:@"row"];
    if(row&&fault==3)throw 3;
    if(!row&&fault==5)[NSException raise:@"stream-fixture" format:@"batch"];
    return [NSJSONSerialization dataWithJSONObject:object options:0 error:nil];
}
#include "DiagnosticLogStreamStoreUnderTest.inc"
// Test-only introspection on a timeout. The normal fixture path uses the
// unchanged production API; this snapshot never calls or releases a callback.
@interface TLinkDiagnosticLogPump (TLinkFixtureQueueInspection)
- (void)fixtureDumpQueue;
@end
@implementation TLinkDiagnosticLogPump (TLinkFixtureQueueInspection)
- (void)fixtureDumpQueue{
    if(!_queue){fputs("L2b queue absent\n",stderr);return;}
    const auto s=_queue->stats();
    fprintf(stderr,"L2b queue: reason=%s scheduled=%d terminal=%d finished=%d deliveryAdmitted=%d queued=%zu reserved=%zu inflight=%zu accepted=%llu dropped=%llu admittedBatches=%llu admittedBytes=%llu\n",
        TLinkDiagnosticLogStreamCore::name(s.reason),int(s.scheduled),int(s.terminal),int(s.finished),int(s.deliveryAdmitted),
        s.queuedRows,s.reservedRows,s.inflightRows,(unsigned long long)s.accepted,(unsigned long long)s.dropped,
        (unsigned long long)s.admittedBatches,(unsigned long long)s.admittedBytes);fflush(stderr);
}
@end
static std::shared_ptr<TLinkDiagnosticStreamRow> fixtureStreamRow(NSDictionary *row){
    if(rowFault==4)throw std::bad_alloc();
    auto raw=new TLinkDiagnosticStreamRow(row);++liveRows;
    return std::shared_ptr<TLinkDiagnosticStreamRow>(raw,[](TLinkDiagnosticStreamRow *v){delete v;--liveRows;});
}
@interface StreamFixture:NSObject {
@public std::shared_ptr<TLinkNativeCancellation> cancellation;TLinkNativeBudgetPtr parent;
    std::atomic<unsigned> callbackEntries,callbackVerified,terminalEntries;
    std::atomic<uint64_t> terminalVerifiedAt;
}
@property(nonatomic,strong) TLinkLogStore *store;
@property(nonatomic,strong) TLinkLogStore *other;
@property(nonatomic,strong) TLinkDiagnosticLogStream *handle;
@property(nonatomic,strong) TLinkDiagnosticLogPump *pump;
@property(nonatomic,copy) NSString *name;
@property(nonatomic,copy) NSString *reason;
@property(nonatomic,copy) NSDictionary *options;
@property(nonatomic,assign) unsigned mode,dataCalls,ends,sequence;
@property(nonatomic,assign) uint64_t dataBytes;
@property(nonatomic,assign) BOOL ended;
@property(nonatomic,strong) NSDictionary *lastEnd;
@property(nonatomic,strong) dispatch_semaphore_t releaseSlow;
@end
@implementation StreamFixture
@end
static StreamFixture *currentCase;
static unsigned caseNumber=0,reuseNumber=0,fixtureSequence=0;
static NSMutableArray *retainedTokens;
static TLinkLogStore *reuseStore;
static std::atomic<unsigned> preflightEnds{0};
static TLinkAppleFixtureMainLoop::Completion *fixtureCompletion=nullptr;
static void nextCase();
static void later(dispatch_block_t work){dispatch_async(dispatch_get_main_queue(),work);}

enum class Phase:unsigned {PreflightQueued,PreflightStarted,PreflightWaiting,Created,Activating,Registered,
    BatchEntered,BatchVerified,SlowWaiting,SlowFill,SlowReleased,CallbackFault,TerminalEntered,TerminalVerified,TerminalFault,Settled,Complete};
static const char *phaseName(Phase p){
    switch(p){
        case Phase::PreflightQueued:return "preflight-queued";case Phase::PreflightStarted:return "preflight-started";
        case Phase::PreflightWaiting:return "preflight-waiting";case Phase::Created:return "created";case Phase::Activating:return "activating";
        case Phase::Registered:return "registered";case Phase::BatchEntered:return "batch-entered";case Phase::BatchVerified:return "batch-verified";
        case Phase::SlowWaiting:return "slow-waiting";case Phase::SlowFill:return "slow-fill-main";case Phase::SlowReleased:return "slow-released";
        case Phase::CallbackFault:return "intentional-callback-fault";case Phase::TerminalEntered:return "terminal-entered";
        case Phase::TerminalVerified:return "terminal-verified";case Phase::TerminalFault:return "intentional-terminal-fault";
        case Phase::Settled:return "settled";case Phase::Complete:return "complete";
    }
    return "unknown";
}
static const uint64_t suiteStarted=TLinkNativeNowNs();
static std::atomic<uint64_t> watchdogDeadline{0};
static std::atomic<unsigned> watchdogCase{0},watchdogPhase{unsigned(Phase::PreflightQueued)},watchdogCallbacks{0},watchdogTerminal{0};
static std::atomic_bool watchdogDone{false};
static void trace(StreamFixture *fixture,Phase phase){
    if(fixture&&watchdogCase.load()==fixture.sequence){
        watchdogCallbacks.store(fixture->callbackEntries.load());watchdogTerminal.store(fixture->terminalEntries.load());
    }
    watchdogPhase.store(unsigned(phase));
    fprintf(stderr,"L2b +%llums case=%u name=%s phase=%s thread=%s\n",
        (unsigned long long)((TLinkNativeNowNs()-suiteStarted)/1000000),fixture?fixture.sequence:0,
        fixture?fixture.name.UTF8String:"preflight",phaseName(phase),[NSThread isMainThread]?"main":"delivery");
    fflush(stderr);
}
[[noreturn]] static void failFixture(StreamFixture *fixture,const char *why,bool inspectPump){
    fprintf(stderr,"L2b failure: %s; case=%u name=%s phase=%s callbackEntries=%u validated=%u terminals=%u terminalVerified=%d active=%u liveRows=%u formattedRows=%u\n",
        why,fixture?fixture.sequence:0,fixture?fixture.name.UTF8String:"preflight",phaseName(Phase(watchdogPhase.load())),
        fixture?fixture->callbackEntries.load():0,fixture?fixture->callbackVerified.load():0,fixture?fixture->terminalEntries.load():0,
        fixture?int(fixture->terminalVerifiedAt.load()!=0):0,TLinkDiagnosticLogStreamCore::active().load(),liveRows.load(),formattedRows.load());
    if(inspectPump&&fixture.pump)[fixture.pump fixtureDumpQueue];
    fflush(stderr);assert(false&&"L2b fixture failed before completion");std::abort();
}
// Counters on this wire schema are saturating decimal NSStrings, not
// NSNumbers. Read the exact uint64_t domain without signed/lenient conversion.
static bool parseFixtureCounter(id value,uint64_t &out){
    if(![value isKindOfClass:NSString.class])return false;
    NSString *text=value;
    return TLinkDiagnosticStreamFixture::parseCounter(text.length,[&](size_t i){return [text characterAtIndex:i];},out);
}
static uint64_t fixtureCounter(StreamFixture *fixture,NSDictionary *event,NSString *key){
    id value=event[key];uint64_t n=0;
    if(!parseFixtureCounter(value,n)){
        fprintf(stderr,"L2b invalid decimal counter key=%s class=%s\n",key.UTF8String,value?NSStringFromClass([value class]).UTF8String:"<missing>");
        failFixture(fixture,"invalid canonical uint64 decimal counter",false);
    }
    return n;
}
static void fixtureCounterCases(){
    uint64_t n=17;
    assert(parseFixtureCounter(@"0",n)&&n==0);
    assert(parseFixtureCounter(@"9223372036854775808",n)&&n==UINT64_C(9223372036854775808));
    assert(parseFixtureCounter(@"18446744073709551615",n)&&n==UINT64_MAX);
    for(id invalid in @[@0,@YES,[NSNull null],@"",@"00",@"01",@"-1",@"+1",@"1 ",@"1.0",@"18446744073709551616",@"１２"]){
        n=17;assert(!parseFixtureCounter(invalid,n)&&n==17);
    }
    n=17;assert(!parseFixtureCounter(nil,n)&&n==17);
}
static void settled(StreamFixture *fixture){
    assert([NSThread isMainThread]&&fixture==currentCase&&[fixture.pump isFinished]&&!TLinkDiagnosticLogStreamCore::active()&&!liveRows);
    assert(fixture->terminalVerifiedAt.load()&&fixture->terminalEntries.load()==1&&fixture->callbackEntries.load()==fixture->callbackVerified.load());
    assert(fixture.ends==1&&fixture.ended);
    if(fixture.mode==1||fixture.mode==2||fixture.mode==3||fixture.mode==4||fixture.mode==6)assert(fixture.dataCalls==1);
    if(fixture.mode==5)assert(fixture.dataCalls==0);
    if(fixture.mode==2)assert(fixtureCounter(fixture,fixture.lastEnd,@"droppedEntries")>0&&formattedRows<=5);
    if([fixture.name isEqual:@"reuse"]){[retainedTokens addObject:fixture.handle];assert(fixture.store.streams.count<=2);++reuseNumber;}
    trace(fixture,Phase::Settled);
    rowFault=0;fixture.handle=nil;fixture.pump=nil;fixture.store=nil;fixture.other=nil;currentCase=nil;
    // Keep the watchdog armed through cleanup and the next main-queue handoff.
    watchdogDeadline.store(TLinkNativeDeadline(4));
    later(^{nextCase();});
}
// Main owns case progress independently of the callback. A missing terminal
// must fail this case, not leave the whole fixture waiting for a callback to
// post its own wakeup. The original four-second post-terminal cleanup bound
// still applies; the earlier parent duration is at most five seconds.
static void watchCase(StreamFixture *fixture,uint64_t terminalUntil){
    assert([NSThread isMainThread]&&fixture==currentCase);
    // Observe pump finish BEFORE acquiring the callback timestamp: finish is
    // published only after callback return, so this order cannot confuse
    // a callback racing the poll with a finished pump missing its terminal.
    const bool finished=fixture.pump&&[fixture.pump isFinished];
    const uint64_t terminalAt=fixture->terminalVerifiedAt.load(std::memory_order_acquire);
    if(finished&&!terminalAt)failFixture(fixture,"pump finished without a verified terminal callback",true);
    if(terminalAt&&terminalAt>=terminalUntil)failFixture(fixture,"terminal callback arrived after case deadline",true);
    const uint64_t until=terminalAt?terminalAt+UINT64_C(4000000000):terminalUntil;
    if(TLinkNativeNowNs()>=until)failFixture(fixture,terminalAt?"terminal received but cleanup did not settle":"no verified terminal before case deadline",true);
    if(finished&&terminalAt&&!TLinkDiagnosticLogStreamCore::active()&&!liveRows){settled(fixture);return;}
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,10*NSEC_PER_MSEC),dispatch_get_main_queue(),^{watchCase(fixture,terminalUntil);});
}
static void received(StreamFixture *fixture,NSDictionary *event){@autoreleasepool{
    bool end=false;
    ++fixture->callbackEntries;
    // Production intentionally contains callback exceptions. Do not let an
    // unexpected fixture exception masquerade as missing progress. Only the
    // explicit injected exceptions below this guarded region may escape.
    const char *step="callback-entry";
    // On Apple, a C++ catch(...) can also catch an Objective-C exception.
    // Let the inner typed NSException handler identify it before C++ fallback.
    try{@try{
        assert(![NSThread isMainThread]);
        end=[event[@"kind"] isEqual:@"end"];
        if(end){++fixture->terminalEntries;trace(fixture,Phase::TerminalEntered);}
        else trace(fixture,Phase::BatchEntered);
        step="serialize-event";
        NSData *bytes=[NSJSONSerialization dataWithJSONObject:event options:0 error:nil];assert(bytes);
        NSString *wire=[[NSString alloc] initWithData:bytes encoding:NSUTF8StringEncoding];assert(![wire containsString:@"stream-private-value"]);
        step="native-budget";
        if(end)assert(!TLinkCurrentNativeBudget());else assert(TLinkCurrentNativeBudget()&&TLinkCurrentNativeBudget()->deadline()<=fixture->parent->deadline());
        @synchronized(fixture){
            assert(!fixture.ended);
            step="decimal-counters";
            const uint64_t accepted=fixtureCounter(fixture,event,@"acceptedEntries");
            const uint64_t dropped=fixtureCounter(fixture,event,@"droppedEntries");
            assert(fixtureCounter(fixture,event,@"admittedDataBytesBeforeEvent")==fixture.dataBytes);
            assert(fixtureCounter(fixture,event,@"admittedBatchesBeforeEvent")==fixture.dataCalls);
            assert(accepted>=[event[@"entries"] count]&&(!dropped||[event[@"truncated"] boolValue]));
            step="event-validation";
            if(end){
                ++fixture.ends;fixture.ended=YES;fixture.lastEnd=event;
                id reason=event[@"reason"];
                const char *actualReason=[reason isKindOfClass:NSString.class]?[reason UTF8String]:"<missing/non-string>";
                fprintf(stderr,"L2b case=%u terminal expected=%s actual=%s bytes=%zu\n",fixture.sequence,fixture.reason.UTF8String,actualReason,size_t(bytes.length));fflush(stderr);
                assert(bytes.length<=2048&&[event[@"reason"] isEqual:fixture.reason]&&[event[@"entries"] count]==0);
            }else{assert([event[@"kind"] isEqual:@"batch"]);++fixture.dataCalls;fixture.dataBytes+=bytes.length;
                const NSUInteger cap=[fixture.options[@"maxBatchBytes"] unsignedIntegerValue]?:16384;
                const NSUInteger rows=[fixture.options[@"maxBatchRows"] unsignedIntegerValue]?:8;
                assert(bytes.length<=cap&&[event[@"entries"] count]<=rows);
                for(NSDictionary *row in event[@"entries"]){assert([row[@"message"] length]<=1024&&[row[@"severity"] isEqual:@"unknown"]);
                    assert(![row[@"message"] containsString:@"before-registration"]&&![row[@"message"] containsString:@"other-store"]);}
            }
            const uint64_t total=[fixture.options[@"maxTotalBytes"] unsignedLongLongValue]?:262144;
            assert(fixture.dataBytes+(end?bytes.length:0)<=total);
        }
        ++fixture->callbackVerified;
        step="post-validation";
        if(end){
            const uint64_t now=TLinkNativeNowNs();
            fixture->terminalVerifiedAt.store(now,std::memory_order_release);
            watchdogDeadline.store(now+UINT64_C(4000000000));
            trace(fixture,Phase::TerminalVerified);
        }else{
            trace(fixture,Phase::BatchVerified);
            if(fixture.mode==1)[fixture.handle cancel];
            if(fixture.mode==2){
                trace(fixture,Phase::SlowWaiting);
                later(^{trace(fixture,Phase::SlowFill);for(unsigned n=0;n<200;++n)[fixture.store appendLine:@"slow consumer flood"];
                    later(^{[fixture.handle cancel];dispatch_semaphore_signal(fixture.releaseSlow);});});
                assert(dispatch_semaphore_wait(fixture.releaseSlow,dispatch_time(DISPATCH_TIME_NOW,3*NSEC_PER_SEC))==0);
                trace(fixture,Phase::SlowReleased);
            }
        }
    }@catch(NSException *exception){
        fprintf(stderr,"L2b unexpected fixture ObjC exception step=%s name=%s reason=%s\n",step,exception.name.UTF8String?:"<none>",exception.reason.UTF8String?:"<none>");
        failFixture(fixture,"unexpected Objective-C exception in fixture callback",false);
    }}catch(const std::exception &exception){
        fprintf(stderr,"L2b unexpected fixture C++ exception step=%s type=%s what=%s\n",step,typeid(exception).name(),exception.what());
        failFixture(fixture,"unexpected standard C++ exception in fixture callback",false);
    }catch(...){
        fprintf(stderr,"L2b unexpected fixture non-standard/foreign exception step=%s\n",step);
        failFixture(fixture,"unexpected non-standard C++ or foreign exception in fixture callback",false);
    }
    if(end){if(fixture.mode==4){trace(fixture,Phase::TerminalFault);throw 4;}return;}
    if(fixture.mode==3){trace(fixture,Phase::CallbackFault);[NSException raise:@"stream-fixture" format:@"callback"];}
    if(fixture.mode==6){trace(fixture,Phase::CallbackFault);throw 6;}
}}
static void activate(StreamFixture *fixture);
static void start(NSString *name,NSDictionary *options,NSString *reason,unsigned mode){
    formattedRows=0;
    StreamFixture *fixture=[StreamFixture new];currentCase=fixture;fixture.name=name;fixture.reason=reason;fixture.options=options;fixture.mode=mode;
    fixture.sequence=++fixtureSequence;fixture->callbackEntries.store(0);fixture->callbackVerified.store(0);fixture->terminalEntries.store(0);fixture->terminalVerifiedAt.store(0);
    fixture.store=[name isEqual:@"reuse"]?reuseStore:[TLinkLogStore new];fixture.other=[TLinkLogStore new];fixture.releaseSlow=dispatch_semaphore_create(0);
    watchdogCase.store(fixture.sequence);watchdogCallbacks.store(0);watchdogTerminal.store(0);
    const uint64_t terminalUntil=TLinkNativeDeadline(7);watchdogDeadline.store(terminalUntil);trace(fixture,Phase::Created);
    // Install this before any data/terminal callback, including future-only
    // activation queued on main. It observes, never drives the native pump.
    watchCase(fixture,terminalUntil);
    if([name isEqual:@"future"]){[fixture.store appendLine:@"before-registration"];later(^{activate(fixture);});}
    else activate(fixture);
}
static void activate(StreamFixture *fixture){
    assert([NSThread isMainThread]&&fixture==currentCase);
    trace(fixture,Phase::Activating);
    NSString *name=fixture.name;NSDictionary *options=fixture.options;
    __weak StreamFixture *weakFixture=fixture;NSDictionary *error=nil;
    fixture->cancellation=std::make_shared<TLinkNativeCancellation>();
    fixture->parent=std::make_shared<TLinkNativeBudget>(fixture->cancellation,TLinkNativeDeadline(5),[name isEqual:@"parent-output"]?32:1048576);
    {TLinkNativeBudgetScope scope(fixture->parent);
        fixture.handle=[fixture.store streamWithOptions:options handler:^(NSDictionary *event){StreamFixture *value=weakFixture;assert(value);received(value,event);} error:&error];
        assert(TLinkCurrentNativeBudget()==fixture->parent);
    }
    assert(fixture.handle&&!error);fixture.pump=fixture.handle.pump;assert(fixture.pump);
    trace(fixture,Phase::Registered);
    if([name isEqual:@"drop-handle"]){fixture.handle=nil;return;}
    if([name isEqual:@"owner"]){fixture.store=nil;return;}
    if([name isEqual:@"clear"]){[fixture.store clear];return;}
    if([name isEqual:@"parent-cancel"]){fixture->cancellation->cancel();return;}
    if([name isEqual:@"idle"]||[name isEqual:@"reuse"])return;
    if([name isEqual:@"filtered"]){[fixture.store appendLine:@"unknown severity is not error"];return;}
    if([name isEqual:@"before-flush"]){[fixture.store appendLine:@"queued before cancel"];later(^{[fixture.handle cancel];});return;}
    [fixture.other appendLine:@"other-store must not appear"];
    const unsigned count=[name isEqual:@"total-output"]?100:3;
    NSString *line=[name isEqual:@"total-output"]?[@"x" stringByPaddingToLength:1100 withString:@"ế🚦" startingAtIndex:0]:@"future Lỗi thử nghiệm 🚦";
    for(unsigned n=0;n<count;++n)[fixture.store appendLine:line];
    [fixture.store appendLine:@"clipboard=stream-private-value"];
}
static void nextCase(){@autoreleasepool{
    assert([NSThread isMainThread]&&!TLinkDiagnosticLogStreamCore::active()&&!liveRows&&!TLinkCurrentNativeBudget());
    NSDictionary *shortOptions=@{@"flushMs":@50,@"maxDurationMs":@150};
    switch(caseNumber++){
        case 0:start(@"future",@{@"flushMs":@50,@"maxBatchRows":@2},@"cancelled",1);break;
        case 1:start(@"slow",@{@"flushMs":@50,@"maxBatchRows":@1,@"maxPendingRows":@4},@"cancelled",2);break;
        case 2:start(@"drop-handle",shortOptions,@"cancelled",5);break;
        case 3:start(@"owner",shortOptions,@"owner_closed",5);break;
        case 4:start(@"clear",shortOptions,@"source_cleared",5);break;
        case 5:start(@"idle",shortOptions,@"deadline",5);break;
        case 6:start(@"parent-cancel",shortOptions,@"parent_cancelled",5);break;
        case 7:start(@"parent-output",@{@"flushMs":@50},@"parent_output_limit",5);break;
        case 8:start(@"total-output",@{@"flushMs":@50,@"maxTotalBytes":@32768},@"output_limit",0);break;
        case 9:start(@"throws",@{@"flushMs":@50},@"callback_failed",3);break;
        case 10:start(@"end-throws",shortOptions,@"deadline",4);break;
        case 11:case 12:case 13:case 14:case 15:rowFault=caseNumber-11;start(@"provider-fault",@{@"flushMs":@50},@"failed",5);break;
        case 16:start(@"before-flush",@{@"flushMs":@50},@"cancelled",5);break;
        case 17:start(@"filtered",@{@"flushMs":@50,@"maxDurationMs":@150,@"severity":@"error"},@"deadline",5);break;
        case 18:start(@"cpp-callback",@{@"flushMs":@50},@"callback_failed",6);break;
        default:
            if(reuseNumber<12){--caseNumber;start(@"reuse",@{@"flushMs":@50,@"maxDurationMs":@100},@"deadline",5);return;}
            retainedTokens=nil;reuseStore=nil;
            trace(nil,Phase::Complete);watchdogDeadline.store(TLinkNativeDeadline(4));
            assert(fixtureCompletion);fixtureCompletion->signal();
    }
}}
static void waitPreflight(uint64_t until){
    assert([NSThread isMainThread]);
    if(TLinkNativeNowNs()>=until){fprintf(stderr,"L2b preflight ends=%u active=%u\n",preflightEnds.load(),TLinkDiagnosticLogStreamCore::active().load());failFixture(nil,"preflight did not settle",false);}
    if(TLinkDiagnosticLogStreamCore::active()||preflightEnds!=2){
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW,10*NSEC_PER_MSEC),dispatch_get_main_queue(),^{waitPreflight(until);});return;
    }
    watchdogDeadline.store(TLinkNativeDeadline(4));nextCase();
}
static void preflight(){@autoreleasepool{
    assert([NSThread isMainThread]);trace(nil,Phase::PreflightStarted);
    fixtureCounterCases();
    TLinkLogStore *store=[TLinkLogStore new];__block unsigned calls=0;NSDictionary *error=nil;
    for(id input in @[@[],@{@"source":@"system"},@{@"predicate":@"x"},@{@"maxDurationMs":@YES},@{@"maxPendingRows":@65},@{@"maxBatchBytes":@16383},@{@"flushMs":@49},@{@"maxTotalBytes":@1048577}]){
        assert(![store streamWithOptions:input handler:^(NSDictionary *event){(void)event;++calls;} error:&error]);assert(error&&!calls&&!TLinkDiagnosticLogStreamCore::active());
    }
    {auto parent=std::make_shared<TLinkNativeBudget>(nullptr,1,65536);TLinkNativeBudgetScope scope(parent);
        assert(![store streamWithOptions:nil handler:^(NSDictionary *event){(void)event;++calls;} error:&error]);assert(!calls&&!TLinkDiagnosticLogStreamCore::active());
    }
    TLinkDiagnosticLogStreamHandler ended=^(NSDictionary *event){assert([event[@"kind"] isEqual:@"end"]);const unsigned n=++preflightEnds;
        fprintf(stderr,"L2b preflight terminal %u\n",n);fflush(stderr);};
    TLinkDiagnosticLogStream *a=[store streamWithOptions:nil handler:ended error:&error];
    TLinkDiagnosticLogStream *b=[store streamWithOptions:nil handler:ended error:&error];assert(a&&b);
    assert(![store streamWithOptions:nil handler:ended error:&error]&&[error[@"error"] isEqual:@"log_stream_busy"]);
    [a cancel];[b cancel];
    retainedTokens=[NSMutableArray array];reuseStore=[TLinkLogStore new];
    const uint64_t until=TLinkNativeDeadline(4);watchdogDeadline.store(until);trace(nil,Phase::PreflightWaiting);
    later(^{waitPreflight(until);});
}}
int main(){@autoreleasepool{
    TLinkAppleFixtureMainLoop::Completion completion;fixtureCompletion=&completion;
    // A single bounded, joined watchdog outside the main and delivery queues
    // reports a blocked main queue too. It never runs fixture/provider work.
    watchdogDeadline.store(TLinkNativeDeadline(4));
    std::thread watchdog([]{
        while(!watchdogDone.load(std::memory_order_acquire)){
            const uint64_t until=watchdogDeadline.load(std::memory_order_acquire),now=TLinkNativeNowNs();
            // Main still enforces the exact case deadline. This backup abort
            // gives its richer queue dump a brief chance to print first, then
            // fails even if main itself is blocked.
            if(until&&now>=until&&now-until>=UINT64_C(250000000)&&watchdogDeadline.load(std::memory_order_acquire)==until&&!watchdogDone.load(std::memory_order_acquire)){
                fprintf(stderr,"L2b independent watchdog expired: case=%u phase=%s callbacks=%u terminals=%u preflightEnds=%u active=%u liveRows=%u\n",
                    watchdogCase.load(),phaseName(Phase(watchdogPhase.load())),watchdogCallbacks.load(),watchdogTerminal.load(),
                    preflightEnds.load(),TLinkDiagnosticLogStreamCore::active().load(),liveRows.load());fflush(stderr);
                assert(false&&"L2b watchdog expired before case completion");std::abort();
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
    });
    trace(nil,Phase::PreflightQueued);
    dispatch_async(dispatch_get_main_queue(),^{preflight();});
    completion.wait(60,"L2b diagnostic stream");fixtureCompletion=nullptr;
    watchdogDone.store(true,std::memory_order_release);watchdog.join();watchdogDeadline.store(0);
    assert(!currentCase&&!TLinkDiagnosticLogStreamCore::active()&&!liveRows&&!TLinkCurrentNativeBudget());
    puts("L2b Foundation passed: current store/pump, bounded serial batches/drop-new/total bytes, Unicode suppression, instance/future-only filters, reentrant cancel/slow consumer/handle drop/owner clear/deallocation/idle expiry/parent stop, provider/callback faults, terminal once and retained-token registry bounds; zero final internal payloads/admissions. Device CPU/UI/package pending.");
}}
