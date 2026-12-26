#include "TLinkOwnedReadBuffer.h"
#include "TLinkHistoryRecoveryCompare.h"
#include "TLinkPersistenceJSON.h"
#include "TLinkHistoryRetirement.h"
#import "TLinkRunHistory.h"
#include "TLinkHistoryStatusMemo.inc"
#include "TLinkASCIIPreparation.h"
#include "TLinkTextTail.h"
#include "TLinkUTF8TailWindow.h" // L1: bounded left-edge alignment, strict suffix decode.
#import "TLinkEventChannel.h"
#include "TLinkRunElapsed.h"
#include "TLinkHistoryElapsedPOSIX.h"
#include <mach/mach_time.h>

#include <fcntl.h>
#include <errno.h>
#include <stdint.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

NSString * const TLinkRunHistorySchemaV1 = @"run_history_v1";
NSString * const TLinkFailureEvidenceSchemaV1 = @"failure_evidence_v1";

static const NSUInteger kTLinkRunHistoryMaxRecords = 50;
static const NSUInteger kTLinkRunHistoryIndexMaxBytes = 32 * 1024 * 1024;
static const NSUInteger kTLinkRunHistorySnapshotDefault = 20;
static const NSUInteger kTLinkRunHistorySnapshotMax = 50;
static const NSUInteger kTLinkFailureLogTailMaxLines = 50;
static const NSUInteger kTLinkFailureLogLineMaxCharacters = 1000;
static const NSUInteger kTLinkFailureErrorMaxCharacters = 4000;
static const NSUInteger kTLinkStatusLogTailMaxLines = 3;
static const NSUInteger kTLinkStatusLogLineMaxCharacters = 240;
static const NSUInteger kTLinkStatusErrorMaxCharacters = 500;
static const unsigned long long kTLinkFailureConsoleLogMaxBytes = 256 * 1024;

static NSObject *TLinkRunHistoryLock(void)
{
    static NSObject *lock = nil;
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{ lock = [[NSObject alloc] init]; });
    return lock;
}

static uint64_t TLinkRunHistoryNowMs(void)
{
    return (uint64_t)([[NSDate date] timeIntervalSince1970] * 1000.0);
}

// Process-local elapsed clocks are optional; persistence remains wall-clock based.
static uint64_t TLinkRunHistoryMonotonicMs(void)
{
    static const mach_timebase_info_data_t scale = [] {
        mach_timebase_info_data_t value{};
        if (mach_timebase_info(&value) != KERN_SUCCESS) value = {};
        return value;
    }();
    if (!scale.numer || !scale.denom) return UINT64_MAX;
    const __uint128_t ms = (__uint128_t)mach_continuous_time() * scale.numer / ((uint64_t)scale.denom * 1000000);
    return ms >= UINT64_MAX ? UINT64_MAX : (uint64_t)ms;
}

static TLinkRunElapsed<50> sTLinkRunHistoryElapsed;
static BOOL TLinkRunHistoryElapsedIDValid(NSString *runId)
{
    return runId.length > 0 && runId.length <= 96 && [runId rangeOfString:@"\0"].location == NSNotFound;
}
static void TLinkRunHistoryRememberElapsed(NSString *runId, uint64_t wall, uint64_t mono)
{
    @try { try {
        if (TLinkRunHistoryElapsedIDValid(runId))
            sTLinkRunHistoryElapsed.remember(TLinkRunHistoryRootPath().UTF8String, runId.UTF8String, wall, mono);
    } catch (...) {} } @catch (__unused NSException *exception) {}
}
static uint64_t TLinkRunHistoryDuration(NSString *runId, uint64_t start, uint64_t end)
{
    @try { try {
        if (TLinkRunHistoryElapsedIDValid(runId)) {
            const uint64_t now = TLinkRunHistoryMonotonicMs();
            uint64_t elapsed = 0;
            if (sTLinkRunHistoryElapsed.lookup(TLinkRunHistoryRootPath().UTF8String, runId.UTF8String, start, now, elapsed)) return elapsed;
            if (TLinkHistoryElapsedPOSIX::load(TLinkRunHistoryRunsPath().fileSystemRepresentation, runId.UTF8String,
                                             start, now, TLinkHistoryElapsedPOSIX::boot(), elapsed)) return elapsed;
        }
    } catch (...) {} } @catch (__unused NSException *exception) {}
    return TLinkRunElapsed<50>::wallDuration(start, end);
}
static void TLinkRunHistoryStoreElapsedProof(NSString *runId, uint64_t wall, uint64_t mono)
{
    @try { try {
        if (TLinkRunHistoryElapsedIDValid(runId))
            TLinkHistoryElapsedPOSIX::store(TLinkRunHistoryRunsPath().fileSystemRepresentation, runId.UTF8String,
                                           wall, mono, TLinkHistoryElapsedPOSIX::boot());
    } catch (...) {} } @catch (__unused NSException *exception) {}
}
static void TLinkRunHistoryForgetElapsed(NSString *runId)
{
    @try { try {
        if (TLinkRunHistoryElapsedIDValid(runId))
            sTLinkRunHistoryElapsed.forget(TLinkRunHistoryRootPath().UTF8String, runId.UTF8String);
    } catch (...) {} } @catch (__unused NSException *exception) {}
}

NSString *TLinkRunHistoryRootPath(void)
{
    return @"/var/mobile/Library/TLinkauto/run-history";
}

NSString *TLinkRunHistoryRunsPath(void)
{
    return [TLinkRunHistoryRootPath() stringByAppendingPathComponent:@"runs"];
}

NSString *TLinkRunHistoryEvidencePath(void)
{
    return [TLinkRunHistoryRootPath() stringByAppendingPathComponent:@"evidence"];
}

static NSString *TLinkRunHistoryIndexPath(void)
{
    return [TLinkRunHistoryRootPath() stringByAppendingPathComponent:@"index.json"];
}

static NSString *TLinkRunHistoryFileLockPath(void)
{
    return [TLinkRunHistoryRootPath() stringByAppendingPathComponent:@"history.lock"];
}

static NSString *TLinkRunHistorySanitize(NSString *value)
{
    NSString *source = [value isKindOfClass:[NSString class]] ? value : @"";
    TLinkASCIIPreparation::Token<96,true,true> safe;
    for (NSUInteger i = 0; i < source.length && safe.count < 96; i++) {
        unichar c = [source characterAtIndex:i];
        safe.push(c);
    }
    if(!safe.count)return @"run";
    return [[NSString alloc] initWithCharacters:(const unichar *)safe.values.data() length:safe.count] ?: @"run";
}

// Validate direct directories and the stable lock inode before index admission.
static BOOL TLinkRunHistoryDirectoriesValid(void)
{
    for (NSString *path in @[TLinkRunHistoryRootPath(), TLinkRunHistoryRunsPath(), TLinkRunHistoryEvidencePath()]) {
        struct stat info;
        if (lstat(path.fileSystemRepresentation, &info) != 0 || !S_ISDIR(info.st_mode)) return NO;
    }
    return YES;
}

static void TLinkRunHistoryEnsureDirectories(void)
{
    NSArray *paths = @[TLinkRunHistoryRootPath(), TLinkRunHistoryRunsPath(), TLinkRunHistoryEvidencePath()];
    struct stat directoryInfo[3];
    NSUInteger index = 0;
    for (NSString *path in paths) {
        struct stat &info = directoryInfo[index++];
        if (lstat(path.fileSystemRepresentation, &info) != 0) {
            if (errno != ENOENT) return;
            [[NSFileManager defaultManager] createDirectoryAtPath:path withIntermediateDirectories:YES
                                                     attributes:@{NSFilePosixPermissions: @0750} error:nil];
            if (lstat(path.fileSystemRepresentation, &info) != 0) return;
        }
        if (!S_ISDIR(info.st_mode)) return;
    }
    // Do not apply directory permissions until every direct directory passed preflight.
    index = 0;
    for (NSString *path in paths) {
        const struct stat &info = directoryInfo[index++];
        if ((info.st_mode & 07777) != 0750) chmod(path.fileSystemRepresentation, 0750);
        if (info.st_uid != 501 || info.st_gid != 501) lchown(path.fileSystemRepresentation, 501, 501);
    }
}

static int TLinkRunHistoryAcquireFileLock(BOOL shared = NO)
{
    if (!TLinkRunHistoryDirectoriesValid()) return -1;
    NSString *path = TLinkRunHistoryFileLockPath();
    int fd = open(path.fileSystemRepresentation, O_CREAT | O_RDWR | O_NOFOLLOW | O_NONBLOCK, 0640);
    if (fd < 0) return -1;
    struct stat opened;
    if (fstat(fd, &opened) != 0 || !S_ISREG(opened.st_mode) || opened.st_nlink != 1) {
        close(fd);
        return -1;
    }
    if (flock(fd, shared ? LOCK_SH : LOCK_EX) != 0) {
        close(fd);
        return -1;
    }
    struct stat current;
    if (lstat(path.fileSystemRepresentation, &current) != 0 || !S_ISREG(current.st_mode) || current.st_nlink != 1 ||
        current.st_dev != opened.st_dev || current.st_ino != opened.st_ino || !TLinkRunHistoryDirectoriesValid()) {
        flock(fd, LOCK_UN);
        close(fd);
        return -1;
    }
    if ((current.st_mode & 07777) != 0640) fchmod(fd, 0640);
    if (current.st_uid != 501 || current.st_gid != 501) fchown(fd, 501, 501);
    return fd;
}

static void TLinkRunHistoryReleaseFileLock(int fd)
{
    if (fd < 0) return;
    flock(fd, LOCK_UN);
    close(fd);
}

static BOOL TLinkRunHistoryWriteJSONData(NSData *data, NSString *path)
{
    if (!data || ([path isEqualToString:TLinkRunHistoryIndexPath()] && data.length > kTLinkRunHistoryIndexMaxBytes) ||
        ![data writeToFile:path atomically:YES]) return NO;
    chmod(path.fileSystemRepresentation, 0640);
    lchown(path.fileSystemRepresentation, 501, 501);
    return YES;
}

static BOOL TLinkRunHistoryWriteJSON(id object, NSString *path, NSJSONWritingOptions options = NSJSONWritingPrettyPrinted)
{
    @autoreleasepool {
    if (![NSJSONSerialization isValidJSONObject:object] || path.length == 0) return NO;
    NSData *data = [path isEqualToString:TLinkRunHistoryIndexPath()]
        ? TLinkPersistenceJSONData(object,options,kTLinkRunHistoryIndexMaxBytes)
        : [NSJSONSerialization dataWithJSONObject:object options:options error:nil];
    return TLinkRunHistoryWriteJSONData(data, path);
    }
}

static BOOL TLinkRunHistoryWriteIndex(NSArray<NSDictionary *> *runs)
{
    return TLinkRunHistoryWriteJSON(@{
        @"schema": TLinkRunHistorySchemaV1,
        @"updated_at_ms": @(TLinkRunHistoryNowMs()),
        @"runs": runs ?: @[],
    }, TLinkRunHistoryIndexPath(), 0);
}

static NSArray<NSRegularExpression *> *TLinkRunHistoryRedactionPatterns(void)
{
    static NSArray<NSRegularExpression *> *compiled = nil;
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        NSArray<NSString *> *patterns = @[
        @"(?i)(license[_-]?key|setup[_-]?secret|vpn[_-]?password|shared[_-]?secret|private[_-]?key|admin[_-]?token)[\"']?\\s*[:=]\\s*[\"']?([^\\s,;\"']+)",
        @"(?i)bearer\\s+[A-Za-z0-9._~+\\/-]+=*",
        ];
        NSMutableArray<NSRegularExpression *> *expressions = [NSMutableArray arrayWithCapacity:patterns.count];
        for (NSString *pattern in patterns) {
            NSRegularExpression *regex = [NSRegularExpression regularExpressionWithPattern:pattern options:0 error:nil];
            [expressions addObject:regex];
        }
        compiled = [expressions copy];
    });
    return compiled;
}

static NSString *TLinkRunHistoryRedactText(NSString *value)
{
    NSString *text = [value isKindOfClass:[NSString class]] ? value : @"";
    NSArray<NSRegularExpression *> *patterns = TLinkRunHistoryRedactionPatterns();
    for (NSUInteger index = 0; index < patterns.count; index++) {
        @autoreleasepool {
        NSRegularExpression *regex = patterns[index];
        NSString *replacement = index == 0 ? @"$1=[REDACTED]" : @"Bearer [REDACTED]";
        text = [regex stringByReplacingMatchesInString:text
                                                options:0
                                                  range:NSMakeRange(0, text.length)
                                           withTemplate:replacement];
        }
    }
    return text;
}

static NSArray<NSString *> *TLinkRunHistoryBoundedLogTail(NSArray<NSString *> *lines)
{
    if (![lines isKindOfClass:[NSArray class]] || lines.count == 0) return @[];
    NSUInteger start = lines.count > kTLinkFailureLogTailMaxLines ? lines.count - kTLinkFailureLogTailMaxLines : 0;
    NSMutableArray<NSString *> *tail = [NSMutableArray arrayWithCapacity:MIN(lines.count,kTLinkFailureLogTailMaxLines)];
    for (NSUInteger i = start; i < lines.count; i++) {
        @autoreleasepool {
        id raw = lines[i];
        NSString *line = TLinkRunHistoryRedactText([raw isKindOfClass:[NSString class]] ? raw : [raw description]);
        if (line.length > kTLinkFailureLogLineMaxCharacters) line = [line substringToIndex:kTLinkFailureLogLineMaxCharacters];
        [tail addObject:line ?: @""];
        }
    }
    while (tail.count > 0 && [tail.firstObject length] == 0) [tail removeObjectAtIndex:0];
    return tail;
}

static NSArray<NSString *> *TLinkRunHistoryTailFromText(NSString *text)
{
    NSCharacterSet *newlines = [NSCharacterSet newlineCharacterSet];
    const auto plan = TLinkTextTail<50>::Build(text.length, [text,newlines](size_t end) {
        NSRange found = [text rangeOfCharacterFromSet:newlines options:NSBackwardsSearch range:NSMakeRange(0,end)];
        return found.location == NSNotFound ? SIZE_MAX : (size_t)found.location;
    });
    NSMutableArray<NSString *> *lines = [NSMutableArray arrayWithCapacity:plan.size()];
    for (size_t i = 0; i < plan.size(); ++i) {
        const auto range = plan[i];
        [lines addObject:[text substringWithRange:NSMakeRange(range.start,range.length)]];
    }
    return TLinkRunHistoryBoundedLogTail(lines);
}

static NSArray<NSString *> *TLinkRunHistoryTailFromConsoleFile(NSString *path)
{
    @autoreleasepool {
    if (path.length == 0) return @[];
    int fd = open(path.fileSystemRepresentation, O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0) return @[];
    @try {
        struct stat consoleInfo;
        if (fstat(fd, &consoleInfo) != 0 || !S_ISREG(consoleInfo.st_mode) || consoleInfo.st_size <= 0) return @[];
        // Fix the window from this descriptor's size; concurrent appends cannot extend it.
        off_t start = consoleInfo.st_size > (off_t)kTLinkFailureConsoleLogMaxBytes
            ? consoleInfo.st_size - (off_t)kTLinkFailureConsoleLogMaxBytes : 0;
        NSMutableData *data = [NSMutableData dataWithLength:(NSUInteger)(consoleInfo.st_size - start)];
        NSUInteger offset = 0;
        while (offset < data.length) {
            size_t count = MIN(data.length - offset, (NSUInteger)65536);
            ssize_t got = pread(fd, (uint8_t *)data.mutableBytes + offset, count, start + (off_t)offset);
            if (got < 0 && errno == EINTR) continue;
            if (got <= 0) return @[];
            offset += (NSUInteger)got;
        }
        const auto window = TLinkUTF8TailWindow::align((const uint8_t *)data.bytes, data.length, start > 0);
        if (!window.valid || !window.length) return @[];
        if (!TLinkUTF8TailWindow::validUTF8((const uint8_t *)data.bytes + window.offset, window.length)) return @[];
        NSString *text = [[NSString alloc] initWithBytes:(const uint8_t *)data.bytes + window.offset
                                                 length:window.length encoding:NSUTF8StringEncoding] ?: @"";
        return TLinkRunHistoryTailFromText(text);
    } @catch (__unused NSException *exception) {
        return @[];
    } @finally {
        close(fd);
    }
    }
}

static BOOL TLinkRunHistoryRemoveArtifact(NSString *path)
{
    int result;
    do { result = unlink(path.fileSystemRepresentation); } while (result != 0 && errno == EINTR);
    return result == 0 || errno == ENOENT;
}

static uint64_t sTLinkRunHistoryPersistenceFailures = 0;
static NSDictionary *sTLinkRunHistoryLastPersistenceFailure = nil;
static BOOL sTLinkRunHistoryRecovered = NO;

// All accesses are protected by the existing process-local history monitor.
static void TLinkRunHistoryPersistenceFailure(NSString *operation, NSString *stage, NSString *code)
{
    // A required mutation write may have changed files before reporting failure.
    // Recheck the authoritative index on the next mutation in this process.
    if (([operation isEqualToString:@"begin"] || [operation isEqualToString:@"finish"]) &&
        ([stage isEqualToString:@"evidence"] || [stage isEqualToString:@"record"] || [stage isEqualToString:@"index"])) {
        sTLinkRunHistoryRecovered = NO;
    }
    if (sTLinkRunHistoryPersistenceFailures != UINT64_MAX) sTLinkRunHistoryPersistenceFailures++;
    sTLinkRunHistoryLastPersistenceFailure = @{
        @"operation": operation, @"stage": stage, @"code": code,
        @"at_ms": @(TLinkRunHistoryNowMs()),
    };
}

// Bounded index reads: caller holds the history monitor and file lock.
static NSData *TLinkRunHistoryReadIndexData(BOOL *missing, NSString **code)
{
    int fd = open(TLinkRunHistoryIndexPath().fileSystemRepresentation, O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0) {
        if (errno == ENOENT) *missing = YES;
        else *code = @"read_failed";
        return nil;
    }
    @try {
        struct stat indexInfo;
        if (fstat(fd, &indexInfo) != 0 || !S_ISREG(indexInfo.st_mode) || indexInfo.st_size < 0) {
            *code = @"read_failed"; return nil;
        }
        if ((uint64_t)indexInfo.st_size > kTLinkRunHistoryIndexMaxBytes) {
            *code = @"index_too_large"; return nil;
        }
        TLinkOwnedReadBuffer *indexData = [[TLinkOwnedReadBuffer alloc] initWithLength:(NSUInteger)indexInfo.st_size];
        if (!indexData) { *code = @"read_failed"; return nil; }
        uint8_t *indexBytes = (uint8_t *)indexData.mutableBytes;
        if (indexData.length && !indexBytes) { *code = @"read_failed"; return nil; }
        NSUInteger offset = 0;
        while (offset < indexData.length) {
            size_t count = MIN(indexData.length - offset, (NSUInteger)65536);
            ssize_t got = read(fd, indexBytes + offset, count);
            if (got < 0 && errno == EINTR) continue;
            if (got <= 0 || (size_t)got > count || ![indexData commitBytes:(NSUInteger)got]) { *code = @"read_failed"; return nil; }
            offset += (NSUInteger)got;
        }
        // Cooperating atomic replacements leave this opened inode stable.
        uint8_t extra;
        ssize_t got;
        do { got = read(fd, &extra, 1); } while (got < 0 && errno == EINTR);
        if (got != 0) {
            *code = got > 0 && indexData.length == kTLinkRunHistoryIndexMaxBytes ? @"index_too_large" : @"read_failed";
            return nil;
        }
        NSData *result = [indexData takeData];
        if (!result) *code = @"read_failed";
        return result;
    } @finally { close(fd); }
}

// All persisted reads distinguish a first run from unreadable or damaged history.
// Read-only status never repairs metadata or rebuilds an index from artifacts.
static NSMutableArray<NSDictionary *> *TLinkRunHistoryReadCheckedIndex(NSString *operation, TLinkHistoryStatusMemo::Read *status = nullptr)
{
    @autoreleasepool {
    BOOL missing = NO;
    NSString *code = nil;
    NSData *data = TLinkRunHistoryReadIndexData(&missing, &code);
    if (!data) {
        if(status)TLinkHistoryStatusMemo::Clear();
        if (missing) return [NSMutableArray array];
        TLinkRunHistoryPersistenceFailure(operation, @"read", code ?: @"read_failed");
        return nil;
    }
    if(status){
        // Only snapshot supplies this context; a hit already owns its projection.
        if(TLinkHistoryStatusMemo::Lookup(data,*status))return status->rows;
        status->bytes=data.length<=TLinkHistoryStatusMemo::ByteLimit?data:nil;
    }
    id object = data.length > 0
        ? [NSJSONSerialization JSONObjectWithData:data options:NSJSONReadingMutableContainers error:nil] : nil;
    BOOL valid = [object isKindOfClass:[NSDictionary class]];
    id schema = valid ? object[@"schema"] : nil;
    id records = valid ? object[@"runs"] : nil;
    valid = [schema isKindOfClass:[NSString class]] && [schema isEqualToString:TLinkRunHistorySchemaV1] &&
        [records isKindOfClass:[NSArray class]];
    NSMutableSet<NSString *> *identities = [NSMutableSet setWithCapacity:valid ? MIN([(NSArray *)records count], kTLinkRunHistoryMaxRecords) : 0];
    if (valid) {
        for (id record in records) {
            @autoreleasepool {
            id runId = [record isKindOfClass:[NSDictionary class]] ? record[@"run_id"] : nil;
            if (![runId isKindOfClass:[NSString class]] || [runId length] == 0 || [identities containsObject:runId]) {
                valid = NO;
                break;
            }
            [identities addObject:runId];
            }
        }
    }
    if (!valid) {
        if(status)TLinkHistoryStatusMemo::Clear();
        TLinkRunHistoryPersistenceFailure(operation, @"read", @"invalid_index");
        return nil;
    }
    return [records isKindOfClass:[NSMutableArray class]] ? records : [records mutableCopy];
    }
}

// Repair only committed, retained metadata. Caller holds the monitor and flock.
static BOOL TLinkRunHistoryRepairJSON(NSDictionary *expected, NSString *path, NSString *operation)
{
    NSData *encoded = [NSJSONSerialization dataWithJSONObject:expected options:NSJSONWritingPrettyPrinted error:nil];
    if (!encoded) { TLinkRunHistoryPersistenceFailure(operation, @"recovery", @"recovery_invalid_index"); return NO; }
    int fd = open(path.fileSystemRepresentation, O_RDONLY | O_NONBLOCK | O_NOFOLLOW);
    if (fd < 0 && errno != ENOENT) {
        TLinkRunHistoryPersistenceFailure(operation, @"recovery", @"recovery_read_failed");
        return NO;
    }
    if (fd >= 0) {
        @try {
            struct stat info;
            if (fstat(fd, &info) != 0 || !S_ISREG(info.st_mode) || info.st_size < 0) {
                TLinkRunHistoryPersistenceFailure(operation, @"recovery", @"recovery_read_failed");
                return NO;
            }
            // Different sizes already prove a mismatch. Never read an arbitrary
            // artifact's full length; cap reads at the authoritative JSON size.
            if ((uint64_t)info.st_size == encoded.length) {
                TLinkOwnedReadBuffer *data = nil;
                const auto comparison = TLinkHistoryRecoveryCompare::Compare(
                    (const uint8_t *)encoded.bytes, encoded.length,
                    [fd](uint8_t *bytes, size_t count) {
                        const ssize_t got = read(fd, bytes, count);
                        return TLinkHistoryRecoveryCompare::Read(got, got < 0 ? errno : 0);
                    },
                    [&data](size_t length) -> uint8_t * {
                        data = [[TLinkOwnedReadBuffer alloc] initWithLength:length];
                        return (uint8_t *)data.mutableBytes;
                    });
                if (comparison == TLinkHistoryRecoveryCompare::Result::Exact) return YES;
                if (comparison != TLinkHistoryRecoveryCompare::Result::Different) {
                    TLinkRunHistoryPersistenceFailure(operation, @"recovery", @"recovery_read_failed");
                    return NO;
                }
                if (![data commitBytes:data.length]) {
                    TLinkRunHistoryPersistenceFailure(operation, @"recovery", @"recovery_read_failed"); return NO;
                }
                NSData *storedData = [data takeData];
                if (!storedData) { TLinkRunHistoryPersistenceFailure(operation, @"recovery", @"recovery_read_failed"); return NO; }
                id stored = [NSJSONSerialization JSONObjectWithData:storedData options:0 error:nil];
                if ([stored isEqual:expected]) return YES;
            }
        } @finally { close(fd); }
    }
    BOOL repaired = NO;
    @autoreleasepool {
        if ([NSJSONSerialization isValidJSONObject:expected] && path.length > 0)
            repaired = TLinkRunHistoryWriteJSONData(encoded, path);
    }
    if (!repaired) {
        TLinkRunHistoryPersistenceFailure(operation, @"recovery", @"recovery_write_failed");
        return NO;
    }
    return YES;
}

static BOOL TLinkRunHistoryRecover(NSArray<NSDictionary *> *runs, NSString *operation)
{
    if (sTLinkRunHistoryRecovered) return YES;
    @autoreleasepool {
    // Preflight the whole repair set before touching any file. Never follow
    // persisted paths outside the exact per-ID locations or alias two IDs.
    BOOL valid = runs.count <= kTLinkRunHistoryMaxRecords;
    NSMutableSet<NSString *> *paths = [NSMutableSet setWithCapacity:MIN(runs.count, kTLinkRunHistoryMaxRecords)];
    for (NSDictionary *record in runs) {
        @autoreleasepool {
        NSString *runId = record[@"run_id"];
        NSString *name = [TLinkRunHistorySanitize(runId) stringByAppendingString:@".json"];
        NSString *recordPath = [TLinkRunHistoryRunsPath() stringByAppendingPathComponent:name];
        id evidence = record[@"failure_evidence"];
        valid = valid && [record[@"schema"] isEqual:TLinkRunHistorySchemaV1] &&
            [record[@"record_path"] isKindOfClass:[NSString class]] && [record[@"record_path"] isEqual:recordPath] &&
            ![paths containsObject:recordPath] && [evidence isKindOfClass:[NSDictionary class]];
        if (valid && [evidence count] > 0) {
            NSString *metadataPath = [TLinkRunHistoryEvidencePath() stringByAppendingPathComponent:name];
            valid = [evidence[@"schema"] isEqual:TLinkFailureEvidenceSchemaV1] &&
                [evidence[@"run_id"] isEqual:runId] && [evidence[@"metadata_path"] isEqual:metadataPath];
        }
        if (!valid) break;
        [paths addObject:recordPath];
        }
    }
    if (!valid) { TLinkRunHistoryPersistenceFailure(operation, @"recovery", @"recovery_invalid_index"); return NO; }
    for (NSString *directory in @[TLinkRunHistoryRootPath(), TLinkRunHistoryRunsPath(), TLinkRunHistoryEvidencePath()]) {
        struct stat info;
        if (lstat(directory.fileSystemRepresentation, &info) != 0 || !S_ISDIR(info.st_mode)) {
            TLinkRunHistoryPersistenceFailure(operation, @"recovery", @"recovery_read_failed");
            return NO;
        }
    }
    for (NSDictionary *record in runs) {
        @autoreleasepool {
            NSDictionary *evidence = record[@"failure_evidence"];
            if (evidence.count > 0 && !TLinkRunHistoryRepairJSON(evidence, evidence[@"metadata_path"], operation)) return NO;
            if (!TLinkRunHistoryRepairJSON(record, record[@"record_path"], operation)) return NO;
        }
    }
    sTLinkRunHistoryRecovered = YES;
    return YES;
    }
}

// The held lock inode is also the intent marker: length 0 clean, 1 pending.
// Cooperating writers never replace/unlink it. No power-loss ordering is implied.
static BOOL TLinkRunHistorySetPending(int lockFd, BOOL pending, NSString *operation, NSString *stage)
{
    int result;
    do { result = ftruncate(lockFd, pending ? 1 : 0); } while (result != 0 && errno == EINTR);
    if (result == 0) return YES;
    sTLinkRunHistoryRecovered = NO;
    TLinkRunHistoryPersistenceFailure(operation, stage, @"history_marker_write_failed");
    return NO;
}

static BOOL TLinkRunHistoryPrepareRecovery(NSArray<NSDictionary *> *runs, NSString *operation, int lockFd)
{
    struct stat marker, root;
    if (lstat(TLinkRunHistoryRootPath().fileSystemRepresentation, &root) != 0 || !S_ISDIR(root.st_mode) ||
        fstat(lockFd, &marker) != 0) {
        sTLinkRunHistoryRecovered = NO;
        TLinkRunHistoryPersistenceFailure(operation, @"recovery_marker", @"history_marker_read_failed");
        return NO;
    }
    if (!S_ISREG(marker.st_mode) || marker.st_nlink != 1 || marker.st_size < 0 || marker.st_size > 1) {
        sTLinkRunHistoryRecovered = NO;
        TLinkRunHistoryPersistenceFailure(operation, @"recovery_marker", @"history_marker_invalid");
        return NO;
    }
    if (marker.st_size == 1) sTLinkRunHistoryRecovered = NO;
    if (!sTLinkRunHistoryRecovered && marker.st_size == 0 &&
        !TLinkRunHistorySetPending(lockFd, YES, operation, @"recovery_marker")) return NO;
    return TLinkRunHistoryRecover(runs, operation);
}

static NSArray<NSDictionary *> *TLinkRunHistoryTrim(NSMutableArray<NSDictionary *> *runs)
{
    const TLinkHistoryRetirementPlan plan(runs.count, kTLinkRunHistoryMaxRecords);
    NSMutableArray<NSDictionary *> *retired = [NSMutableArray arrayWithCapacity:plan.hint];
    for (size_t step = 0; step < plan.retired; ++step) [retired addObject:runs[plan.index(step)]];
    if (plan.retired) [runs removeObjectsInRange:NSMakeRange(plan.keep, plan.retired)];
    return retired;
}

// Retirement owns only exact per-ID leaves, never control files or directories.
static void TLinkRunHistoryPruneArtifact(id rawPath, NSString *expected, NSSet<NSString *> *retained)
{
    if (![rawPath isKindOfClass:[NSString class]] || [rawPath length] == 0) return;
    NSString *path = [rawPath stringByStandardizingPath];
    if (![path hasPrefix:[TLinkRunHistoryRootPath() stringByAppendingString:@"/"]]) return;
    if ([retained containsObject:path]) return;
    if (![path isEqualToString:expected]) {
        TLinkRunHistoryPersistenceFailure(@"prune", @"artifacts", @"path_not_owned");
        return;
    }
    for (NSString *directory in @[TLinkRunHistoryRootPath(), path.stringByDeletingLastPathComponent]) {
        struct stat info;
        if (lstat(directory.fileSystemRepresentation, &info) != 0) {
            if (errno != ENOENT) TLinkRunHistoryPersistenceFailure(@"prune", @"artifacts", @"remove_failed");
            return;
        }
        if (!S_ISDIR(info.st_mode)) {
            TLinkRunHistoryPersistenceFailure(@"prune", @"artifacts", @"path_not_owned");
            return;
        }
    }
    if (!TLinkRunHistoryRemoveArtifact(path)) TLinkRunHistoryPersistenceFailure(@"prune", @"artifacts", @"remove_failed");
}

static void TLinkRunHistoryPrune(NSArray<NSDictionary *> *retired, NSArray<NSDictionary *> *runs)
{
    if (retired.count == 0) return;
    @try { try {
        NSMutableSet<NSString *> *retained = [NSMutableSet set];
        for (NSDictionary *record in runs) {
            @autoreleasepool {
            NSDictionary *evidence = [record[@"failure_evidence"] isKindOfClass:[NSDictionary class]] ? record[@"failure_evidence"] : @{};
            for (id path in @[record[@"record_path"] ?: @"", evidence[@"metadata_path"] ?: @"", evidence[@"screenshot_path"] ?: @""]) {
                if ([path isKindOfClass:[NSString class]] && [path length] > 0) [retained addObject:[path stringByStandardizingPath]];
            }
            }
        }
        for (NSDictionary *oldest in retired) {
            @autoreleasepool {
            @try { try {
                NSString *runId = [oldest[@"run_id"] isKindOfClass:[NSString class]] ? oldest[@"run_id"] : @"";
                if (runId.length == 0) { TLinkRunHistoryPersistenceFailure(@"prune", @"artifacts", @"path_not_owned"); continue; }
                NSString *name = TLinkRunHistorySanitize(runId);
                TLinkRunHistoryPruneArtifact(oldest[@"record_path"], [TLinkRunHistoryRunsPath() stringByAppendingPathComponent:[name stringByAppendingString:@".json"]], retained);
                NSDictionary *evidence = [oldest[@"failure_evidence"] isKindOfClass:[NSDictionary class]] ? oldest[@"failure_evidence"] : @{};
                TLinkRunHistoryPruneArtifact(evidence[@"metadata_path"], [TLinkRunHistoryEvidencePath() stringByAppendingPathComponent:[name stringByAppendingString:@".json"]], retained);
                TLinkRunHistoryPruneArtifact(evidence[@"screenshot_path"], [TLinkRunHistoryEvidencePath() stringByAppendingPathComponent:[name stringByAppendingString:@".png"]], retained);
            } catch (...) { TLinkRunHistoryPersistenceFailure(@"prune", @"artifacts", @"exception"); } }
            @catch (__unused NSException *exception) { TLinkRunHistoryPersistenceFailure(@"prune", @"artifacts", @"exception"); }
            }
        }
    } catch (...) { TLinkRunHistoryPersistenceFailure(@"prune", @"artifacts", @"exception"); } }
    @catch (__unused NSException *exception) { TLinkRunHistoryPersistenceFailure(@"prune", @"artifacts", @"exception"); }
}

NSDictionary *TLinkRunHistoryBegin(NSString *runtime,
                                   NSString *bundlePath,
                                   NSString *entryPath,
                                   NSDictionary *playSettings)
{
    @autoreleasepool {
    @synchronized (TLinkRunHistoryLock()) {
        TLinkRunHistoryEnsureDirectories();
        int lockFd = TLinkRunHistoryAcquireFileLock();
        if (lockFd < 0) { TLinkRunHistoryPersistenceFailure(@"begin", @"lock", @"history_lock_failed"); return @{}; }
        NSString *runId = nil;
        NSDictionary *record = nil;
        NSString *stage = @"prepare";
        @try { try {
            runId = [NSUUID UUID].UUIDString.lowercaseString;
            uint64_t now = TLinkRunHistoryNowMs();
            uint64_t monotonicStarted = TLinkRunHistoryMonotonicMs();
            NSString *recordPath = [TLinkRunHistoryRunsPath() stringByAppendingPathComponent:
                [NSString stringWithFormat:@"%@.json", TLinkRunHistorySanitize(runId)]];
            record = @{
                @"schema": TLinkRunHistorySchemaV1,
                @"run_id": runId,
                @"runtime": runtime ?: @"unknown",
                @"bundle_path": bundlePath ?: @"",
                @"entry_path": entryPath ?: @"",
                @"state": @"running",
                @"started_at_ms": @(now),
                @"ended_at_ms": @0,
                @"duration_ms": @0,
                @"error": @"",
                @"play_settings": [playSettings isKindOfClass:[NSDictionary class]] ? playSettings : @{},
                @"failure_evidence": @{},
                @"record_path": recordPath,
            };
            stage = @"read";
            NSMutableArray *runs = TLinkRunHistoryReadCheckedIndex(@"begin");
            if (!runs) return @{};
            stage = @"recovery";
            if (!TLinkRunHistoryPrepareRecovery(runs, @"begin", lockFd)) return @{};
            [runs insertObject:record atIndex:0];
            NSArray *retired = TLinkRunHistoryTrim(runs);
            stage = @"intent";
            if (!TLinkRunHistorySetPending(lockFd, YES, @"begin", stage)) return @{};
            stage = @"record";
            if (!TLinkRunHistoryWriteJSON(record, recordPath)) { TLinkRunHistoryPersistenceFailure(@"begin", stage, @"write_failed"); return @{}; }
            stage = @"index";
            if (!TLinkRunHistoryWriteIndex(runs)) { TLinkRunHistoryPersistenceFailure(@"begin", stage, @"write_failed"); return @{}; }
            TLinkRunHistoryRememberElapsed(runId, now, monotonicStarted);
            TLinkRunHistoryStoreElapsedProof(runId, now, monotonicStarted);
            stage = @"commit_marker";
            (void)TLinkRunHistorySetPending(lockFd, NO, @"begin", stage);
            TLinkRunHistoryPrune(retired, runs);
        } catch (...) { TLinkRunHistoryPersistenceFailure(@"begin", stage, @"exception"); return @{}; } }
        @catch (__unused NSException *exception) { TLinkRunHistoryPersistenceFailure(@"begin", stage, @"exception"); return @{}; }
        @finally { TLinkRunHistoryReleaseFileLock(lockFd); }
        TLinkEventChannelPublish(runtime ?: @"unknown",
                                 @"script.run",
                                 @"started",
                                 @{
                                     @"run_id": runId,
                                     @"bundle_path": bundlePath ?: @"",
                                     @"entry_path": entryPath ?: @"",
                                 });
        return record;
    }
    }
}

NSDictionary *TLinkRunHistoryFinish(NSString *runId,
                                    NSString *state,
                                    NSString *error,
                                    NSArray<NSString *> *logTail,
                                    NSString *consoleLogPath,
                                    NSString *screenshotPath,
                                    NSString *screenshotError,
                                    NSDictionary *extra)
{
    @autoreleasepool {
    if (runId.length == 0) return @{};
    @synchronized (TLinkRunHistoryLock()) {
        TLinkRunHistoryEnsureDirectories();
        // Preparation is process-serialized, but does not hold the shared file lock.
        NSString *terminalState = state.length > 0 ? state : @"finished";
        NSString *redactedError = TLinkRunHistoryRedactText(error ?: @"");
        if (redactedError.length > kTLinkFailureErrorMaxCharacters) {
            redactedError = [redactedError substringToIndex:kTLinkFailureErrorMaxCharacters];
        }
        BOOL failed = [terminalState isEqualToString:@"failed"] || [terminalState isEqualToString:@"license_revoked"];
        NSArray *tail = @[];
        if (failed) {
            tail = TLinkRunHistoryBoundedLogTail(logTail);
            if (tail.count == 0) tail = TLinkRunHistoryTailFromConsoleFile(consoleLogPath);
        }
        int lockFd = TLinkRunHistoryAcquireFileLock();
        if (lockFd < 0) { TLinkRunHistoryPersistenceFailure(@"finish", @"lock", @"history_lock_failed"); return @{}; }
        NSMutableDictionary *record = nil;
        NSString *stage = @"read";
        @try { try {
            NSMutableArray<NSDictionary *> *runs = TLinkRunHistoryReadCheckedIndex(@"finish");
            if (!runs) return @{};
            stage = @"recovery";
            if (!TLinkRunHistoryPrepareRecovery(runs, @"finish", lockFd)) return @{};
            stage = @"prepare";
            NSUInteger index = [runs indexOfObjectPassingTest:^BOOL(NSDictionary *record, NSUInteger idx, BOOL *stop) {
                (void)idx;
                if ([record[@"run_id"] isEqualToString:runId]) { *stop = YES; return YES; }
                return NO;
            }];
            record = index != NSNotFound ? [runs[index] mutableCopy] : [NSMutableDictionary dictionary];
            uint64_t endedAt = TLinkRunHistoryNowMs();
            uint64_t startedAt = [record[@"started_at_ms"] unsignedLongLongValue];
            record[@"schema"] = TLinkRunHistorySchemaV1;
            record[@"run_id"] = runId;
            record[@"state"] = terminalState;
            record[@"ended_at_ms"] = @(endedAt);
            record[@"duration_ms"] = @(TLinkRunHistoryDuration(runId, startedAt, endedAt));
            record[@"error"] = redactedError;
            if (extra.count > 0) record[@"extra"] = extra;

            stage = @"intent";
            if (!TLinkRunHistorySetPending(lockFd, YES, @"finish", stage)) return @{};
            if (failed) {
                stage = @"evidence";
                NSString *metadataPath = [TLinkRunHistoryEvidencePath() stringByAppendingPathComponent:
                    [NSString stringWithFormat:@"%@.json", TLinkRunHistorySanitize(runId)]];
                NSDictionary *screenshotAttributes = screenshotPath.length > 0
                    ? [[NSFileManager defaultManager] attributesOfItemAtPath:screenshotPath error:nil] : nil;
                BOOL screenshotPresent = [screenshotAttributes fileSize] > 0;
                if (screenshotPresent) {
                    chmod(screenshotPath.fileSystemRepresentation, 0640);
                    lchown(screenshotPath.fileSystemRepresentation, 501, 501);
                }
                NSDictionary *evidence = @{
                    @"schema": TLinkFailureEvidenceSchemaV1,
                    @"run_id": runId,
                    @"captured_at_ms": @(endedAt),
                    @"error": redactedError,
                    @"log_tail": tail ?: @[],
                    @"log_tail_truncated": @([logTail isKindOfClass:[NSArray class]] && logTail.count > kTLinkFailureLogTailMaxLines),
                    @"console_log_path": consoleLogPath ?: @"",
                    @"screenshot_path": screenshotPresent ? screenshotPath : @"",
                    @"screenshot_captured": @(screenshotPresent),
                    @"screenshot_error": screenshotPresent ? @"" : (screenshotError ?: @"not_captured"),
                    @"metadata_path": metadataPath,
                };
                if (!TLinkRunHistoryWriteJSON(evidence, metadataPath)) { TLinkRunHistoryPersistenceFailure(@"finish", stage, @"write_failed"); return @{}; }
                record[@"failure_evidence"] = evidence;
            } else {
                record[@"failure_evidence"] = @{};
            }

            NSString *recordPath = [record[@"record_path"] isKindOfClass:[NSString class]] ? record[@"record_path"] : @"";
            if (recordPath.length == 0) {
                recordPath = [TLinkRunHistoryRunsPath() stringByAppendingPathComponent:
                    [NSString stringWithFormat:@"%@.json", TLinkRunHistorySanitize(runId)]];
                record[@"record_path"] = recordPath;
            }
            if (index != NSNotFound) [runs replaceObjectAtIndex:index withObject:record];
            else [runs insertObject:record atIndex:0];
            NSArray *retired = TLinkRunHistoryTrim(runs);
            stage = @"record";
            if (!TLinkRunHistoryWriteJSON(record, recordPath)) { TLinkRunHistoryPersistenceFailure(@"finish", stage, @"write_failed"); return @{}; }
            stage = @"index";
            if (!TLinkRunHistoryWriteIndex(runs)) { TLinkRunHistoryPersistenceFailure(@"finish", stage, @"write_failed"); return @{}; }
            TLinkRunHistoryForgetElapsed(runId);
            stage = @"commit_marker";
            (void)TLinkRunHistorySetPending(lockFd, NO, @"finish", stage);
            TLinkRunHistoryPrune(retired, runs);
        } catch (...) { TLinkRunHistoryPersistenceFailure(@"finish", stage, @"exception"); return @{}; } }
        @catch (__unused NSException *exception) { TLinkRunHistoryPersistenceFailure(@"finish", stage, @"exception"); return @{}; }
        @finally { TLinkRunHistoryReleaseFileLock(lockFd); }
        TLinkEventChannelPublish(record[@"runtime"] ?: @"unknown",
                                 @"script.run",
                                 terminalState,
                                 @{
                                     @"run_id": runId,
                                     @"state": terminalState,
                                     @"duration_ms": record[@"duration_ms"] ?: @0,
                                     @"error": redactedError ?: @"",
                                     @"evidence_available": @([record[@"failure_evidence"] count] > 0),
                                 });
        return record;
    }
    }
}

// Failed status counts/runs are unknown placeholders, never an empty-history acknowledgment.
static NSDictionary *TLinkRunHistorySnapshotFailure(NSString *code)
{
    return @{
            @"schema": TLinkRunHistorySchemaV1,
            @"state": @"error",
            @"error": code,
            @"root_path": TLinkRunHistoryRootPath(),
            @"persistence_diagnostics": @{@"scope": @"process", @"failure_count": @(sTLinkRunHistoryPersistenceFailures), @"last_failure": sTLinkRunHistoryLastPersistenceFailure ?: @{}},
            @"retention_max_runs": @(kTLinkRunHistoryMaxRecords),
            @"failure_log_tail_max_lines": @(kTLinkFailureLogTailMaxLines),
            @"failure_error_max_characters": @(kTLinkFailureErrorMaxCharacters),
            @"status_log_tail_max_lines": @(kTLinkStatusLogTailMaxLines),
            @"status_log_line_max_characters": @(kTLinkStatusLogLineMaxCharacters),
            @"status_error_max_characters": @(kTLinkStatusErrorMaxCharacters),
            @"failure_console_read_max_bytes": @(kTLinkFailureConsoleLogMaxBytes),
            @"total_count": @0,
            @"failed_count": @0,
            @"runs": @[],
    };
}

NSDictionary *TLinkRunHistorySnapshot(NSUInteger limit)
{
    @autoreleasepool {
    @synchronized (TLinkRunHistoryLock()) {
        NSString *stage = @"prepare";
        @try { try {
            TLinkRunHistoryEnsureDirectories();
            stage = @"lock";
            int lockFd = TLinkRunHistoryAcquireFileLock(YES);
            if (lockFd < 0) {
                TLinkHistoryStatusMemo::Clear();
                TLinkRunHistoryPersistenceFailure(@"snapshot", stage, @"history_lock_failed");
                return TLinkRunHistorySnapshotFailure(@"history_snapshot_lock_failed");
            }
            stage = @"read";
            TLinkHistoryStatusMemo::Read memo(limit == 0 ? kTLinkRunHistorySnapshotDefault : MIN(limit, kTLinkRunHistorySnapshotMax));
            NSMutableArray<NSDictionary *> *runs = nil;
            @try {
                runs = TLinkRunHistoryReadCheckedIndex(@"snapshot",&memo);
            } @finally {
                TLinkRunHistoryReleaseFileLock(lockFd);
            }
            if (!runs) return TLinkRunHistorySnapshotFailure(
                [sTLinkRunHistoryLastPersistenceFailure[@"code"] isEqualToString:@"invalid_index"]
                    ? @"history_snapshot_invalid_index" :
                ([sTLinkRunHistoryLastPersistenceFailure[@"code"] isEqualToString:@"index_too_large"]
                    ? @"history_snapshot_too_large" : @"history_snapshot_read_failed"));
            stage = @"format";
            // The decoded graph belongs to this call; formatting needs no file lock.
            NSUInteger bounded = limit == 0 ? kTLinkRunHistorySnapshotDefault : MIN(limit, kTLinkRunHistorySnapshotMax);
            NSMutableArray<NSDictionary *> *statusRuns=memo.rows;
            NSUInteger total=memo.hit?memo.total:runs.count,failed=memo.hit?memo.failed:0;
            if(!memo.hit){
            NSUInteger selectedCount = MIN(runs.count,bounded);
            statusRuns = [NSMutableArray arrayWithCapacity:selectedCount];
            for (NSUInteger row = 0; row < selectedCount; ++row) {
                @autoreleasepool {
                NSDictionary *source = runs[row];
                NSMutableDictionary *run = [source mutableCopy];
                NSString *sourceError = [source[@"error"] isKindOfClass:[NSString class]] ? source[@"error"] : @"";
                if (sourceError.length > kTLinkStatusErrorMaxCharacters) {
                    run[@"error"] = [sourceError substringToIndex:kTLinkStatusErrorMaxCharacters];
                    run[@"status_error_truncated"] = @YES;
                }
                NSDictionary *sourceEvidence = [source[@"failure_evidence"] isKindOfClass:[NSDictionary class]]
                    ? source[@"failure_evidence"] : @{};
                if (sourceEvidence.count > 0) {
                    NSMutableDictionary *evidence = [sourceEvidence mutableCopy];
                    NSString *evidenceError = [sourceEvidence[@"error"] isKindOfClass:[NSString class]]
                        ? sourceEvidence[@"error"] : @"";
                    if (evidenceError.length > kTLinkStatusErrorMaxCharacters) {
                        evidence[@"error"] = [evidenceError substringToIndex:kTLinkStatusErrorMaxCharacters];
                        evidence[@"status_error_truncated"] = @YES;
                    }
                    NSArray *sourceTail = [sourceEvidence[@"log_tail"] isKindOfClass:[NSArray class]]
                        ? sourceEvidence[@"log_tail"] : @[];
                    NSUInteger start = sourceTail.count > kTLinkStatusLogTailMaxLines
                        ? sourceTail.count - kTLinkStatusLogTailMaxLines : 0;
                    NSMutableArray<NSString *> *tail = [NSMutableArray arrayWithCapacity:sourceTail.count-start];
                    for (NSUInteger index = start; index < sourceTail.count; index++) {
                        @autoreleasepool {
                        NSString *line = [sourceTail[index] isKindOfClass:[NSString class]]
                            ? sourceTail[index] : [sourceTail[index] description];
                        if (line.length > kTLinkStatusLogLineMaxCharacters) {
                            line = [line substringToIndex:kTLinkStatusLogLineMaxCharacters];
                        }
                        [tail addObject:line ?: @""];
                        }
                    }
                    evidence[@"log_tail"] = tail;
                    evidence[@"status_log_tail_truncated"] = @(sourceTail.count > tail.count);
                    run[@"failure_evidence"] = evidence;
                }
                [statusRuns addObject:run];
                }
            }
            for (NSDictionary *run in runs) {
                NSString *state = run[@"state"];
                if ([state isEqualToString:@"failed"] || [state isEqualToString:@"license_revoked"]) failed++;
            }
                TLinkHistoryStatusMemo::Offer(memo.bytes,bounded,statusRuns,total,failed);
            }
            memo.bytes=nil;
            NSDictionary *snapshot = @{
                @"schema": TLinkRunHistorySchemaV1,
                @"state": @"implemented",
                @"root_path": TLinkRunHistoryRootPath(),
                @"persistence_diagnostics": @{@"scope": @"process", @"failure_count": @(sTLinkRunHistoryPersistenceFailures), @"last_failure": sTLinkRunHistoryLastPersistenceFailure ?: @{}},
                @"retention_max_runs": @(kTLinkRunHistoryMaxRecords),
                @"failure_log_tail_max_lines": @(kTLinkFailureLogTailMaxLines),
                @"failure_error_max_characters": @(kTLinkFailureErrorMaxCharacters),
                @"status_log_tail_max_lines": @(kTLinkStatusLogTailMaxLines),
                @"status_log_line_max_characters": @(kTLinkStatusLogLineMaxCharacters),
                @"status_error_max_characters": @(kTLinkStatusErrorMaxCharacters),
                @"failure_console_read_max_bytes": @(kTLinkFailureConsoleLogMaxBytes),
                @"total_count": @(total),
                @"failed_count": @(failed),
                @"runs": statusRuns,
            };
            return snapshot;
        } catch (...) {} }
        @catch (__unused NSException *exception) {}
        TLinkHistoryStatusMemo::Clear();
        TLinkRunHistoryPersistenceFailure(@"snapshot", stage, @"exception");
        return TLinkRunHistorySnapshotFailure(@"history_snapshot_exception");
    }
    }
}
