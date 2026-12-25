// L2b native pump for the existing store. Producer is main; delivery is serial
// off main. No payload or user callback is released/invoked under the core lock.
#include "../../shared/TLinkDiagnosticLogStream.h"
static NSDictionary *TLinkDiagnosticStreamError(NSString *code){return @{@"ok":@NO,@"schema":@"diagnostic_log_stream_v1",@"error":code};}
static BOOL TLinkDiagnosticStreamOptions(NSDictionary *input,TLinkDiagnosticLogStreamCore::Options &options,
    TLinkDiagnosticLogQuery::Options &filter,NSString **subsystem,NSString **category,NSString **failure){
    if(failure)*failure=@"log_stream_invalid_options";
    if(!input)input=@{};if(![input isKindOfClass:[NSDictionary class]]||input.count>13)return NO;
    NSSet *filterKeys=[NSSet setWithArray:@[@"source",@"severity",@"subsystem",@"category",@"sinceMs",@"untilMs"]];
    NSDictionary *limits=@{@"maxPendingRows":@[@1,@64],@"maxPendingBytes":@[@32768,@131072],@"maxBatchRows":@[@1,@16],
        @"maxBatchBytes":@[@16384,@32768],@"maxTotalBytes":@[@32768,@1048576],@"flushMs":@[@50,@1000],@"maxDurationMs":@[@100,@60000]};
    NSMutableDictionary *query=[NSMutableDictionary dictionary];
    for(id key in input){if(![key isKindOfClass:[NSString class]])return NO;
        if([filterKeys containsObject:key])query[key]=input[key];else if(!limits[key])return NO;}
    NSString *invalid=nil;
    if(!TLinkDiagnosticLogOptions(query,filter,subsystem,category,&invalid)){
        if(failure&&[invalid isEqual:@"log_query_source_unsupported"])*failure=@"log_stream_source_unsupported";return NO;}
    uint64_t value=0;
    for(NSString *key in limits){if(!input[key])continue;NSArray *range=limits[key];
        if(!TLinkDiagnosticLogInteger(input[key],[range[0] unsignedLongLongValue],[range[1] unsignedLongLongValue],value))return NO;
        if([key isEqual:@"maxPendingRows"])options.pendingRows=size_t(value);
        else if([key isEqual:@"maxPendingBytes"])options.pendingBytes=size_t(value);
        else if([key isEqual:@"maxBatchRows"])options.batchRows=size_t(value);
        else if([key isEqual:@"maxBatchBytes"])options.batchBytes=size_t(value);
        else if([key isEqual:@"maxTotalBytes"])options.totalBytes=size_t(value);
        else if([key isEqual:@"flushMs"])options.flushMs=value;else options.durationMs=value;
    }
    return options.valid();
}
static NSDictionary *TLinkDiagnosticStreamCapabilities(){
    return @{@"schema":@"diagnostic_log_stream_capabilities_v1",@"eventSchema":@"diagnostic_log_stream_v1",@"supported":@YES,
        @"source":@"ptios_service_ui",@"runtime":@"ptios_control_app",@"history":@"future_ingestions_only",@"maxActiveStreams":@2,
        @"maxPendingRows":@64,@"maxPendingBytes":@131072,@"maxBatchRows":@16,@"maxBatchBytes":@32768,@"maxTotalBytes":@1048576,
        @"minFlushMs":@50,@"maxFlushMs":@1000,@"maxDurationMs":@60000,@"backpressure":@"drop_new",
        @"deliveryQueue":@"private_serial_off_main",@"cancellation":@"nonblocking_latched_with_one_terminal_event",
        @"systemWideSupported":@NO,@"remoteTransportSupported":@NO,@"crashReportsSupported":@YES,@"crashReportsAPI":@"TLinkDiagnosticCrashReports",@"redaction":@"suppress_sensitive_lines_v1"};
}
struct TLinkDiagnosticStreamRow {__strong NSDictionary *value;explicit TLinkDiagnosticStreamRow(NSDictionary *v):value(v){}};
using TLinkDiagnosticStreamQueue=TLinkDiagnosticLogStreamCore::Queue<std::shared_ptr<TLinkDiagnosticStreamRow>>;
@interface TLinkDiagnosticLogPump:NSObject {
    TLinkDiagnosticLogStreamCore::Options _options;
    TLinkDiagnosticLogQuery::Options _filter;
    NSString *_subsystem,*_category;
    std::unique_ptr<TLinkDiagnosticStreamQueue> _queue;
    std::shared_ptr<TLinkDiagnosticLogStreamCore::Admission> _admission;
    TLinkNativeBudgetPtr _budget;
    dispatch_queue_t _delivery;
    dispatch_source_t _timer;
    BOOL _timerResumed;
    TLinkDiagnosticLogStreamHandler _handler;
}
- (instancetype)initWithOptions:(const TLinkDiagnosticLogStreamCore::Options &)options filter:(const TLinkDiagnosticLogQuery::Options &)filter
                      subsystem:(NSString *)subsystem category:(NSString *)category handler:(TLinkDiagnosticLogStreamHandler)handler
                      admission:(std::shared_ptr<TLinkDiagnosticLogStreamCore::Admission>)admission budget:(TLinkNativeBudgetPtr)budget;
- (BOOL)start;
- (void)offerLine:(NSString *)line timeKnown:(BOOL)known time:(uint64_t)time;
- (void)stop:(TLinkDiagnosticLogStreamCore::Reason)reason;
- (void)schedule;
- (void)drain;
- (BOOL)isFinished;
@end
@interface TLinkDiagnosticLogStream ()
@property(nonatomic,strong) TLinkDiagnosticLogPump *pump;
@property(nonatomic,assign) BOOL armed;
- (instancetype)initWithPump:(TLinkDiagnosticLogPump *)pump;
@end
@implementation TLinkDiagnosticLogStream
- (instancetype)initWithPump:(TLinkDiagnosticLogPump *)pump{self=[super init];if(self)_pump=pump;return self;}
- (void)cancel{if(self.armed)[self.pump stop:TLinkDiagnosticLogStreamCore::Reason::Cancelled];}
- (void)dealloc{if(_armed)[_pump stop:TLinkDiagnosticLogStreamCore::Reason::Cancelled];}
@end
@implementation TLinkDiagnosticLogPump
- (instancetype)initWithOptions:(const TLinkDiagnosticLogStreamCore::Options &)options filter:(const TLinkDiagnosticLogQuery::Options &)filter
                      subsystem:(NSString *)subsystem category:(NSString *)category handler:(TLinkDiagnosticLogStreamHandler)handler
                      admission:(std::shared_ptr<TLinkDiagnosticLogStreamCore::Admission>)admission budget:(TLinkNativeBudgetPtr)budget{
    self=[super init];if(self){_options=options;_filter=filter;_subsystem=[subsystem copy];_category=[category copy];_handler=[handler copy];
        _queue=std::make_unique<TLinkDiagnosticStreamQueue>(options);_admission=std::move(admission);_budget=std::move(budget);
        _delivery=dispatch_queue_create("com.tlinkauto.service-log-stream",DISPATCH_QUEUE_SERIAL);if(!_delivery)return nil;}
    return self;
}
- (void)dealloc{if(_timer){if(!_timerResumed)dispatch_resume(_timer);dispatch_source_cancel(_timer);}}
- (void)observeParent{
    using namespace TLinkDiagnosticLogStreamCore;
    auto budget=std::atomic_load(&_budget);if(!budget)return;
    switch(budget->reason()){
        case TLinkNativeStop::Deadline:[self stop:Reason::Deadline];break;
        case TLinkNativeStop::Cancelled:[self stop:Reason::ParentCancelled];break;
        case TLinkNativeStop::OutputLimit:[self stop:Reason::ParentOutput];break;
        default:break;
    }
}
- (BOOL)start{
    auto budget=std::atomic_load(&_budget);if(!budget||budget->stopped())return NO;
    _timer=dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER,0,0,_delivery);if(!_timer)return NO;
    __weak TLinkDiagnosticLogPump *weakSelf=self;
    dispatch_source_set_event_handler(_timer,^{TLinkDiagnosticLogPump *pump=weakSelf;if(pump)[pump observeParent];});
    const uint64_t interval=std::min<uint64_t>(_options.flushMs,250)*NSEC_PER_MSEC;
    dispatch_source_set_timer(_timer,dispatch_time(DISPATCH_TIME_NOW,(int64_t)interval),interval,10*NSEC_PER_MSEC);
    _timerResumed=YES;dispatch_resume(_timer);return YES;
}
- (void)schedule{
    if(!_queue->requestWork())return;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,(int64_t)(_options.flushMs*NSEC_PER_MSEC)),_delivery,^{[self drain];});
}
- (void)stop:(TLinkDiagnosticLogStreamCore::Reason)reason{_queue->stop(reason);[self schedule];}
- (BOOL)isFinished{return _queue->stats().finished;}
- (void)offerLine:(NSString *)line timeKnown:(BOOL)known time:(uint64_t)time{
    using namespace TLinkDiagnosticLogStreamCore;
    [self observeParent];
    if((_subsystem&&![_subsystem isEqual:@"ptios"])||(_category&&![_category isEqual:@"service_ui"])||
        !TLinkDiagnosticLogQuery::match(_filter,TLinkDiagnosticLogQuery::Severity::Unknown,known,time))return;
    TLinkDiagnosticStreamQueue::Reservation reservation(*_queue);if(!reservation)return;
    @try{try{@autoreleasepool{
        bool shortened=false,suppressed=false;NSString *text=TLinkDiagnosticLogText(line,shortened,suppressed);
        NSDictionary *row=@{@"message":text,@"source":@"ptios_service_ui",@"subsystem":@"ptios",@"category":@"service_ui",@"severity":@"unknown",
            @"ingestedAtMs":known?(id)@(time):[NSNull null],@"timestampSource":@"store_ingestion_wall_epoch_ms",@"truncated":@(shortened),@"redacted":@(suppressed)};
        NSData *json=[NSJSONSerialization dataWithJSONObject:row options:0 error:nil];
        if(!json||json.length>RowBytes){[self stop:Reason::Failed];return;}
        auto box=std::make_shared<TLinkDiagnosticStreamRow>(row);
        if(reservation.commit(box,json.length))[self schedule];
    }}catch(...){[self stop:Reason::Failed];}}@catch(NSException *exception){(void)exception;[self stop:Reason::Failed];}
}
- (NSDictionary *)eventWithKind:(NSString *)kind rows:(NSArray *)rows{
    const auto stats=_queue->stats();
    BOOL truncated=stats.dropped!=0;for(NSDictionary *row in rows)if([row[@"truncated"] boolValue])truncated=YES;
    return @{@"schema":@"diagnostic_log_stream_v1",@"version":@1,@"kind":kind,@"status":@"partial",@"source":@"ptios_service_ui",
        @"entries":[rows copy],@"truncated":@(truncated),@"reason":[NSString stringWithUTF8String:TLinkDiagnosticLogStreamCore::name(stats.reason)],
        @"acceptedEntries":[NSString stringWithFormat:@"%llu",(unsigned long long)stats.accepted],
        @"droppedEntries":[NSString stringWithFormat:@"%llu",(unsigned long long)stats.dropped],
        @"admittedBatchesBeforeEvent":[NSString stringWithFormat:@"%llu",(unsigned long long)stats.admittedBatches],
        @"admittedDataBytesBeforeEvent":[NSString stringWithFormat:@"%llu",(unsigned long long)stats.admittedBytes],
        @"observedMonoMs":@(TLinkNativeNowNs()/1000000),@"history":@"future_ingestions_only",@"order":@"ingestion_oldest_first",
        @"warnings":@[@"legacy_severity_unknown",@"retained_scope_only",@"drop_new_backpressure"],@"redaction":@"suppress_sensitive_lines_v1"};
}
- (void)drain{
    using namespace TLinkDiagnosticLogStreamCore;
    @autoreleasepool{
        [self observeParent];
        auto budget=std::atomic_load(&_budget);if(!budget)return;
        TLinkDiagnosticStreamQueue::Batch batch;
        bool callbackStarted=false;
        @try{try{
            if(_queue->take(batch)){
                NSMutableArray *rows=[NSMutableArray arrayWithCapacity:batch.count];
                for(size_t i=0;i<batch.count;++i)[rows addObject:batch.rows[i].value->value];
                NSDictionary *event=[self eventWithKind:@"batch" rows:rows];NSData *json=[NSJSONSerialization dataWithJSONObject:event options:0 error:nil];
                [self observeParent];
                if(!json){[self stop:Reason::Failed];}
                else if(!budget->outputAllowed(json.length)){[self stop:Reason::ParentOutput];}
                else if(_queue->admitDelivery(json.length)){TLinkNativeBudgetScope scope(budget);callbackStarted=true;_handler(event);}
                else if(_queue->stats().reason==Reason::None)[self stop:Reason::OutputLimit];
            }
        }catch(...){[self stop:callbackStarted?Reason::CallbackFailed:Reason::Failed];}}@catch(NSException *exception){(void)exception;[self stop:callbackStarted?Reason::CallbackFailed:Reason::Failed];}
        _queue->acknowledge();
        if(_queue->claimTerminal()){
            @try{try{
                // Fixed bounded control event is delivered even when data encoding
                // or the parent's output budget failed. It does not carry log text.
                NSDictionary *event=[self eventWithKind:@"end" rows:@[]];_handler(event);
            }catch(...){}}@catch(NSException *exception){(void)exception;}
            _handler=nil;if(_timer){dispatch_source_cancel(_timer);_timer=nil;}
            _queue->finish();std::atomic_store(&_budget,TLinkNativeBudgetPtr{});_admission->release();_admission.reset();return;
        }
        if(_queue->completeWork())[self schedule];
    }
}
@end
