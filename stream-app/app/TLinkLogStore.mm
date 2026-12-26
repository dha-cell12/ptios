#import "TLinkLogStore.h"
#include "../../shared/TLinkDiagnosticLogQueryNative.h"

NSNotificationName const TLinkLogStoreDidAppendNotification = @"TLinkLogStoreDidAppendNotification";

@interface TLinkServiceLogEntry : NSObject
@property(nonatomic,copy) NSString *line;
@property(nonatomic,assign) uint64_t ingestedMs;
@property(nonatomic,assign) BOOL timeKnown;
@end
@implementation TLinkServiceLogEntry
@end

// L2b current native stream implementation (included by current-source fixtures).
#include "TLinkDiagnosticLogStreamNative.inc"

@interface TLinkLogStore ()
@property (nonatomic, strong) NSMutableArray<TLinkServiceLogEntry *> *lines;
@property(nonatomic,assign) uint64_t evictedEntries,clearedEntries;
@property(nonatomic,strong) NSHashTable<TLinkDiagnosticLogPump *> *streams;
@end

@implementation TLinkLogStore

+ (TLinkLogStore *)sharedStore
{
    static TLinkLogStore *store = nil;
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        store = [[TLinkLogStore alloc] init];
    });
    return store;
}

- (instancetype)init
{
    self = [super init];
    if (self) {
        _lines = [NSMutableArray array];
        _maximumLineCount = 500;
    }
    return self;
}

- (void)appendLine:(NSString *)line
{
    if (line.length == 0) return;
    dispatch_async(dispatch_get_main_queue(), ^{
        NSDate *date=[NSDate date];
        NSString *timestamp = [NSDateFormatter localizedStringFromDate:date
                                                             dateStyle:NSDateFormatterNoStyle
                                                             timeStyle:NSDateFormatterMediumStyle];
        TLinkServiceLogEntry *entry=[TLinkServiceLogEntry new];
        entry.line=[NSString stringWithFormat:@"[%@] %@", timestamp, line];
        uint64_t time=0;entry.timeKnown=TLinkDiagnosticLogTime(date,time);entry.ingestedMs=time;
        [self.lines addObject:entry];
        if (self.maximumLineCount > 0 && self.lines.count > self.maximumLineCount) {
            NSRange overflow = NSMakeRange(0, self.lines.count - self.maximumLineCount);
            uint64_t evicted=self.evictedEntries;TLinkDiagnosticLogQuery::add(evicted,overflow.length);self.evictedEntries=evicted;
            [self.lines removeObjectsInRange:overflow];
        }
        for(TLinkDiagnosticLogPump *pump in self.streams.allObjects)[pump offerLine:entry.line timeKnown:entry.timeKnown time:entry.ingestedMs];
        [[NSNotificationCenter defaultCenter] postNotificationName:TLinkLogStoreDidAppendNotification
                                                            object:self];
    });
}

- (NSArray<NSString *> *)allLines
{
    __block NSArray<NSString *> *snapshot = nil;
    const auto copyLines=^{
        NSMutableArray<NSString *> *lines=[NSMutableArray arrayWithCapacity:self.lines.count];
        for(TLinkServiceLogEntry *entry in self.lines)[lines addObject:entry.line];
        snapshot=[lines copy];
    };
    if ([NSThread isMainThread]) {
        copyLines();
    } else {
        dispatch_sync(dispatch_get_main_queue(),copyLines);
    }
    return snapshot ?: @[];
}

- (NSArray<NSString *> *)recentLines:(NSUInteger)count
{
    NSArray<NSString *> *all = [self allLines];
    if (count == 0 || all.count <= count) return all;
    return [all subarrayWithRange:NSMakeRange(all.count - count, count)];
}

- (void)clear
{
    dispatch_async(dispatch_get_main_queue(), ^{
        for(TLinkDiagnosticLogPump *pump in self.streams.allObjects)[pump stop:TLinkDiagnosticLogStreamCore::Reason::SourceCleared];
        uint64_t cleared=self.clearedEntries;TLinkDiagnosticLogQuery::add(cleared,self.lines.count);self.clearedEntries=cleared;
        [self.lines removeAllObjects];
        [[NSNotificationCenter defaultCenter] postNotificationName:TLinkLogStoreDidAppendNotification
                                                            object:self];
    });
}

+ (NSDictionary *)diagnosticQueryCapabilities {return TLinkDiagnosticLogCapabilities();}
+ (NSDictionary *)diagnosticStreamCapabilities {return TLinkDiagnosticStreamCapabilities();}

- (void)dealloc{for(TLinkDiagnosticLogPump *pump in _streams.allObjects)[pump stop:TLinkDiagnosticLogStreamCore::Reason::OwnerClosed];}

- (TLinkDiagnosticLogStream *)streamWithOptions:(NSDictionary *)input handler:(TLinkDiagnosticLogStreamHandler)handler error:(NSDictionary **)error
{
    auto fail=[&](NSString *code)->TLinkDiagnosticLogStream * _Nullable {if(error)*error=TLinkDiagnosticStreamError(code);return nil;};
    @try{try{
        TLinkDiagnosticLogStreamCore::Options options;TLinkDiagnosticLogQuery::Options filter;
        NSString *subsystem=nil,*category=nil,*invalid=nil;
        if(!handler||!TLinkDiagnosticStreamOptions(input,options,filter,&subsystem,&category,&invalid))return fail(invalid?:@"log_stream_invalid_options");
        auto admission=std::make_shared<TLinkDiagnosticLogStreamCore::Admission>();if(!*admission)return fail(@"log_stream_busy");
        auto parent=TLinkCurrentNativeBudget();const auto deadline=TLinkNativeDeadline(double(options.durationMs)/1000);
        auto budget=parent?std::make_shared<TLinkNativeBudget>(deadline,parent):std::make_shared<TLinkNativeBudget>(nullptr,deadline,options.totalBytes);
        if(budget->stopped())return fail(@"log_stream_parent_stopped");TLinkNativeBudgetScope scope(budget);
        TLinkDiagnosticLogPump *pump=[[TLinkDiagnosticLogPump alloc] initWithOptions:options filter:filter subsystem:subsystem category:category handler:handler admission:admission budget:budget];
        if(!pump)return fail(@"log_stream_unavailable");
        // Allocate the caller's ownership handle before starting any callbacks.
        TLinkDiagnosticLogStream *handle=[[TLinkDiagnosticLogStream alloc] initWithPump:pump];if(!handle)return fail(@"log_stream_unavailable");
        __block BOOL started=NO;
        const auto attach=^{@try{try{
            if(TLinkNativeStopped())return;
            if(!self.streams)self.streams=[NSHashTable weakObjectsHashTable];
            if(!self.streams)return;
            NSArray *previous=self.streams.allObjects;[self.streams removeAllObjects];
            for(TLinkDiagnosticLogPump *active in previous)if(![active isFinished])[self.streams addObject:active];
            if(self.streams.count>=2)return;
            [self.streams addObject:pump];started=[pump start];
            if(!started)[self.streams removeObject:pump];
        }catch(...){}}@catch(NSException *exception){(void)exception;}};
        if([NSThread isMainThread])attach();else TLinkNativeDispatchSync(dispatch_get_main_queue(),attach);
        if(!started)return fail(@"log_stream_unavailable");
        handle.armed=YES;
        return handle;
    }catch(...){return fail(@"log_stream_failed");}}@catch(NSException *exception){(void)exception;return fail(@"log_stream_failed");}
}

- (NSDictionary *)queryWithOptions:(NSDictionary *)input
{
    using namespace TLinkDiagnosticLogQuery;
    @try{try{
        Options options;NSString *subsystem=nil,*category=nil,*optionFailure=nil;
        if(!TLinkDiagnosticLogOptions(input,options,&subsystem,&category,&optionFailure))return TLinkDiagnosticLogError(optionFailure?:@"log_query_invalid_options");
        Admission admission;if(!admission)return TLinkDiagnosticLogError(@"log_query_busy");
        auto parent=TLinkCurrentNativeBudget();
        auto budget=parent?std::make_shared<TLinkNativeBudget>(TLinkNativeDeadline(double(options.timeoutMs)/1000),parent):
            std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(double(options.timeoutMs)/1000),options.maxBytes);
        TLinkNativeBudgetScope scope(budget);
        auto stopped=[&]()->NSString * _Nullable {switch(budget->reason()){
            case TLinkNativeStop::Deadline:return @"log_query_timeout";case TLinkNativeStop::Cancelled:return @"log_query_cancelled";
            case TLinkNativeStop::OutputLimit:return @"log_query_output_limit";default:return nil;}};
        if(NSString *code=stopped())return TLinkDiagnosticLogError(code);
        __block NSArray<TLinkServiceLogEntry *> *snapshot=nil;
        __block NSUInteger retained=0;__block uint64_t evicted=0,cleared=0;
        __block BOOL captureFailed=NO;
        const auto capture=^{
            @try{try{
            if(TLinkNativeStopped())return;
            retained=self.lines.count;evicted=self.evictedEntries;cleared=self.clearedEntries;
            const NSUInteger count=MIN(retained,options.maxScanLines),start=retained-count;
            snapshot=[[self.lines subarrayWithRange:NSMakeRange(start,count)] copy];
            }catch(...){captureFailed=YES;}}@catch(NSException *exception){(void)exception;captureFailed=YES;}
        };
        if([NSThread isMainThread])capture();else TLinkNativeDispatchSync(dispatch_get_main_queue(),capture);
        if(NSString *code=stopped())return TLinkDiagnosticLogError(code);
        if(captureFailed||!snapshot)return TLinkDiagnosticLogError(@"log_query_unavailable");
        NSMutableArray *rows=[NSMutableArray arrayWithCapacity:MIN(snapshot.count,options.maxLines)];
        Output output(options);NSUInteger scanned=0,matched=0,redacted=0,invalid=0;bool truncated=retained>snapshot.count;
        const bool sourceMatches=(!subsystem||[subsystem isEqual:@"ptios"])&&(!category||[category isEqual:@"service_ui"]);
        for(TLinkServiceLogEntry *entry in [snapshot reverseObjectEnumerator]){@autoreleasepool{
            if(NSString *code=stopped())return TLinkDiagnosticLogError(code);++scanned;
            if(!sourceMatches||!match(options,Severity::Unknown,entry.timeKnown,entry.ingestedMs))continue;
            ++matched;bool shortened=false,suppressed=false;
            NSString *text=TLinkDiagnosticLogText(entry.line,shortened,suppressed);
            NSDictionary *row=@{@"message":text,@"source":@"ptios_service_ui",@"subsystem":@"ptios",@"category":@"service_ui",
                @"severity":@"unknown",@"ingestedAtMs":entry.timeKnown?(id)@(entry.ingestedMs):[NSNull null],
                @"timestampSource":@"store_ingestion_wall_epoch_ms",@"truncated":@(shortened),@"redacted":@(suppressed)};
            NSData *encoded=[NSJSONSerialization dataWithJSONObject:row options:0 error:nil];
            if(!encoded){++invalid;truncated=true;continue;}
            if(!output.admit(encoded.length)){truncated=true;break;}
            [rows addObject:row];truncated=truncated||shortened;if(suppressed)++redacted;
        }}
        NSDictionary *result=@{@"ok":@YES,@"schema":@"diagnostic_log_query_v1",@"version":@1,@"status":@"partial",
            @"source":@"ptios_service_ui",@"scope":@"this_process_retained_service_ui_entries",@"order":@"ingestion_oldest_first",
            @"queriedAtMonoMs":@(TLinkNativeNowNs()/1000000),@"entries":[[rows reverseObjectEnumerator] allObjects],@"truncated":@(truncated),
            @"scannedEntries":@(scanned),@"matchedInScan":@(matched),@"redactedEntries":@(redacted),@"invalidEntries":@(invalid),
            @"retainedEntries":[NSString stringWithFormat:@"%llu",(unsigned long long)retained],
            @"droppedRetainedEntries":[NSString stringWithFormat:@"%llu",(unsigned long long)evicted],
            @"clearedEntries":[NSString stringWithFormat:@"%llu",(unsigned long long)cleared],
            @"maxBytes":@(options.maxBytes),@"maxLines":@(options.maxLines),@"maxScanLines":@(options.maxScanLines),
            @"warnings":@[@"retained_scope_only",@"legacy_severity_unknown",@"wall_clock_may_change",@"pending_queue_not_counted"],
            @"streamSupported":@YES,@"crashReportsSupported":@YES,@"crashReportsAPI":@"TLinkDiagnosticCrashReports",@"redaction":@"suppress_sensitive_lines_v1"};
        NSData *json=[NSJSONSerialization dataWithJSONObject:result options:0 error:nil];
        if(!json||json.length>options.maxBytes||!budget->outputAllowed(json.length))return TLinkDiagnosticLogError(@"log_query_output_limit");
        if(NSString *code=stopped())return TLinkDiagnosticLogError(code);return result;
    }catch(...){return TLinkDiagnosticLogError(@"log_query_failed");}}@catch(NSException *exception){(void)exception;return TLinkDiagnosticLogError(@"log_query_failed");}
}

@end
