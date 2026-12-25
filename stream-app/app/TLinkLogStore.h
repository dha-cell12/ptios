#import <Foundation/Foundation.h>
#import "TLinkDiagnosticLogStream.h"

NS_ASSUME_NONNULL_BEGIN

// Posted on the main queue whenever lines are appended or cleared.
extern NSNotificationName const TLinkLogStoreDidAppendNotification;

// ---------------------------------------------------------------------------
// TLinkLogStore
//
// Shared ring buffer for service/UI log lines. Replaces per-screen
// stringByAppendingString log views (O(n^2) growth) with a capped store that
// screens observe via TLinkLogStoreDidAppendNotification.
// ---------------------------------------------------------------------------
@interface TLinkLogStore : NSObject

@property (class, nonatomic, readonly) TLinkLogStore *sharedStore;

// Maximum number of retained lines (ring buffer). Defaults to 500.
@property (nonatomic, assign) NSUInteger maximumLineCount;

// Appends a line with an [HH:mm:ss] timestamp prefix. Safe from any queue;
// the mutation and notification happen on the main queue.
- (void)appendLine:(NSString *)line;

// Snapshot of retained lines (oldest first).
- (NSArray<NSString *> *)allLines;

// The most recent `count` lines (oldest first).
- (NSArray<NSString *> *)recentLines:(NSUInteger)count;

// L2a: local, read-only bounded query. No system-wide/remote/crash source.
// Entries use ingestion timestamps and unknown legacy severity. Calls from
// background queues synchronously join the existing main owner queue.
+ (NSDictionary *)diagnosticQueryCapabilities;
- (NSDictionary *)queryWithOptions:(nullable NSDictionary *)options;

// L2b: future ingestions only, fixed local source, finite lifetime and bounded
// pending/batch/total bytes. Clear/deallocation ends streams for this instance.
+ (NSDictionary *)diagnosticStreamCapabilities;
- (nullable TLinkDiagnosticLogStream *)streamWithOptions:(nullable NSDictionary *)options
                                               handler:(TLinkDiagnosticLogStreamHandler)handler
                                                 error:(NSDictionary * _Nullable * _Nullable)error;

- (void)clear;

@end

NS_ASSUME_NONNULL_END
