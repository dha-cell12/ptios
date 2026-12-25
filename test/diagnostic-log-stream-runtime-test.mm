#import <Foundation/Foundation.h>
#import <dispatch/dispatch.h>
#include "../shared/TLinkDiagnosticLogQueryNative.h"
#include "../shared/TLinkDiagnosticLogStream.h"
#import "../stream-app/app/TLinkLogStore.h"
#include "apple-fixture-main-run-loop.h"
#include <cassert>
#include <cstdio>
#include <new>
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
static std::shared_ptr<TLinkDiagnosticStreamRow> fixtureStreamRow(NSDictionary *row){
    if(rowFault==4)throw std::bad_alloc();
    auto raw=new TLinkDiagnosticStreamRow(row);++liveRows;
    return std::shared_ptr<TLinkDiagnosticStreamRow>(raw,[](TLinkDiagnosticStreamRow *v){delete v;--liveRows;});
}
@interface StreamFixture:NSObject {
@public std::shared_ptr<TLinkNativeCancellation> cancellation;TLinkNativeBudgetPtr parent;
}
@property(nonatomic,strong) TLinkLogStore *store;
@property(nonatomic,strong) TLinkLogStore *other;
@property(nonatomic,strong) TLinkDiagnosticLogStream *handle;
@property(nonatomic,strong) TLinkDiagnosticLogPump *pump;
@property(nonatomic,copy) NSString *name;
@property(nonatomic,copy) NSString *reason;
@property(nonatomic,copy) NSDictionary *options;
@property(nonatomic,assign) unsigned mode,dataCalls,ends;
@property(nonatomic,assign) uint64_t dataBytes;
@property(nonatomic,assign) BOOL ended;
@property(nonatomic,strong) NSDictionary *lastEnd;
@property(nonatomic,strong) dispatch_semaphore_t releaseSlow;
@end
@implementation StreamFixture
@end
static StreamFixture *currentCase;
static unsigned caseNumber=0,reuseNumber=0;
static NSMutableArray *retainedTokens;
static TLinkLogStore *reuseStore;
static std::atomic<unsigned> preflightEnds{0};
static TLinkAppleFixtureMainLoop::Completion *fixtureCompletion=nullptr;
static void nextCase();
static void later(dispatch_block_t work){dispatch_async(dispatch_get_main_queue(),work);}
static void settled(StreamFixture *fixture,uint64_t until){
    assert([NSThread isMainThread]&&TLinkNativeNowNs()<until);
    if(![fixture.pump isFinished]||TLinkDiagnosticLogStreamCore::active()||liveRows){
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW,NSEC_PER_MSEC),dispatch_get_main_queue(),^{settled(fixture,until);});return;
    }
    assert(fixture.ends==1&&fixture.ended);
    if(fixture.mode==1||fixture.mode==2||fixture.mode==3||fixture.mode==4||fixture.mode==6)assert(fixture.dataCalls==1);
    if(fixture.mode==5)assert(fixture.dataCalls==0);
    if(fixture.mode==2)assert([fixture.lastEnd[@"droppedEntries"] unsignedLongLongValue]>0&&formattedRows<=5);
    if([fixture.name isEqual:@"reuse"]){[retainedTokens addObject:fixture.handle];assert(fixture.store.streams.count<=2);++reuseNumber;}
    rowFault=0;fixture.handle=nil;fixture.pump=nil;fixture.store=nil;fixture.other=nil;currentCase=nil;
    later(^{nextCase();});
}
static void received(StreamFixture *fixture,NSDictionary *event){@autoreleasepool{
    assert(![NSThread isMainThread]);NSData *bytes=[NSJSONSerialization dataWithJSONObject:event options:0 error:nil];assert(bytes);
    NSString *wire=[[NSString alloc] initWithData:bytes encoding:NSUTF8StringEncoding];assert(![wire containsString:@"stream-private-value"]);
    const bool end=[event[@"kind"] isEqual:@"end"];
    if(end)assert(!TLinkCurrentNativeBudget());else assert(TLinkCurrentNativeBudget()&&TLinkCurrentNativeBudget()->deadline()<=fixture->parent->deadline());
    @synchronized(fixture){
        assert(!fixture.ended);
        assert([event[@"admittedDataBytesBeforeEvent"] unsignedLongLongValue]==fixture.dataBytes);
        if(end){++fixture.ends;fixture.ended=YES;fixture.lastEnd=event;assert(bytes.length<=2048&&[event[@"reason"] isEqual:fixture.reason]);}
        else{assert([event[@"kind"] isEqual:@"batch"]);++fixture.dataCalls;fixture.dataBytes+=bytes.length;
            const NSUInteger cap=[fixture.options[@"maxBatchBytes"] unsignedIntegerValue]?:16384;
            const NSUInteger rows=[fixture.options[@"maxBatchRows"] unsignedIntegerValue]?:8;
            assert(bytes.length<=cap&&[event[@"entries"] count]<=rows);
            for(NSDictionary *row in event[@"entries"]){assert([row[@"message"] length]<=1024&&[row[@"severity"] isEqual:@"unknown"]);
                assert(![row[@"message"] containsString:@"before-registration"]&&![row[@"message"] containsString:@"other-store"]);}
        }
        const uint64_t total=[fixture.options[@"maxTotalBytes"] unsignedLongLongValue]?:262144;
        assert(fixture.dataBytes+(end?bytes.length:0)<=total);
    }
    if(end){later(^{settled(fixture,TLinkNativeDeadline(4));});if(fixture.mode==4)throw 4;return;}
    if(fixture.mode==1)[fixture.handle cancel];
    if(fixture.mode==2){
        later(^{for(unsigned n=0;n<200;++n)[fixture.store appendLine:@"slow consumer flood"];
            later(^{[fixture.handle cancel];dispatch_semaphore_signal(fixture.releaseSlow);});});
        assert(dispatch_semaphore_wait(fixture.releaseSlow,dispatch_time(DISPATCH_TIME_NOW,3*NSEC_PER_SEC))==0);
    }
    if(fixture.mode==3)[NSException raise:@"stream-fixture" format:@"callback"];
    if(fixture.mode==6)throw 6;
}}
static void activate(StreamFixture *fixture);
static void start(NSString *name,NSDictionary *options,NSString *reason,unsigned mode){
    formattedRows=0;
    StreamFixture *fixture=[StreamFixture new];currentCase=fixture;fixture.name=name;fixture.reason=reason;fixture.options=options;fixture.mode=mode;
    fixture.store=[name isEqual:@"reuse"]?reuseStore:[TLinkLogStore new];fixture.other=[TLinkLogStore new];fixture.releaseSlow=dispatch_semaphore_create(0);
    if([name isEqual:@"future"]){[fixture.store appendLine:@"before-registration"];later(^{activate(fixture);});}
    else activate(fixture);
}
static void activate(StreamFixture *fixture){
    NSString *name=fixture.name;NSDictionary *options=fixture.options;
    __weak StreamFixture *weakFixture=fixture;NSDictionary *error=nil;
    fixture->cancellation=std::make_shared<TLinkNativeCancellation>();
    fixture->parent=std::make_shared<TLinkNativeBudget>(fixture->cancellation,TLinkNativeDeadline(5),[name isEqual:@"parent-output"]?32:1048576);
    {TLinkNativeBudgetScope scope(fixture->parent);
        fixture.handle=[fixture.store streamWithOptions:options handler:^(NSDictionary *event){StreamFixture *value=weakFixture;assert(value);received(value,event);} error:&error];
        assert(TLinkCurrentNativeBudget()==fixture->parent);
    }
    assert(fixture.handle&&!error);fixture.pump=fixture.handle.pump;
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
            assert(fixtureCompletion);fixtureCompletion->signal();
    }
}}
static void waitPreflight(uint64_t until){
    assert(TLinkNativeNowNs()<until);
    if(TLinkDiagnosticLogStreamCore::active()||preflightEnds!=2){dispatch_after(dispatch_time(DISPATCH_TIME_NOW,NSEC_PER_MSEC),dispatch_get_main_queue(),^{waitPreflight(until);});return;}
    nextCase();
}
static void preflight(){@autoreleasepool{
    assert([NSThread isMainThread]);TLinkLogStore *store=[TLinkLogStore new];__block unsigned calls=0;NSDictionary *error=nil;
    for(id input in @[@[],@{@"source":@"system"},@{@"predicate":@"x"},@{@"maxDurationMs":@YES},@{@"maxPendingRows":@65},@{@"maxBatchBytes":@16383},@{@"flushMs":@49},@{@"maxTotalBytes":@1048577}]){
        assert(![store streamWithOptions:input handler:^(NSDictionary *event){(void)event;++calls;} error:&error]);assert(error&&!calls&&!TLinkDiagnosticLogStreamCore::active());
    }
    {auto parent=std::make_shared<TLinkNativeBudget>(nullptr,1,65536);TLinkNativeBudgetScope scope(parent);
        assert(![store streamWithOptions:nil handler:^(NSDictionary *event){(void)event;++calls;} error:&error]);assert(!calls&&!TLinkDiagnosticLogStreamCore::active());
    }
    TLinkDiagnosticLogStreamHandler ended=^(NSDictionary *event){assert([event[@"kind"] isEqual:@"end"]);++preflightEnds;};
    TLinkDiagnosticLogStream *a=[store streamWithOptions:nil handler:ended error:&error];
    TLinkDiagnosticLogStream *b=[store streamWithOptions:nil handler:ended error:&error];assert(a&&b);
    assert(![store streamWithOptions:nil handler:ended error:&error]&&[error[@"error"] isEqual:@"log_stream_busy"]);
    [a cancel];[b cancel];
    retainedTokens=[NSMutableArray array];reuseStore=[TLinkLogStore new];
    const uint64_t until=TLinkNativeDeadline(4);
    later(^{waitPreflight(until);});
}}
int main(){@autoreleasepool{
    TLinkAppleFixtureMainLoop::Completion completion;fixtureCompletion=&completion;
    dispatch_async(dispatch_get_main_queue(),^{preflight();});
    completion.wait(60);fixtureCompletion=nullptr;
    assert(!currentCase&&!TLinkDiagnosticLogStreamCore::active()&&!liveRows&&!TLinkCurrentNativeBudget());
    puts("L2b Foundation passed: current store/pump, bounded serial batches/drop-new/total bytes, Unicode suppression, instance/future-only filters, reentrant cancel/slow consumer/handle drop/owner clear/deallocation/idle expiry/parent stop, provider/callback faults, terminal once and retained-token registry bounds; zero final internal payloads/admissions. Device CPU/UI/package pending.");
}}
