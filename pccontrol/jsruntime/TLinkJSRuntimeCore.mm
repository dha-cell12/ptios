#import "TLinkJSRuntimeCore.h"
#import "TLinkautoDeviceBridge.h"
#import "../../shared/jsruntime/TLinkJSSDKBootstrap.h"
#import "../TLinkTaskContext.h"
#import "../../shared/TLinkSmartWaitPrelude.h"
#include "../../shared/TLinkTouchProfilePrelude.h"
#import <os/lock.h>
#include <atomic>
#include <dlfcn.h>
#include <math.h>
#include "../../shared/TLinkConsoleLogBudget.h"
#include "../../shared/TLinkConsoleLogBatch.h"
#include "../../shared/TLinkConsoleLogVectorIO.h"
#include "../../shared/TLinkConsoleLogRetention.h"
#include "../../shared/TLinkJSConsolePrelude.h"
#include "../../shared/TLinkConsoleDrainTicket.inc"
#include <sys/uio.h>
#include <unistd.h>

typedef bool (*TLinkautoJSShouldTerminateCallback)(JSContextRef ctx, void *opaque);
typedef void (*TLinkautoJSSetExecutionTimeLimitFn)(JSContextGroupRef group, double limit, TLinkautoJSShouldTerminateCallback callback, void *opaque);
typedef void (*TLinkautoJSClearExecutionTimeLimitFn)(JSContextGroupRef group);

@protocol TLinkJSRuntimeFacadePrivate <NSObject>
- (void)beginOwnedHandleTracking;
- (void)releaseOwnedHandles;
- (void)recordLastScriptError:(NSString *)message;
- (void)showDebugToast:(NSString *)message type:(int)type;
- (NSDictionary *)executeNativeRequest:(NSString *)method arguments:(NSArray *)arguments;
@end


struct TLinkautoJSCancelState {
    std::atomic<bool> aborted;
};

struct TLinkautoJSWatchdogProbeState {
    std::atomic<int> callbacks;
};

static const double kTLinkautoJSWatchdogInterval = 0.1;
static const unsigned long long kTLinkautoJSMaxConsoleLogBytes = 512 * 1024;
static const unsigned long long kTLinkautoJSMaxBundleFileBytes = 512 * 1024;
static const unsigned long long kTLinkautoJSMaxStorageFileBytes = 512 * 1024;

static bool TLinkautoJSShouldTerminate(JSContextRef ctx, void *opaque) {
    (void)ctx;
    TLinkautoJSCancelState *state = (TLinkautoJSCancelState *)opaque;
    return state && state->aborted.load(std::memory_order_acquire);
}

static bool TLinkautoJSWatchdogProbeCallback(JSContextRef ctx, void *opaque) {
    (void)ctx;
    TLinkautoJSWatchdogProbeState *state = (TLinkautoJSWatchdogProbeState *)opaque;
    if (state) {
        state->callbacks.fetch_add(1, std::memory_order_relaxed);
    }
    return false;
}

static BOOL TLinkautoJSRunWatchdogSelfTest(TLinkautoJSSetExecutionTimeLimitFn setLimit, TLinkautoJSClearExecutionTimeLimitFn clearLimit) {
    if (!setLimit || !clearLimit) return NO;
    TLinkautoJSWatchdogProbeState state;
    state.callbacks.store(0, std::memory_order_relaxed);
    JSGlobalContextRef ctx = JSGlobalContextCreate(NULL);
    if (!ctx) return NO;
    JSContextGroupRef group = JSContextGetGroup(ctx);
    setLimit(group, 0.001, TLinkautoJSWatchdogProbeCallback, &state);
    JSStringRef script = JSStringCreateWithUTF8CString("var end = Date.now() + 20; var x = 0; while (Date.now() < end) { x++; } x;");
    JSValueRef exception = NULL;
    JSEvaluateScript(ctx, script, NULL, NULL, 1, &exception);
    JSStringRelease(script);
    clearLimit(group);
    JSGlobalContextRelease(ctx);
    return exception == NULL && state.callbacks.load(std::memory_order_relaxed) > 0;
}

static BOOL TLinkautoJSWatchdogCapability(TLinkautoJSSetExecutionTimeLimitFn setLimit, TLinkautoJSClearExecutionTimeLimitFn clearLimit) {
    static dispatch_once_t onceToken;
    static BOOL capable = NO;
    dispatch_once(&onceToken, ^{
        capable = TLinkautoJSRunWatchdogSelfTest(setLimit, clearLimit);
    });
    return capable;
}

static BOOL TLinkautoJSIsFiniteNumber(double value) {
    return isfinite(value);
}

static NSString *TLinkautoJSSanitizeFileComponent(NSString *value) {
    if (![value isKindOfClass:[NSString class]] || [value length] == 0) return @"script";
    NSCharacterSet *invalid = [[NSCharacterSet characterSetWithCharactersInString:@"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-"] invertedSet];
    NSString *joined = [[value componentsSeparatedByCharactersInSet:invalid] componentsJoinedByString:@"_"];
    return [joined length] > 0 ? joined : @"script";
}

// BEGIN console vector capacity.
static size_t TLinkConsoleLogVectorCapacity(void) {
    static const size_t capacity=TLinkConsoleLogVectorIO::VectorLimit(sysconf(_SC_IOV_MAX));
    return capacity;
}
// END console vector capacity.

struct TLinkConsoleLogEntry {
    // Payload references must retire before the admission permit.
    std::shared_ptr<TLinkConsoleLogPermit> permit;
    NSData *data;
    NSString *runPath,*latestPath,*runId,*systemLevel,*systemMessage;
    TLinkConsoleLogEntry(NSData *value,NSString *run,NSString *latest,NSString *identifier,NSString *level,NSString *message,std::shared_ptr<TLinkConsoleLogPermit> charge)
        :permit(std::move(charge)),data(value),runPath(run),latestPath(latest),runId(identifier),systemLevel(level),systemMessage(message){}
};

@interface TLinkJSRuntimeCore () <TLinkConsoleDrainOwner> {
    TLinkautoJSCancelState *_cancelState;
    NSCondition *_sleepCondition;
    BOOL _running;
    NSString *_runId;
    NSString *_bundlePath;
    NSDictionary *_manifest;
    NSString *_consoleLogPath;
    NSString *_consoleLatestLogPath;
    JSContext *_context;
    
    TLinkautoJSSetExecutionTimeLimitFn _setExecutionTimeLimit;
    TLinkautoJSClearExecutionTimeLimitFn _clearExecutionTimeLimit;
    BOOL _watchdogAvailable;
    
    dispatch_queue_t _logQueue;
    os_unfair_lock _logStateLock;
    BOOL _acceptingLogs;
    uint64_t _logGeneration;
    std::shared_ptr<TLinkConsoleLogBudget> _logBudget; // Old formatters stay charged across run changes.
    std::vector<std::shared_ptr<TLinkConsoleLogEntry>> _logPending;
    TLinkConsoleDrainSchedule _logSchedule;
}

- (void)prepareConsoleLogFiles;
- (BOOL)appendConsoleData:(NSData *)data toConsolePath:(NSString *)path;
- (BOOL)writeConsoleData:(NSData *)data runPath:(NSString *)runPath latestPath:(NSString *)latestPath;
- (BOOL)appendConsoleVectorBatch:(const std::vector<std::shared_ptr<TLinkConsoleLogEntry>> &)batch begin:(size_t)begin count:(size_t)count toConsolePath:(NSString *)path;
- (uint64_t)writeConsoleBatch:(const std::vector<std::shared_ptr<TLinkConsoleLogEntry>> &)batch toConsolePath:(NSString *)path;
- (BOOL)emitConsoleSystemLog:(const TLinkConsoleLogEntry &)entry;
- (void)drainConsoleLogs;
- (void)drainConsoleLogsForToken:(uint64_t)token;
- (void)abandonConsoleLogsForToken:(uint64_t)token;
- (BOOL)canAcceptConsoleLog;
- (void)beginConsoleLogging;
- (void)finishConsoleLogging;
- (void)appendConsoleLogWithLevel:(NSString *)level message:(NSString *)message;
- (NSDictionary *)bundleTextForRelativePath:(NSString *)relativePath;
- (void)installWatchdogForContext:(JSContext *)context;
- (void)clearWatchdogForContext:(JSContext *)context;
@end

@implementation TLinkJSRuntimeCore

- (instancetype)init {
    self = [super init];
    if (self) {
        _cancelState = new TLinkautoJSCancelState();
        _cancelState->aborted.store(false, std::memory_order_relaxed);
        _sleepCondition = [[NSCondition alloc] init];
        _running = NO;
        
        _setExecutionTimeLimit = (TLinkautoJSSetExecutionTimeLimitFn)dlsym(RTLD_DEFAULT, "JSContextGroupSetExecutionTimeLimit");
        _clearExecutionTimeLimit = (TLinkautoJSClearExecutionTimeLimitFn)dlsym(RTLD_DEFAULT, "JSContextGroupClearExecutionTimeLimit");
        _watchdogAvailable = TLinkautoJSWatchdogCapability(_setExecutionTimeLimit, _clearExecutionTimeLimit);
        
        _logQueue = dispatch_queue_create("com.tlinkauto.js.log", DISPATCH_QUEUE_SERIAL);
        _logStateLock = OS_UNFAIR_LOCK_INIT;
        _acceptingLogs = NO;
        _logGeneration = 0;
        _logBudget = std::make_shared<TLinkConsoleLogBudget>();
    }
    return self;
}

- (void)dealloc {
    delete _cancelState;
}

- (BOOL)running { return _running; }
- (NSString *)runId { return _runId ?: @""; }
- (BOOL)watchdogAvailable { return _watchdogAvailable; }
- (NSString *)currentBundlePath { return _bundlePath ?: @""; }
- (NSString *)currentConsoleLogPath { return _consoleLogPath ?: @""; }
- (NSString *)currentConsoleLatestLogPath { return _consoleLatestLogPath ?: @""; }
- (NSDictionary *)currentManifest { return _manifest ?: @{}; }

- (void)throwError:(NSString *)message {
    if (!_context) return;
    JSValue *err = [JSValue valueWithNewErrorFromMessage:message inContext:_context];
    _context.exception = err;
}

- (BOOL)isAborted {
    return _cancelState->aborted.load(std::memory_order_acquire);
}

- (void)requestStop {
    _cancelState->aborted.store(true, std::memory_order_release);
    [_sleepCondition lock];
    [_sleepCondition broadcast];
    [_sleepCondition unlock];
}

- (void)setAbortExceptionIfNeeded {
    if (![self isAborted] || !_context) return;
    if (_context.exception && ![_context.exception isUndefined] && ![_context.exception isNull]) return;
    JSValue *err = [JSValue valueWithNewErrorFromMessage:@"Script aborted" inContext:_context];
    err[@"isCancellation"] = @YES;
    _context.exception = err;
}

- (BOOL)interruptibleSleepMs:(double)ms {
    if (!TLinkautoJSIsFiniteNumber(ms) || ms < 0) {
        [self throwError:@"sleep(ms) requires a finite non-negative number"];
        return false;
    }
    if (ms > 24.0 * 60.0 * 60.0 * 1000.0) ms = 24.0 * 60.0 * 60.0 * 1000.0;
    NSDate *deadline = [NSDate dateWithTimeIntervalSinceNow:(ms / 1000.0)];
    [_sleepCondition lock];
    while (![self isAborted]) {
        if (![_sleepCondition waitUntilDate:deadline]) break;
    }
    [_sleepCondition unlock];
    [self setAbortExceptionIfNeeded];
    return ![self isAborted];
}

- (void)prepareConsoleLogFiles {
    _consoleLogPath = nil;
    _consoleLatestLogPath = nil;
    if (![_bundlePath isKindOfClass:[NSString class]] || [_bundlePath length] == 0 ||
        ![_runId isKindOfClass:[NSString class]] || [_runId length] == 0) {
        return;
    }

    NSString *dir = [_bundlePath stringByAppendingPathComponent:@"_logs"];
    NSError *mkdirError = nil;
    if (![[NSFileManager defaultManager] createDirectoryAtPath:dir
                                  withIntermediateDirectories:YES
                                                   attributes:nil
                                                        error:&mkdirError]) {
        NSLog(@"com.tlinkauto.jsruntime: unable to create log directory: %@", mkdirError);
        return;
    }

    _consoleLogPath = [dir stringByAppendingPathComponent:
        [NSString stringWithFormat:@"%@.log", TLinkautoJSSanitizeFileComponent(_runId)]];
    _consoleLatestLogPath = [dir stringByAppendingPathComponent:@"latest.log"];

    NSString *header = [NSString stringWithFormat:@"[%@] run %@ started\n", [NSDate date], _runId];
    [header writeToFile:_consoleLogPath atomically:YES encoding:NSUTF8StringEncoding error:nil];
    [header writeToFile:_consoleLatestLogPath atomically:YES encoding:NSUTF8StringEncoding error:nil];
}

- (BOOL)appendConsoleData:(NSData *)data toConsolePath:(NSString *)path {
    if (![path isKindOfClass:[NSString class]] || [path length] == 0 ||
        ![data isKindOfClass:[NSData class]]) {
        return NO;
    }

    NSDictionary *attrs = [[NSFileManager defaultManager] attributesOfItemAtPath:path error:nil];
    if ([attrs[NSFileSize] unsignedLongLongValue] > kTLinkautoJSMaxConsoleLogBytes) {
        [[NSFileManager defaultManager] removeItemAtPath:path error:nil];
    }

    if (![[NSFileManager defaultManager] fileExistsAtPath:path]) {
        return [data writeToFile:path atomically:YES];
    }

    NSFileHandle *handle = [NSFileHandle fileHandleForWritingAtPath:path];
    if (!handle) return NO;
    @try {
        [handle seekToEndOfFile];
        [handle writeData:data];
    } @finally {
        [handle closeFile];
    }
    return YES;
}

- (BOOL)writeConsoleData:(NSData *)data runPath:(NSString *)runPath latestPath:(NSString *)latestPath {
    BOOL runOK=NO,latestOK=NO;
    @try {try {runOK=[self appendConsoleData:data toConsolePath:runPath];}catch(...) {}} @catch(__unused NSException *exception) {}
    @try {try {latestOK=[self appendConsoleData:data toConsolePath:latestPath];}catch(...) {}} @catch(__unused NSException *exception) {}
    return runOK&&latestOK;
}

- (BOOL)appendConsoleVectorBatch:(const std::vector<std::shared_ptr<TLinkConsoleLogEntry>> &)batch begin:(size_t)begin count:(size_t)count toConsolePath:(NSString *)path {
    if(![path isKindOfClass:[NSString class]]||!path.length||begin>batch.size()||!count||count>batch.size()-begin||count>TLinkConsoleLogVectorIO::MaxVectors)return NO;
    std::array<TLinkConsoleLogVectorIO::Span,TLinkConsoleLogVectorIO::MaxVectors> spans{};
    for(size_t n=0;n<count;++n){
        NSData *data=batch[begin+n]->data;
        spans[n]=TLinkConsoleLogVectorIO::Span((const uint8_t *)data.bytes,data.length);
    }
    size_t total=0;if(TLinkConsoleLogVectorIO::Validate(spans.data(),count,total))return NO;
    NSDictionary *attrs=[[NSFileManager defaultManager] attributesOfItemAtPath:path error:nil];
    if([attrs[NSFileSize] unsignedLongLongValue]>kTLinkautoJSMaxConsoleLogBytes)
        [[NSFileManager defaultManager] removeItemAtPath:path error:nil];
    if(![[NSFileManager defaultManager] fileExistsAtPath:path]){
        // Preserve the original atomic creation/replacement path. Only this
        // fallback materializes the bounded complete group.
        NSMutableData *joined=[NSMutableData dataWithCapacity:total];if(!joined)return NO;
        for(size_t n=0;n<count;++n)[joined appendBytes:spans[n].bytes length:spans[n].length];
        return [joined writeToFile:path atomically:YES];
    }
    NSFileHandle *handle=[NSFileHandle fileHandleForWritingAtPath:path];if(!handle)return NO;
    @try {
        [handle seekToEndOfFile];
        const int fd=handle.fileDescriptor;if(fd<0)return NO;
        const auto output=TLinkConsoleLogVectorIO::WriteAll(spans.data(),count,TLinkConsoleLogVectorCapacity(),
            [fd](const TLinkConsoleLogVectorIO::Span *parts,size_t number)->int64_t {
                std::array<struct iovec,TLinkConsoleLogVectorIO::MaxVectors> vectors{};
                for(size_t n=0;n<number;++n){vectors[n].iov_base=const_cast<uint8_t *>(parts[n].bytes);vectors[n].iov_len=parts[n].length;}
                return ::writev(fd,vectors.data(),(int)number);
            });
        return !output.error&&!output.zeroWrite;
    } @finally {[handle closeFile];}
}

- (uint64_t)writeConsoleBatch:(const std::vector<std::shared_ptr<TLinkConsoleLogEntry>> &)batch toConsolePath:(NSString *)path {
    if(![path isKindOfClass:[NSString class]]||!path.length)return TLinkConsoleLogBatchMask(0,batch.size());
    uint64_t failed=0;
    for(size_t begin=0;begin<batch.size();){
        size_t count=1;
        BOOL written=NO;
        @autoreleasepool {
        @try {try {
            const uint64_t bytes=[[[NSFileManager defaultManager] attributesOfItemAtPath:path error:nil][NSFileSize] unsignedLongLongValue];
            // An already-oversize file uses the original one-line rotation path,
            // including its behavior when remove fails. Replan the next group.
            if(bytes<=kTLinkautoJSMaxConsoleLogBytes)
                count=TLinkConsoleLogBatchCount(bytes,kTLinkautoJSMaxConsoleLogBytes,batch.size()-begin,[&batch,begin](size_t n){return batch[begin+n]->data.length;});
            if(count>1)written=[self appendConsoleVectorBatch:batch begin:begin count:count toConsolePath:path];
            else written=[self appendConsoleData:batch[begin]->data toConsolePath:path];
        }catch(...) {}} @catch(__unused NSException *exception) {}
        }
        // A failed group is not replayed: it may already have written bytes.
        if(!written)failed|=TLinkConsoleLogBatchMask(begin,count);
        begin+=count;
    }
    return failed;
}

- (BOOL)emitConsoleSystemLog:(const TLinkConsoleLogEntry &)entry {
    @autoreleasepool {
    @try {try {
        NSLog(@"com.tlinkauto.jsruntime[%@][%@]: %@",entry.runId?:@"",entry.systemLevel,entry.systemMessage);
        return YES;
    }catch(...) {}} @catch(__unused NSException *exception) {}
    return NO;
    }
}

- (void)abandonConsoleLogsForToken:(uint64_t)token {
    std::vector<std::shared_ptr<TLinkConsoleLogEntry>> retired;
    os_unfair_lock_lock(&_logStateLock);
    if(_logSchedule.retire(token))retired.swap(_logPending);
    os_unfair_lock_unlock(&_logStateLock);
    // Destructors and budget callbacks may reenter the logger.
    for(auto &entry:retired){_logBudget->dropped();entry.reset();}
}

- (void)drainConsoleLogs {
    os_unfair_lock_lock(&_logStateLock);
    const uint64_t token=_logSchedule.current();
    os_unfair_lock_unlock(&_logStateLock);
    if(token)[self drainConsoleLogsForToken:token];
}

- (void)drainConsoleLogsForToken:(uint64_t)token {
    for(;;){
        std::vector<std::shared_ptr<TLinkConsoleLogEntry>> batch;
        os_unfair_lock_lock(&_logStateLock);
        if(!_logSchedule.matches(token)){os_unfair_lock_unlock(&_logStateLock);return;}
        if(_logPending.empty()){
            _logSchedule.retire(token);
            os_unfair_lock_unlock(&_logStateLock);
            return;
        }
        batch.swap(_logPending);
        os_unfair_lock_unlock(&_logStateLock);
        @autoreleasepool {
            uint64_t failed=TLinkConsoleLogBatchMask(0,batch.size());
            @try {try {
                for(const auto &entry:batch)if(![self emitConsoleSystemLog:*entry])_logBudget->systemFailed();
                const uint64_t runFailed=[self writeConsoleBatch:batch toConsolePath:batch.front()->runPath];
                const uint64_t latestFailed=[self writeConsoleBatch:batch toConsolePath:batch.front()->latestPath];
                failed=runFailed|latestFailed;
            }catch(...) {}} @catch(__unused NSException *exception) {}
            @finally {
                for(size_t n=0;n<batch.size();++n){
                    if(failed&(uint64_t(1)<<n))_logBudget->failed();
                    auto permit=std::move(batch[n]->permit);
                    batch[n].reset(); // Retire the payload before reopening its slot.
                    permit->finish();
                }
            }
        }
    }
}

- (BOOL)canAcceptConsoleLog {
    os_unfair_lock_lock(&_logStateLock);
    const BOOL accepting=_acceptingLogs;
    os_unfair_lock_unlock(&_logStateLock);
    if(!accepting)return NO;
    if(_logBudget->snapshot().pending<TLinkConsoleLogMaxPending)return YES;
    _logBudget->dropped();return NO;
}

- (void)beginConsoleLogging {
    os_unfair_lock_lock(&_logStateLock);
    if(_logGeneration!=UINT64_MAX){++_logGeneration;_acceptingLogs=YES;}
    os_unfair_lock_unlock(&_logStateLock);
}

- (NSDictionary *)currentConsoleLogStats {
    const auto stats=_logBudget->snapshot();
    return @{@"accepted":@(stats.accepted),@"dropped":@(stats.dropped),@"truncated":@(stats.truncated),@"writeFailures":@(stats.writeFailures),
        @"systemFailures":@(stats.systemFailures),@"pendingSystemBytesReserved":@(stats.pending*TLinkConsoleLogSystemBytes),@"pendingTotalBytesReserved":@(stats.pending*TLinkConsoleLogEntryBytes),
        @"maxPendingTotalBytes":@(TLinkConsoleLogMaxPending*TLinkConsoleLogEntryBytes),@"maxSystemTextBytes":@(TLinkConsoleLogSystemBytes),
        @"pendingLines":@(stats.pending),@"pendingBytesReserved":@(stats.pending*TLinkConsoleLogLineBytes),@"peakPendingLines":@(stats.peakPending),
        @"maxPendingLines":@(TLinkConsoleLogMaxPending),@"maxPendingBytes":@(TLinkConsoleLogMaxPending*TLinkConsoleLogLineBytes),@"maxLineBytes":@(TLinkConsoleLogLineBytes)};
}

- (void)finishConsoleLogging {
    os_unfair_lock_lock(&_logStateLock);
    _acceptingLogs=NO;
    NSString *runId=_runId,*runPath=_consoleLogPath,*latestPath=_consoleLatestLogPath;
    os_unfair_lock_unlock(&_logStateLock);
    dispatch_sync(_logQueue, ^{
        // Settle published work even if a copied enqueue block never ran.
        [self drainConsoleLogs];
        const auto stats=_logBudget->snapshot();
        if(stats.dropped||stats.truncated||stats.writeFailures||stats.systemFailures){
            @autoreleasepool {
                NSString *line=[NSString stringWithFormat:@"[%@][%@][warn] console logger lifetime totals: dropped=%llu truncated=%llu writeFailures=%llu systemFailures=%llu\n",[NSDate date],runId?:@"",(unsigned long long)stats.dropped,(unsigned long long)stats.truncated,(unsigned long long)stats.writeFailures,(unsigned long long)stats.systemFailures];
                NSData *data=[line dataUsingEncoding:NSUTF8StringEncoding];
                if(data&&data.length<=TLinkConsoleLogLineBytes)[self writeConsoleData:data runPath:runPath latestPath:latestPath];
                @try {try {NSLog(@"com.tlinkauto.jsruntime: %@",line);}catch(...) {}} @catch(__unused NSException *exception) {}
            }
        }
    });
}

- (void)appendConsoleLogWithLevel:(NSString *)level message:(NSString *)message {
    os_unfair_lock_lock(&_logStateLock);
    if(!_acceptingLogs){os_unfair_lock_unlock(&_logStateLock);return;}
    const uint64_t generation=_logGeneration;
    NSString *runId=_runId,*runPath=_consoleLogPath,*latestPath=_consoleLatestLogPath;
    os_unfair_lock_unlock(&_logStateLock);
    @autoreleasepool {
    @try {try {
        auto permit=TLinkConsoleLogPermit::acquire(_logBudget);if(!permit)return;
        NSString *input=[message isKindOfClass:[NSString class]]?message:[message description];input=input?:@"";
        const NSUInteger count=TLinkConsoleLogPrefix(input.length,TLinkConsoleLogMessageUnits,[input](size_t i){return [input characterAtIndex:i];});
        BOOL truncated=count<input.length;
        NSString *systemMessage=[[input substringToIndex:count] copy];
        if(truncated)systemMessage=[systemMessage stringByAppendingString:@" [truncated]"];
        NSString *safeMessage=[systemMessage stringByReplacingOccurrencesOfString:@"\r" withString:@"\\r"];
        NSString *levelInput=[level isKindOfClass:[NSString class]]?level:(level?@"":@"log");
        const NSUInteger levelCount=TLinkConsoleLogPrefix(levelInput.length,TLinkConsoleLogLevelUnits,[levelInput](size_t i){return [levelInput characterAtIndex:i];});
        truncated=truncated||levelCount<levelInput.length;
        NSString *safeLevel=TLinkautoJSSanitizeFileComponent([levelInput substringToIndex:levelCount]);
        NSString *rawLevel=[level isKindOfClass:[NSString class]]?level:(level?[level description]:@"log");rawLevel=rawLevel?:@"";
        const NSUInteger systemLevelCount=TLinkConsoleLogPrefix(rawLevel.length,TLinkConsoleLogLevelUnits,[rawLevel](size_t i){return [rawLevel characterAtIndex:i];});
        truncated=truncated||systemLevelCount<rawLevel.length;
        NSString *systemLevel=[[rawLevel substringToIndex:systemLevelCount] copy];
        if((systemLevel.length+systemMessage.length)*sizeof(unichar)>TLinkConsoleLogSystemBytes){_logBudget->dropped();return;}
        NSString *line=[NSString stringWithFormat:@"[%@][%@][%@] %@\n",[NSDate date],runId?:@"",safeLevel,safeMessage];
        NSData *data=[line dataUsingEncoding:NSUTF8StringEncoding];
        if(!data||data.length>TLinkConsoleLogLineBytes){_logBudget->dropped();return;}
        auto entry=std::make_shared<TLinkConsoleLogEntry>(data,runPath,latestPath,runId,systemLevel,systemMessage,permit);
        // The ticket outlives publication unlock, including enqueue unwind.
        std::shared_ptr<TLinkConsoleDrainTicket> ticket;
        TLinkConsoleDrainSchedule::Lease lease{0,false};
        BOOL inserted=NO,committed=NO;
        os_unfair_lock_lock(&_logStateLock);
        @try {
            if(!_acceptingLogs||generation!=_logGeneration){_logBudget->dropped();return;}
            lease=_logSchedule.prepare();
            if(!lease){_acceptingLogs=NO;_logBudget->dropped();return;}
            if(lease.starts)ticket=std::make_shared<TLinkConsoleDrainTicket>(self,lease.token);
            _logPending.push_back(entry);inserted=YES;
            if(lease.starts){
                dispatch_async(_logQueue, ^{ticket->run();});
                if(ticket.use_count()==1){_logBudget->dropped();return;}
            }
            _logBudget->accepted(truncated);committed=YES;
        } @finally {
            if(!committed){if(inserted)_logPending.pop_back();_logSchedule.rollback(lease);}
            os_unfair_lock_unlock(&_logStateLock);
        }
    }catch(...) {_logBudget->dropped();}} @catch(__unused NSException *exception) {_logBudget->dropped();}
    }
}

- (NSDictionary *)bundleTextForRelativePath:(NSString *)relativePath {
    NSString *bundlePath = [_bundlePath stringByStandardizingPath];
    if (![bundlePath isKindOfClass:[NSString class]] || [bundlePath length] == 0) {
        return @{ @"ok": @NO, @"error": @"bundle path is unavailable" };
    }
    if (![relativePath isKindOfClass:[NSString class]] || [relativePath length] == 0) {
        return @{ @"ok": @NO, @"error": @"module path is required" };
    }
    if ([relativePath hasPrefix:@"/"] || [relativePath rangeOfString:@"\0"].location != NSNotFound) {
        return @{ @"ok": @NO, @"error": @"module path must be bundle-relative" };
    }

    NSString *candidate = [[bundlePath stringByAppendingPathComponent:relativePath] stringByStandardizingPath];
    NSString *prefix = [bundlePath hasSuffix:@"/"] ? bundlePath : [bundlePath stringByAppendingString:@"/"];
    if (![candidate hasPrefix:prefix]) {
        return @{ @"ok": @NO, @"error": @"module path escapes bundle" };
    }

    NSString *extension = [[candidate pathExtension] lowercaseString];
    if (!([extension isEqualToString:@"js"] || [extension isEqualToString:@"json"])) {
        return @{ @"ok": @NO, @"error": @"module extension must be .js or .json" };
    }

    NSDictionary *attrs = [[NSFileManager defaultManager] attributesOfItemAtPath:candidate error:nil];
    if (!attrs) {
        return @{ @"ok": @NO, @"error": @"module file not found", @"path": candidate ?: @"" };
    }
    if ([attrs[NSFileSize] unsignedLongLongValue] > kTLinkautoJSMaxBundleFileBytes) {
        return @{ @"ok": @NO, @"error": @"module file is too large", @"path": candidate ?: @"" };
    }

    NSError *readError = nil;
    NSString *source = [NSString stringWithContentsOfFile:candidate
                                                  encoding:NSUTF8StringEncoding
                                                     error:&readError];
    if (!source) {
        return @{ @"ok": @NO,
                  @"error": readError.localizedDescription ?: @"failed to read module",
                  @"path": candidate ?: @"" };
    }

    NSString *canonical = [candidate substringFromIndex:[prefix length]];
    return @{ @"ok": @YES,
              @"path": candidate,
              @"id": canonical ?: relativePath,
              @"source": source };
}

- (void)installWatchdogForContext:(JSContext *)context {
    if (!_watchdogAvailable || !context || !_setExecutionTimeLimit) return;
    JSContextRef ctx = [context JSGlobalContextRef];
    JSContextGroupRef group = JSContextGetGroup(ctx);
    _setExecutionTimeLimit(group, kTLinkautoJSWatchdogInterval, TLinkautoJSShouldTerminate, _cancelState);
}

- (void)clearWatchdogForContext:(JSContext *)context {
    if (!_watchdogAvailable || !context || !_clearExecutionTimeLimit) return;
    JSContextRef ctx = [context JSGlobalContextRef];
    JSContextGroupRef group = JSContextGetGroup(ctx);
    _clearExecutionTimeLimit(group);
}

- (BOOL)runScriptAtPath:(NSString *)scriptPath bundlePath:(NSString *)bundlePath manifest:(NSDictionary *)manifest context:(TLinkTaskExecutionContext *)context facade:(id)facade error:(NSError **)error
{

    CFAbsoluteTime runtimeStart = CFAbsoluteTimeGetCurrent();

    if (_running) {
        if (error) *error = [NSError errorWithDomain:@"com.tlinkauto.tlinkautosp" code:999 userInfo:@{NSLocalizedDescriptionKey:@"-1;;JavaScript runtime is busy.\r\n"}];
        return NO;
    }

    BOOL sdkV2=TLinkJSSDKRequested(manifest);
    TLinkJSManifest *sdkBundle=nil;
    TLinkCancellationToken *sdkCancellation=context.cancellationToken;
    auto sdkBudget=context?[context nativeBudget]:TLinkNativeBudgetPtr{};
    if(sdkV2){
        sdkBundle=context.sdkBundle?:TLinkJSSDKAdmitBundle(bundlePath,scriptPath,manifest,@"rootfull",@"native",error);
        if(!sdkBundle || !TLinkJSSDKMatchesEntry(sdkBundle,scriptPath,manifest,error) ||
            !TLinkJSSDKPreflight(manifest,@"rootfull",@"native",error))return NO;
    }
    NSString *script = sdkV2?sdkBundle.entrySource:[NSString stringWithContentsOfFile:scriptPath encoding:NSUTF8StringEncoding error:error];
    if (!script) {
        return NO;
    }

    _running = YES;
    _runId = [[NSUUID UUID] UUIDString];
    _bundlePath = [bundlePath copy];
    _manifest = [manifest isKindOfClass:[NSDictionary class]] ? [manifest copy] : @{};
    [self prepareConsoleLogFiles];
    [self beginConsoleLogging];
    
    id<TLinkJSRuntimeFacadePrivate> runtimeFacade = (id<TLinkJSRuntimeFacadePrivate>)facade;
    [runtimeFacade beginOwnedHandleTracking];
    
    _cancelState->aborted.store(false, std::memory_order_release);

    TLinkautoDeviceBridge *deviceBridge = nil;
    @try {

    JSVirtualMachine *vm = [[JSVirtualMachine alloc] init];
    JSContext *context = [[JSContext alloc] initWithVirtualMachine:vm];
    _context = context;

    __weak TLinkJSRuntimeCore *weakSelf = self;
    __weak id<TLinkJSRuntimeFacadePrivate> weakFacade = runtimeFacade;
    context.exceptionHandler = ^(JSContext *ctx, JSValue *exception) {
        NSLog(@"com.tlinkauto.jsruntime: exception: %@", exception);
        ctx.exception = exception;
        NSString *message = [exception toString] ?: @"JavaScript exception";
        id<TLinkJSRuntimeFacadePrivate> strongFacade = weakFacade;
        [strongFacade recordLastScriptError:message];
        [strongFacade showDebugToast:[NSString stringWithFormat:@"JS error: %@", message] type:1];
    };

    if(sdkBundle){
        // SDK frame/native work inherits the original task cancellation/output budget.
        TLinkNativeBudgetScope sdkNativeScope(sdkBudget?sdkBudget:TLinkCurrentNativeBudget());
        [self installWatchdogForContext:context];
        BOOL success=TLinkJSSDKRun(context,sdkBundle,@"rootfull",@"native",_runId,^NSString *{
            TLinkJSRuntimeCore *owner=weakSelf;
            if(!owner || [owner isAborted] || [sdkCancellation isCancelled])return @"cancelled";
            if(sdkBudget){
                switch(sdkBudget->reason()){
                    case TLinkNativeStop::Cancelled:return @"cancelled";
                    case TLinkNativeStop::Deadline:return @"timeout";
                    case TLinkNativeStop::OutputLimit:return @"output_limit";
                    case TLinkNativeStop::None:break;
                }
            }
            return nil;
        },^(NSString *level,NSString *message){[weakSelf appendConsoleLogWithLevel:level message:message];},
        ^BOOL{return [weakSelf canAcceptConsoleLog];});
        if(!success && error)*error=[NSError errorWithDomain:@"com.tlinkauto.js-sdk-v2" code:2 userInfo:
            @{NSLocalizedDescriptionKey:context.exception?[context.exception toString]:@"SDK v2 run stopped"}];
        return success;
    }
    deviceBridge = [[TLinkautoDeviceBridge alloc] init];
    deviceBridge.runtime = facade;
    deviceBridge.appQueryRunId = _runId; // A2b2 pins this context before any JS getters run.
    context[@"device"] = deviceBridge;
    context[@"manifest"] = _manifest ?: @{};

    context[@"sleep"] = ^(double ms) {
        TLinkJSRuntimeCore *strongSelf = weakSelf;
        if (strongSelf) [strongSelf interruptibleSleepMs:ms];
    };

    void (^logBlock)(NSString *, NSString *) = ^(NSString *level, NSString *message) {
        TLinkJSRuntimeCore *strongSelf = weakSelf;
        if (strongSelf) [strongSelf appendConsoleLogWithLevel:level message:message];
    };
    context[@"_tlinkautoLog"] = ^(NSString *level, NSString *message) {
        logBlock(level, message);
    };
    context[@"_tlinkautoLogCanAccept"] = ^BOOL {
        TLinkJSRuntimeCore *strongSelf = weakSelf;
        return strongSelf ? [strongSelf canAcceptConsoleLog] : NO;
    };
    context[@"_tlinkautoLoadBundleText"] = ^NSDictionary *(NSString *relativePath) {
        TLinkJSRuntimeCore *strongSelf = weakSelf;
        return strongSelf ? [strongSelf bundleTextForRelativePath:relativePath] : @{ @"ok": @NO, @"error": @"runtime missing" };
    };
    NSString *consolePrelude = TLinkJSConsolePrelude();
    NSString *modulePrelude =
        @"(function(){\n"
         "  var cache = Object.create(null);\n"
         "  var stack = [];\n"
         "  function dirname(path){ var i = path.lastIndexOf('/'); return i >= 0 ? path.slice(0, i) : ''; }\n"
         "  function normalize(base, request){\n"
         "    if (typeof request !== 'string' || !request) throw new Error('module path is required');\n"
         "    var input = request;\n"
         "    if (request.indexOf('./') === 0 || request.indexOf('../') === 0) {\n"
         "      input = (base ? dirname(base) + '/' : '') + request;\n"
         "    }\n"
         "    var out = [];\n"
         "    input.split('/').forEach(function(part){\n"
         "      if (!part || part === '.') return;\n"
         "      if (part === '..') out.pop(); else out.push(part);\n"
         "    });\n"
         "    return out.join('/');\n"
         "  }\n"
         "  function candidates(id){\n"
         "    if (/\\.(js|json)$/.test(id)) return [id];\n"
         "    return [id + '.js', id + '.json', id + '/index.js'];\n"
         "  }\n"
         "  function loadRecord(id){\n"
         "    var last = '';\n"
         "    var list = candidates(id);\n"
         "    for (var i = 0; i < list.length; i++) {\n"
         "      var rec = _tlinkautoLoadBundleText(list[i]);\n"
         "      if (rec && rec.ok) return rec;\n"
         "      last = rec && rec.error ? rec.error : 'module not found';\n"
         "    }\n"
         "    throw new Error('Cannot load module ' + id + ': ' + last);\n"
         "  }\n"
         "  this.require = function(request){\n"
         "    var id = normalize(stack.length ? stack[stack.length - 1] : '', request);\n"
         "    var rec = loadRecord(id);\n"
         "    if (cache[rec.id]) return cache[rec.id].exports;\n"
         "    var module = { id: rec.id, filename: rec.path, exports: {} };\n"
         "    cache[rec.id] = module;\n"
         "    if (/\\.json$/.test(rec.id)) { module.exports = JSON.parse(rec.source); return module.exports; }\n"
         "    stack.push(rec.id);\n"
         "    try {\n"
         "      var fn = new Function('exports', 'module', 'require', 'device', 'sleep', rec.source + '\\n//# sourceURL=' + rec.path);\n"
         "      fn(module.exports, module, this.require, device, sleep);\n"
         "    } finally { stack.pop(); }\n"
         "    return module.exports;\n"
         "  };\n"
         "  this.include = function(request){\n"
         "    var id = normalize(stack.length ? stack[stack.length - 1] : '', request);\n"
         "    var rec = loadRecord(id);\n"
         "    return (0, eval)(rec.source + '\\n//# sourceURL=' + rec.path);\n"
         "  };\n"
         "})();";
    NSString *helperPrelude =
        @"(function(){\n"
         "  function normalizeOptions(options, defaults){\n"
         "    options = options || {};\n"
         "    var out = {};\n"
         "    Object.keys(defaults).forEach(function(k){ out[k] = options[k] == null ? defaults[k] : options[k]; });\n"
         "    return out;\n"
         "  }\n"
         "  var api = this.TLinkauto || {};\n"
         "  api.version = '1.0';\n"
         "  api.assert = function(condition, message){\n"
         "    if (!condition) throw new Error(message || 'Assertion failed');\n"
         "    return true;\n"
         "  };\n"
         "  api.ensureOk = function(result, message){\n"
         "    if (!result || !result.ok) {\n"
         "      var detail = result && (result.errorMessage || result.error || result.raw) || 'operation failed';\n"
         "      throw new Error((message || 'TLinkauto operation failed') + ': ' + detail);\n"
         "    }\n"
         "    return result;\n"
         "  };\n"
         "  api.waitUntil = function(predicate, options){\n"
         "    if (typeof predicate !== 'function') throw new Error('waitUntil requires a predicate function');\n"
         "    var opts = normalizeOptions(options, { timeoutMs: 5000, intervalMs: 100 });\n"
         "    var start = Date.now();\n"
         "    var attempts = 0;\n"
         "    while (Date.now() - start <= opts.timeoutMs) {\n"
         "      attempts++;\n"
         "      var value = predicate(attempts);\n"
         "      if (value) return { ok: true, value: value, attempts: attempts, elapsedMs: Date.now() - start };\n"
         "      sleep(opts.intervalMs);\n"
         "    }\n"
         "    return { ok: false, attempts: attempts, elapsedMs: Date.now() - start };\n"
         "  };\n"
         "  api.retry = function(action, options){\n"
         "    if (typeof action !== 'function') throw new Error('retry requires an action function');\n"
         "    var opts = normalizeOptions(options, { retries: 3, delayMs: 100 });\n"
         "    var lastError = null;\n"
         "    for (var i = 0; i <= opts.retries; i++) {\n"
         "      try { return { ok: true, value: action(i + 1), attempts: i + 1 }; }\n"
         "      catch (e) { lastError = e; if (i < opts.retries) sleep(opts.delayMs); }\n"
         "    }\n"
         "    return { ok: false, error: String(lastError && lastError.message || lastError), attempts: opts.retries + 1 };\n"
         "  };\n"
         "  api.waitForApp = function(bundleId, options){\n"
         "    return api.waitUntil(function(){\n"
         "      var current = device.frontMostAppId();\n"
         "      return current.ok && current.bundleId === bundleId ? current : false;\n"
         "    }, options);\n"
         "  };\n"
         "  api.waitForColor = function(x, y, rgb, options){\n"
         "    options = normalizeOptions(options, { timeoutMs: 5000, intervalMs: 100, tolerance: 0 });\n"
         "    return api.waitUntil(function(){\n"
         "      var c = device.pickColor(x, y);\n"
         "      if (!c.ok) return false;\n"
         "      var t = options.tolerance || 0;\n"
         "      var ok = Math.abs(c.red - rgb.red) <= t && Math.abs(c.green - rgb.green) <= t && Math.abs(c.blue - rgb.blue) <= t;\n"
         "      return ok ? c : false;\n"
         "    }, options);\n"
         "  };\n"
         "  api.withFrame = function(options, callback){\n"
         "    if (typeof callback !== 'function') throw new Error('withFrame requires a callback');\n"
         "    var frame = api.ensureOk(device.captureFrame(options || {}), 'captureFrame failed');\n"
         "    try { return callback(frame); }\n"
         "    finally { device.releaseFrame(frame.id); }\n"
         "  };\n"
         "  api.withImage = function(path, callback){\n"
         "    if (typeof callback !== 'function') throw new Error('withImage requires a callback');\n"
         "    var image = api.ensureOk(device.openImage(path), 'openImage failed');\n"
         "    try { return callback(image); }\n"
         "    finally { device.releaseImage(image.id); }\n"
         "  };\n"
         "  api.withCapturedImage = function(x, y, width, height, callback){\n"
         "    if (typeof callback !== 'function') throw new Error('withCapturedImage requires a callback');\n"
         "    var image = api.ensureOk(device.captureImage(x, y, width, height), 'captureImage failed');\n"
         "    try { return callback(image); }\n"
         "    finally { device.releaseImage(image.id); }\n"
         "  };\n"
         "  this.TLinkauto = api;\n"
         "})();";

    [self installWatchdogForContext:context];
    NSLog(@"[Diag-E4] Evaluating prelude");
    [context evaluateScript:consolePrelude withSourceURL:[NSURL URLWithString:@"tlinkauto://console-prelude.js"]];
    [context evaluateScript:modulePrelude withSourceURL:[NSURL URLWithString:@"tlinkauto://module-prelude.js"]];
    [context evaluateScript:helperPrelude withSourceURL:[NSURL URLWithString:@"tlinkauto://helper-prelude.js"]];
    [context evaluateScript:TLinkSmartWaitPreludeSource()
              withSourceURL:[NSURL URLWithString:@"tlinkauto://smart-wait-v1.js"]];
    TLinkInstallTouchProfile(context,@"root",^NSDictionary *(NSString *method,NSArray *arguments){
        id<TLinkJSRuntimeFacadePrivate> target=weakFacade;
        return target?[target executeNativeRequest:method arguments:arguments]:@{@"ok":@(false),@"error":@"runtime missing"};
    });
    NSURL *sourceURL = [NSURL fileURLWithPath:scriptPath ?: @"script.js"];
    [context evaluateScript:script withSourceURL:sourceURL];
    BOOL success = !context.exception && ![self isAborted];
    if (!success && error) {
        NSString *message = context.exception ? [context.exception toString] : @"JavaScript execution was stopped";
        *error = [NSError errorWithDomain:@"com.tlinkauto.tlinkautosp" code:999 userInfo:@{NSLocalizedDescriptionKey:[NSString stringWithFormat:@"-1;;%@\r\n", message ?: @"JavaScript error"]}];
    }
    return success;
    } @finally {
        [deviceBridge closeOpenFiles];
        [runtimeFacade releaseOwnedHandles];
        [self clearWatchdogForContext:_context];
        _context = nil;
        _bundlePath = nil;
        _manifest = nil;
        
        [self finishConsoleLogging];
        // Accepted disk/system work is drained before this run becomes eligible.
        TLinkConsoleLogRetention::Complete(_consoleLogPath.fileSystemRepresentation);
        
        _running = NO;
    }
}



- (NSDictionary *)bundleStoragePathForRelativePath:(NSString *)relativePath createParent:(BOOL)createParent
{
    NSString *bundlePath = [_bundlePath stringByStandardizingPath];
    if (![bundlePath isKindOfClass:[NSString class]] || [bundlePath length] == 0) {
        return @{ @"ok": @NO, @"error": @"bundle path is unavailable" };
    }
    if (![relativePath isKindOfClass:[NSString class]] || [relativePath length] == 0) {
        return @{ @"ok": @NO, @"error": @"path is required" };
    }
    if ([relativePath hasPrefix:@"/"] || [relativePath rangeOfString:@"\0"].location != NSNotFound) {
        return @{ @"ok": @NO, @"error": @"path must be bundle-relative" };
    }

    NSString *candidate = [[bundlePath stringByAppendingPathComponent:relativePath] stringByStandardizingPath];
    NSString *prefix = [bundlePath hasSuffix:@"/"] ? bundlePath : [bundlePath stringByAppendingString:@"/"];
    if (![candidate hasPrefix:prefix]) {
        return @{ @"ok": @NO, @"error": @"path escapes bundle" };
    }

    NSString *name = [candidate lastPathComponent];
    if ([name isEqualToString:@"manifest.json"] || [name isEqualToString:@"info.plist"]) {
        return @{ @"ok": @NO, @"error": @"refusing to modify bundle metadata" };
    }
    if ([[[candidate pathExtension] lowercaseString] isEqualToString:@"js"]) {
        return @{ @"ok": @NO, @"error": @"refusing to modify JavaScript source files" };
    }

    if (createParent) {
        NSString *dir = [candidate stringByDeletingLastPathComponent];
        NSError *mkdirError = nil;
        if (![[NSFileManager defaultManager] createDirectoryAtPath:dir
                                      withIntermediateDirectories:YES
                                                       attributes:nil
                                                            error:&mkdirError]) {
            return @{ @"ok": @NO,
                      @"error": mkdirError.localizedDescription ?: @"failed to create parent directory",
                      @"path": candidate ?: @"" };
        }
    }

    return @{ @"ok": @YES, @"path": candidate };
}

@end
