#import "LicenseLifecycleCoordinator.h"
#import "LicenseManager.h"
#import <CoreFoundation/CoreFoundation.h>
#if defined(TLINK_LICENSE_ROOTFULL_RUNTIME)
#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>
#include <string.h>
#include "../../shared/TLinkLicenseReloadIO.h"
#else
#import "TLinkSocketClient.h"
#endif
#import "../../shared/TLinkLicenseVerifier.h"
#include <math.h>
#include <stdlib.h>
#include <mach/mach_time.h>
#include "../../shared/TLinkLicenseRetry.h"

NSString *const SCLicenseLifecycleDidChangeNotification = @"SCLicenseLifecycleDidChangeNotification";

static NSString *const kTLinkLicenseLifecycleDiagnosticsPath = @"/var/mobile/Library/TLinkauto/runtime/license_lifecycle.plist";
static const NSTimeInterval kTLinkLicenseRefreshWindow = 6.0 * 60.0 * 60.0;
static const NSTimeInterval kTLinkLicenseBackoffBase = 60.0;
static const NSTimeInterval kTLinkLicenseBackoffMaximum = 6.0 * 60.0 * 60.0;
static const NSUInteger kTLinkLicenseRefreshHistoryLimit = 20;

#if defined(TLINK_LICENSE_ROOTFULL_RUNTIME)
static NSString *SCLicenseRootfullReloadRequest(void)
{
    const auto baseIO = TLinkHelperIO::posixOps();
    const auto window = TLinkLicenseReloadIO::window(baseIO.now(baseIO.context));
    TLinkVPNBrokerClientIO::BoundedOps bounded(baseIO, window);
    const auto io = bounded.ops();
    TLinkHelperIO::Socket descriptor(socket(AF_INET, SOCK_STREAM, 0));
    if (descriptor.fd() < 0 || !descriptor.prepare().ok()) return @"socket_create_failed";
    auto connectOps = TLinkVPNBrokerClientIO::posixConnectOps();
    connectOps.begin = [](void *, int fd, int &error) {
        sockaddr_in address{}; address.sin_family = AF_INET; address.sin_port = htons(6000);
        inet_pton(AF_INET, "127.0.0.1", &address.sin_addr);
        const int result = ::connect(fd, reinterpret_cast<sockaddr *>(&address), sizeof(address));
        if (result < 0) error = errno;
        return result;
    };
    auto reply = TLinkLicenseReloadIO::request(io, connectOps, descriptor.fd(), window);
    descriptor.close();
    using Failure = TLinkLicenseReloadIO::Failure;
    if (reply.failure == Failure::Connect) return @"streamd_connect_failed";
    if (reply.failure == Failure::Send) return @"streamd_send_failed";
    if (reply.failure == Failure::Read) return @"streamd_no_response";
    if (!window.remaining(io.now(io.context))) return @"streamd_no_response";
    reply.bytes.push_back(0);
    NSString *value = [NSString stringWithUTF8String:(const char *)reply.bytes.data()] ?: @"streamd_invalid_response";
    if (!window.remaining(io.now(io.context))) return @"streamd_no_response";
    return [value stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
}
#endif

static NSString *SCLicenseRequestDaemonReload(void)
{
#if defined(TLINK_LICENSE_ROOTFULL_RUNTIME)
    return SCLicenseRootfullReloadRequest();
#else
    return [TLinkSocketClient requestTask:76 args:@[@"reload"] timeout:2.0];
#endif
}

// BEGIN background refresh subscriber.
@interface SCBackgroundRefreshSubscription : NSObject <SCLicenseRefreshSubscription>
- (instancetype)initWithCompletion:(SCLicenseLifecycleCompletion)completion retirement:(dispatch_block_t)retirement;
- (void)deliverSuccess:(BOOL)success message:(NSString *)message;
@end

@implementation SCBackgroundRefreshSubscription {
    BOOL _settled;
    SCLicenseLifecycleCompletion _completion;
    dispatch_block_t _retirement;
}
- (instancetype)initWithCompletion:(SCLicenseLifecycleCompletion)completion retirement:(dispatch_block_t)retirement
{
    self = [super init];
    if (self) {
        _completion = [completion copy];
        _retirement = [retirement copy];
    }
    return self;
}
- (void)settle:(BOOL)deliver success:(BOOL)success message:(NSString *)message
{
    SCLicenseLifecycleCompletion completion = nil;
    dispatch_block_t retirement = nil;
    @synchronized (self) {
        if (_settled) return;
        _settled = YES;
        completion = _completion; _completion = nil;
        retirement = _retirement; _retirement = nil;
    }
    // Detach before coordinator removal or caller/destructor reentry.
    if (retirement) retirement();
    if (deliver && completion) completion(success, message);
}
- (void)cancel { [self settle:NO success:NO message:nil]; }
- (void)deliverSuccess:(BOOL)success message:(NSString *)message { [self settle:YES success:success message:message]; }
@end
// END background refresh subscriber.

@interface SCLicenseLifecycleCoordinator ()
// BEGIN synchronous diagnostics batch.
@property(nonatomic, assign) BOOL diagnosticsBatchActive;
@property(nonatomic, strong) NSDictionary *diagnosticsBatchState;
- (void)performDiagnosticsBatch:(dispatch_block_t)changes;
// END synchronous diagnostics batch.
@property(nonatomic, strong) SCLicenseManager *manager;
@property(nonatomic, assign, getter=isRequestInFlight) BOOL requestInFlight;
@property(nonatomic, copy) NSString *operationKind;
@property(nonatomic, strong) NSMutableArray *pendingRefreshCompletions;
@property(nonatomic, strong) NSMutableDictionary *refreshSubscriberCallbacks;
@property(nonatomic, strong) dispatch_queue_t refreshSubscriberQueue;
// BEGIN daemon reload ownership.
@property(nonatomic, strong) dispatch_queue_t daemonReloadQueue;
@property(nonatomic, strong) NSObject *daemonReloadIdentity;
@property(nonatomic, assign) BOOL daemonReloadPending;
- (void)requestDaemonReload;
- (void)performDaemonReload:(NSObject *)identity retry:(BOOL)retry;
- (void)recordDaemonReload:(NSString *)response retry:(BOOL)retry;
// END daemon reload ownership.
// BEGIN refresh decision ownership.
@property(nonatomic, strong) dispatch_queue_t refreshDecisionQueue;
@property(nonatomic, strong) NSObject *refreshOperationIdentity;
@property(nonatomic, assign) BOOL refreshForceRequested;
@property(nonatomic, assign) BOOL refreshResultClaimed;
- (void)updateDiagnostics:(NSDictionary *)values refreshHistoryEvent:(NSDictionary *)event;
- (void)updateDiagnostics:(NSDictionary *)values refreshHistoryEvent:(NSDictionary *)event stateMutation:(void (^)(NSMutableDictionary *))mutation;
- (void)finishOperation:(NSString *)kind success:(BOOL)success message:(NSString *)message
             completion:(SCLicenseLifecycleCompletion)completion diagnostics:(NSDictionary *)extra notify:(BOOL)notify;
// END refresh decision ownership.
@property(nonatomic, strong) dispatch_queue_t uiSnapshotQueue;
@property(nonatomic, copy) NSDictionary *uiLicenseSnapshot;
@property(nonatomic, assign) BOOL uiSnapshotRefreshInFlight;
@property(nonatomic, assign) BOOL uiSnapshotRefreshPending;
@property(nonatomic, copy) NSString *uiSnapshotPendingReason;
@property(nonatomic, assign) uint64_t uiSnapshotRefreshCount;
@property(nonatomic, assign) double uiSnapshotLastRefreshMs;
@property(nonatomic, assign) double uiSnapshotMaxRefreshMs;
@end

@implementation SCLicenseLifecycleCoordinator {
    TLinkLicenseRetry::Window _retryWindow;
}

+ (instancetype)sharedCoordinator
{
    static SCLicenseLifecycleCoordinator *coordinator = nil;
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        coordinator = [[SCLicenseLifecycleCoordinator alloc] init];
    });
    return coordinator;
}

- (instancetype)init
{
    self = [super init];
    if (self) {
        _manager = [SCLicenseManager sharedManager];
        _pendingRefreshCompletions = [NSMutableArray array];
        _refreshSubscriberCallbacks = [NSMutableDictionary dictionary];
        _refreshSubscriberQueue = dispatch_queue_create("com.tlinkauto.license-subscriber-retirement", DISPATCH_QUEUE_SERIAL);
        _refreshDecisionQueue = dispatch_queue_create("com.tlinkauto.license-refresh-decision", DISPATCH_QUEUE_SERIAL);
        _daemonReloadQueue = dispatch_queue_create("com.tlinkauto.license-daemon-reload", DISPATCH_QUEUE_SERIAL);
        _uiSnapshotQueue = dispatch_queue_create("com.tlinkauto.license-ui-snapshot",
                                                  DISPATCH_QUEUE_SERIAL);
        _uiLicenseSnapshot = @{
            @"snapshot_ready": @NO,
            @"state": @"loading",
            @"licensed": @NO,
            @"effective_access": @NO,
            @"enforcement_enabled": @YES,
            @"features": @[],
            @"source": @"ui_snapshot_initial",
        };
    }
    return self;
}

- (NSString *)diagnosticsPath
{
    return kTLinkLicenseLifecycleDiagnosticsPath;
}

- (uint64_t)nowMilliseconds
{
    return (uint64_t)([[NSDate date] timeIntervalSince1970] * 1000.0);
}

- (NSDictionary *)diagnostics
{
    NSMutableDictionary *state = nil;
    @synchronized (self) {
        state = self.diagnosticsBatchActive && self.diagnosticsBatchState
            ? [self.diagnosticsBatchState mutableCopy]
            : [[NSDictionary dictionaryWithContentsOfFile:kTLinkLicenseLifecycleDiagnosticsPath] mutableCopy];
        if (!state) state = [NSMutableDictionary dictionary];
        state[@"request_in_flight"] = @(self.requestInFlight);
        state[@"operation"] = self.operationKind ?: @"none";
        state[@"ui_snapshot_ready"] = @(self.uiLicenseSnapshot != nil &&
                                        [self.uiLicenseSnapshot[@"snapshot_ready"] boolValue]);
        state[@"ui_snapshot_refresh_in_flight"] = @(self.uiSnapshotRefreshInFlight);
        state[@"ui_snapshot_refresh_count"] = @(self.uiSnapshotRefreshCount);
        state[@"ui_snapshot_last_refresh_ms"] = @(self.uiSnapshotLastRefreshMs);
        state[@"ui_snapshot_max_refresh_ms"] = @(self.uiSnapshotMaxRefreshMs);
        state[@"ui_snapshot_generation"] = self.uiLicenseSnapshot[@"license_generation"] ?: @0;
    }
    state[@"verifier_performance"] = TLinkLicensePerformanceDictionary();
    state[@"path"] = kTLinkLicenseLifecycleDiagnosticsPath;
    return state;
}

- (NSDictionary *)cachedLicenseStatus
{
    @synchronized (self) {
        return [self.uiLicenseSnapshot copy] ?: @{};
    }
}

- (BOOL)cachedFeatureAllowed:(NSString *)feature reason:(NSString **)reason
{
    NSDictionary *status = [self cachedLicenseStatus];
    if (![status[@"snapshot_ready"] boolValue]) {
        if (reason) *reason = @"license_status_loading";
        return NO;
    }
    if (![status[@"enforcement_enabled"] boolValue]) return YES;
    if (![status[@"licensed"] boolValue]) {
        if (reason) *reason = status[@"error"] ?: @"license_required";
        return NO;
    }
    NSArray *features = [status[@"features"] isKindOfClass:[NSArray class]]
        ? status[@"features"]
        : @[];
    if (feature.length == 0 ||
        [features containsObject:@"all"] ||
        [features containsObject:feature]) {
        return YES;
    }
    if (reason) {
        *reason = [NSString stringWithFormat:@"license_feature_not_enabled feature=%@",
                   feature ?: @"unknown"];
    }
    return NO;
}

- (void)refreshLicenseUISnapshotAsyncForReason:(NSString *)reason
{
    NSString *requestedReason = [reason copy];
    @synchronized (self) {
        if (self.uiSnapshotRefreshInFlight) {
            self.uiSnapshotRefreshPending = YES;
            self.uiSnapshotPendingReason = requestedReason ?: @"coalesced_change";
            return;
        }
        self.uiSnapshotRefreshInFlight = YES;
    }
    dispatch_async(self.uiSnapshotQueue, ^{
        NSString *currentReason = requestedReason ?: @"unspecified";
        for (;;) {
            @autoreleasepool {
                @synchronized (self) {
                    if (self.uiSnapshotRefreshPending) {
                        currentReason = self.uiSnapshotPendingReason ?: @"coalesced_change";
                        self.uiSnapshotRefreshPending = NO;
                        self.uiSnapshotPendingReason = nil;
                    }
                }
                BOOL published = NO;
                @try {
                    try {
                        CFAbsoluteTime startedAt = CFAbsoluteTimeGetCurrent();
                        NSMutableDictionary *snapshot = [TLinkLicenseStatusDictionary() mutableCopy];
                        if (!snapshot) snapshot = [NSMutableDictionary dictionary];
                        double elapsedMs = (CFAbsoluteTimeGetCurrent() - startedAt) * 1000.0;
                        snapshot[@"snapshot_ready"] = @YES;
                        snapshot[@"snapshot_reason"] = currentReason;
                        snapshot[@"snapshot_created_at_ms"] = @([self nowMilliseconds]);
                        snapshot[@"snapshot_refresh_ms"] = @(elapsedMs);
                        snapshot[@"source"] = @"rootfull_ui_memory_snapshot";

                        @synchronized (self) {
                            self.uiLicenseSnapshot = [snapshot copy];
                            self.uiSnapshotRefreshCount++;
                            self.uiSnapshotLastRefreshMs = elapsedMs;
                            self.uiSnapshotMaxRefreshMs = MAX(self.uiSnapshotMaxRefreshMs, elapsedMs);
                            published = YES;
                        }
                        [self updateDiagnostics:@{
                            @"ui_snapshot_policy": @"background_generation_driven_v1",
                            @"ui_snapshot_refresh_count": @(self.uiSnapshotRefreshCount),
                            @"ui_snapshot_last_refresh_ms": @(elapsedMs),
                            @"ui_snapshot_max_refresh_ms": @(self.uiSnapshotMaxRefreshMs),
                            @"ui_snapshot_generation": snapshot[@"license_generation"] ?: @0,
                            @"ui_snapshot_reason": currentReason,
                            @"verifier_performance": TLinkLicensePerformanceDictionary(),
                        }];
                    } catch (...) {}
                } @catch (NSException *exception) { (void)exception; }
                if (published) {
                    dispatch_async(dispatch_get_main_queue(), ^{
                        [[NSNotificationCenter defaultCenter]
                            postNotificationName:SCLicenseLifecycleDidChangeNotification
                                          object:self
                                        userInfo:@{@"reason": @"ui_snapshot_updated"}];
                    });
                }
            }
            @synchronized (self) {
                if (!self.uiSnapshotRefreshPending) {
                    self.uiSnapshotRefreshInFlight = NO;
                    return;
                }
            }
        }
    });
}

- (void)updateDiagnostics:(NSDictionary *)values refreshHistoryEvent:(NSDictionary *)event
{
    [self updateDiagnostics:values refreshHistoryEvent:event stateMutation:nil];
}

- (void)updateDiagnostics:(NSDictionary *)values refreshHistoryEvent:(NSDictionary *)event stateMutation:(void (^)(NSMutableDictionary *))mutation
{
    if (values.count == 0 && event.count == 0 && !mutation) return;
    @synchronized (self) {
        BOOL continuing = self.diagnosticsBatchActive && self.diagnosticsBatchState != nil;
        if (!continuing) {
            NSString *directory = [kTLinkLicenseLifecycleDiagnosticsPath stringByDeletingLastPathComponent];
            [[NSFileManager defaultManager] createDirectoryAtPath:directory
                                      withIntermediateDirectories:YES
                                                       attributes:nil
                                                            error:nil];
        }
        // Stage each mutation independently: a throwing mutation cannot publish
        // a partial change along with an earlier successful batched update.
        NSMutableDictionary *state = continuing ? [self.diagnosticsBatchState mutableCopy]
            : [[NSDictionary dictionaryWithContentsOfFile:kTLinkLicenseLifecycleDiagnosticsPath] mutableCopy];
        if (!state) state = [NSMutableDictionary dictionary];
        if (mutation) mutation(state);
        if (event.count > 0) {
            NSArray *stored = [state[@"refresh_history"] isKindOfClass:[NSArray class]] ? state[@"refresh_history"] : @[];
            NSMutableArray *history = [stored mutableCopy];
            [history addObject:event];
            if (history.count > kTLinkLicenseRefreshHistoryLimit) {
                NSRange overflow = NSMakeRange(0, history.count - kTLinkLicenseRefreshHistoryLimit);
                [history removeObjectsInRange:overflow];
            }
            state[@"refresh_history"] = history;
        }
        if (values.count > 0) [state addEntriesFromDictionary:values];
        state[@"mode"] = @"foreground_bg_single_flight_backoff_v1";
        state[@"updated_at_ms"] = @([self nowMilliseconds]);
        if (self.diagnosticsBatchActive) {
            // Match the preceding XML write/read snapshot, including unsigned
            // numbers and date normalization. CF deep copy can narrow numbers.
            @autoreleasepool {
            if ([NSPropertyListSerialization propertyList:state isValidForFormat:NSPropertyListXMLFormat_v1_0]) {
                NSData *encoded = [NSPropertyListSerialization dataWithPropertyList:state
                    format:NSPropertyListXMLFormat_v1_0 options:0 error:nil];
                NSDictionary *snapshot = encoded ? [NSPropertyListSerialization propertyListWithData:encoded
                    options:NSPropertyListImmutable format:NULL error:nil] : nil;
                if ([snapshot isKindOfClass:[NSDictionary class]]) self.diagnosticsBatchState = snapshot;
            }
            }
        } else [state writeToFile:kTLinkLicenseLifecycleDiagnosticsPath atomically:YES];
    }
}

// BEGIN synchronous diagnostics batch implementation.
- (void)performDiagnosticsBatch:(dispatch_block_t)changes
{
    if (!changes) return;
    @autoreleasepool {
    @synchronized (self) {
        if (self.diagnosticsBatchActive) { changes(); return; }
        self.diagnosticsBatchActive = YES;
        @try {
            changes();
        } @finally {
            NSDictionary *state = self.diagnosticsBatchState;
            // Detach before the writer, including its nil/NO/NS/C++ outcomes.
            self.diagnosticsBatchState = nil;
            self.diagnosticsBatchActive = NO;
            // Auxiliary flush failures cannot replace a primary exception or
            // turn an already completed terminal operation into a replay.
            @try {
                try { if (state) [state writeToFile:kTLinkLicenseLifecycleDiagnosticsPath atomically:YES]; }
                catch (...) {}
            } @catch (NSException *exception) { (void)exception; }
        }
    }
    }
}
// END synchronous diagnostics batch implementation.

- (void)updateDiagnostics:(NSDictionary *)values
{
    [self updateDiagnostics:values refreshHistoryEvent:nil];
}

- (void)appendRefreshHistoryEvent:(NSDictionary *)event
{
    [self updateDiagnostics:nil refreshHistoryEvent:event];
}

- (void)deliverCompletion:(SCLicenseLifecycleCompletion)completion success:(BOOL)success message:(NSString *)message
{
    if (!completion) return;
    dispatch_async(dispatch_get_main_queue(), ^{
        completion(success, message ?: @"");
    });
}

- (BOOL)beginOperation:(NSString *)kind completion:(SCLicenseLifecycleCompletion)completion
{
    @synchronized (self) {
        if (self.requestInFlight) {
            if ([kind isEqualToString:@"refresh"] && [self.operationKind isEqualToString:@"refresh"] && completion) {
                [self.pendingRefreshCompletions addObject:[completion copy]];
            } else {
                [self deliverCompletion:completion success:NO message:@"license_request_in_progress"];
            }
            return NO;
        }
        self.requestInFlight = YES;
        self.operationKind = kind ?: @"unknown";
        if ([kind isEqualToString:@"refresh"] && completion) {
            [self.pendingRefreshCompletions addObject:[completion copy]];
        }
    }
    if ([kind isEqualToString:@"refresh"]) return YES;
    [self updateDiagnostics:@{
        @"request_in_flight": @YES,
        @"operation": kind ?: @"unknown",
    }];
    dispatch_async(dispatch_get_main_queue(), ^{
        [[NSNotificationCenter defaultCenter] postNotificationName:SCLicenseLifecycleDidChangeNotification object:self];
    });
    return YES;
}

- (void)finishOperation:(NSString *)kind success:(BOOL)success message:(NSString *)message completion:(SCLicenseLifecycleCompletion)completion
{
    [self finishOperation:kind success:success message:message completion:completion diagnostics:nil notify:YES];
}

- (void)finishOperation:(NSString *)kind success:(BOOL)success message:(NSString *)message completion:(SCLicenseLifecycleCompletion)completion diagnostics:(NSDictionary *)extra notify:(BOOL)notify
{
    NSArray *refreshCompletions = nil;
    @synchronized (self) {
        if ([kind isEqualToString:@"refresh"]) {
            refreshCompletions = [self.pendingRefreshCompletions copy];
            [self.pendingRefreshCompletions removeAllObjects];
            self.refreshOperationIdentity = nil;
            self.refreshForceRequested = NO;
            self.refreshResultClaimed = NO;
        }
        self.requestInFlight = NO;
        self.operationKind = @"none";
    }
    NSMutableDictionary *values = extra ? [extra mutableCopy] : [NSMutableDictionary dictionary];
    values[@"request_in_flight"] = @NO;
    values[@"operation"] = @"none";
    [self updateDiagnostics:values];
    if ([kind isEqualToString:@"refresh"]) {
        for (id value in refreshCompletions) {
            SCLicenseLifecycleCompletion callback = (SCLicenseLifecycleCompletion)value;
            [self deliverCompletion:callback success:success message:message];
        }
    } else {
        [self deliverCompletion:completion success:success message:message];
    }
    if (notify) {
        dispatch_async(dispatch_get_main_queue(), ^{
            [[NSNotificationCenter defaultCenter] postNotificationName:SCLicenseLifecycleDidChangeNotification object:self];
        });
    }
}

// BEGIN refresh decision completion gates.
- (BOOL)finishSkippedRefresh:(NSObject *)identity decision:(NSString *)decision trigger:(NSString *)trigger
{
    @synchronized (self) {
        if (self.refreshOperationIdentity != identity) return YES;
        if (self.refreshForceRequested) return NO;
        [self finishOperation:@"refresh" success:YES message:decision completion:nil diagnostics:@{
            @"last_decision_at_ms": @([self nowMilliseconds]),
            @"last_decision": decision ?: @"refresh_not_needed",
            @"last_trigger": trigger ?: @"unknown",
        } notify:NO];
        return YES;
    }
}

- (BOOL)claimRefreshResult:(NSObject *)identity
{
    @synchronized (self) {
        if (self.refreshOperationIdentity != identity || self.refreshResultClaimed) return NO;
        self.refreshResultClaimed = YES;
        return YES;
    }
}

- (void)finishRefresh:(NSObject *)identity success:(BOOL)success message:(NSString *)message
{
    @synchronized (self) {
        if (self.refreshOperationIdentity == identity)
            [self finishOperation:@"refresh" success:success message:message completion:nil];
    }
}

- (void)failRefreshException:(NSObject *)identity ownsResult:(BOOL)ownsResult
{
    @synchronized (self) {
        if (self.refreshOperationIdentity != identity || (self.refreshResultClaimed && !ownsResult)) return;
        self.refreshResultClaimed = YES;
        [self finishOperation:@"refresh" success:NO message:@"license_refresh_exception" completion:nil diagnostics:@{
            @"last_result": @"failed",
            @"last_error": @"license_refresh_exception",
        } notify:YES];
    }
}
// END refresh decision completion gates.

- (void)publishLicenseChange:(NSString *)reason
{
    TLinkLicenseInvalidateCache();
    [self refreshLicenseUISnapshotAsyncForReason:reason ?: @"license_change"];
    uint64_t generation = TLinkLicenseGeneration();
    [self updateDiagnostics:@{
        @"last_change_at_ms": @([self nowMilliseconds]),
        @"last_change_reason": reason ?: @"unknown",
        @"license_generation": @(generation),
    }];
    dispatch_async(dispatch_get_main_queue(), ^{
        [[NSNotificationCenter defaultCenter] postNotificationName:SCLicenseLifecycleDidChangeNotification
                                                            object:self
                                                          userInfo:@{@"reason": reason ?: @"unknown"}];
    });
    [self requestDaemonReload];
}

// BEGIN coalesced daemon reload.
- (void)requestDaemonReload
{
    NSObject *identity;
    @synchronized (self) {
        if (self.daemonReloadIdentity) {
            self.daemonReloadPending = YES;
            return;
        }
        identity = [NSObject new];
        self.daemonReloadIdentity = identity;
        self.daemonReloadPending = NO;
    }
    dispatch_async(self.daemonReloadQueue, ^{ [self performDaemonReload:identity retry:NO]; });
}

- (void)recordDaemonReload:(NSString *)response retry:(BOOL)retry
{
    // Diagnostics failure must neither strand admission nor replay a successful reload.
    @try {
        try {
            [self updateDiagnostics:retry ? @{
                @"streamd_invalidate_retry_at_ms": @([self nowMilliseconds]),
                @"streamd_invalidate_retry_response": response ?: @"no_response",
            } : @{
                @"streamd_invalidate_at_ms": @([self nowMilliseconds]),
                @"streamd_invalidate_response": response ?: @"no_response",
            }];
        } catch (...) {}
    } @catch (NSException *exception) { (void)exception; }
}

- (void)performDaemonReload:(NSObject *)identity retry:(BOOL)retry
{
    @synchronized (self) {
        if (self.daemonReloadIdentity != identity) return;
        // A publication during the retry delay turns that wake into a fresh attempt.
        if (self.daemonReloadPending) retry = NO;
        self.daemonReloadPending = NO;
    }
    NSString *response = nil;
    BOOL success = NO;
    @try {
        try {
            response = SCLicenseRequestDaemonReload();
            success = [response hasPrefix:@"0;;"];
        } catch (...) { response = @"daemon_reload_exception"; }
    } @catch (NSException *exception) {
        (void)exception;
        response = @"daemon_reload_exception";
    }
    [self recordDaemonReload:response retry:retry];
    BOOL pending;
    @synchronized (self) {
        if (self.daemonReloadIdentity != identity) return;
        pending = self.daemonReloadPending;
        self.daemonReloadPending = NO;
        if (!pending && (success || retry)) {
            self.daemonReloadIdentity = nil;
            return;
        }
    }
    if (pending) {
        dispatch_async(self.daemonReloadQueue, ^{ [self performDaemonReload:identity retry:NO]; });
    } else {
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(1.0 * NSEC_PER_SEC)),
                       self.daemonReloadQueue, ^{ [self performDaemonReload:identity retry:YES]; });
    }
}
// END coalesced daemon reload.

- (BOOL)automaticRefreshNeededForStatus:(NSDictionary *)status reason:(NSString **)reason
{
    NSString *state = [status[@"state"] isKindOfClass:[NSString class]] ? status[@"state"] : @"invalid";
    if ([state isEqualToString:@"offline_grace"]) {
        if (reason) *reason = @"offline_grace_refresh_required";
        return YES;
    }
    if (![state isEqualToString:@"valid"]) {
        if (reason) *reason = [NSString stringWithFormat:@"state_%@_does_not_auto_refresh", state];
        return NO;
    }
    NSTimeInterval expiresAt = [status[@"expires_at"] doubleValue];
    NSTimeInterval remaining = expiresAt - [[NSDate date] timeIntervalSince1970];
    if (expiresAt <= 0 || remaining > kTLinkLicenseRefreshWindow) {
        if (reason) *reason = @"lease_outside_six_hour_refresh_window";
        return NO;
    }
    if (reason) *reason = @"lease_inside_six_hour_refresh_window";
    return YES;
}

// BEGIN continuous license retry window.
- (uint64_t)monotonicMilliseconds
{
    static const mach_timebase_info_data_t scale = [] {
        mach_timebase_info_data_t value{};
        if (mach_timebase_info(&value) != KERN_SUCCESS) value = {};
        return value;
    }();
    if (!scale.numer || !scale.denom) return TLinkLicenseRetry::Window::Invalid;
    const __uint128_t value = (__uint128_t)mach_continuous_time() * scale.numer / ((uint64_t)scale.denom * 1000000);
    return value >= UINT64_MAX ? TLinkLicenseRetry::Window::Invalid : (uint64_t)value;
}

- (BOOL)backoffAllowsAttempt:(NSString **)reason
{
    @synchronized (self) {
        NSDictionary *state = [NSDictionary dictionaryWithContentsOfFile:kTLinkLicenseLifecycleDiagnosticsPath];
        uint64_t nextAttempt = [state[@"next_attempt_at_ms"] unsignedLongLongValue];
        if (!_retryWindow.allows(nextAttempt, [self nowMilliseconds], [self monotonicMilliseconds])) {
            if (reason) *reason = [NSString stringWithFormat:@"refresh_backoff_until_%llu",
                                  (unsigned long long)nextAttempt];
            return NO;
        }
        return YES;
    }
}
// END continuous license retry window.

- (void)recordRefreshFailure:(NSString *)message trigger:(NSString *)trigger historyEvent:(NSDictionary *)event
{
    [self updateDiagnostics:nil refreshHistoryEvent:event stateMutation:^(NSMutableDictionary *existing) {
        NSInteger failures = (NSInteger)TLinkLicenseRetry::FailureCount([existing[@"consecutive_failures"] integerValue]);
        NSInteger exponent = MIN(8, failures - 1);
        NSTimeInterval delay = MIN(kTLinkLicenseBackoffMaximum,
                                   kTLinkLicenseBackoffBase * pow(2.0, (double)exponent));
        uint32_t jitterValue = arc4random_uniform(4001);
        double jitter = 0.8 + ((double)jitterValue / 10000.0);
        uint64_t retryDelay = (uint64_t)(delay * jitter * 1000.0);
        uint64_t monotonic = [self monotonicMilliseconds];
        uint64_t nextAttempt = TLinkLicenseRetry::Deadline([self nowMilliseconds], retryDelay);
        // The next eligibility check must still observe this same persisted
        // epoch. A failed/changed write cannot authorize a cached deadline.
        self->_retryWindow.start(nextAttempt, monotonic, retryDelay);
        [existing addEntriesFromDictionary:@{
            @"last_result": @"failed",
            @"last_error": message ?: @"license_refresh_failed",
            @"last_trigger": trigger ?: @"unknown",
            @"consecutive_failures": @(failures),
            @"next_attempt_at_ms": @(nextAttempt),
        }];
    }];
}

- (void)refreshForTrigger:(NSString *)trigger force:(BOOL)force completion:(SCLicenseLifecycleCompletion)completion
{
    NSObject *identity = nil;
    @synchronized (self) {
        if (force && self.requestInFlight && [self.operationKind isEqualToString:@"refresh"])
            self.refreshForceRequested = YES;
        if (![self beginOperation:@"refresh" completion:completion]) return;
        identity = [NSObject new];
        self.refreshOperationIdentity = identity;
        self.refreshForceRequested = force;
        self.refreshResultClaimed = NO;
    }
    dispatch_async(self.refreshDecisionQueue, ^{
        @try {
            try {
                NSDictionary *status = [self.manager localStatus];
                NSNumber *leaseBefore = status[@"lease_expires_at"];
                if (!leaseBefore) leaseBefore = status[@"expires_at"];
                if (!leaseBefore) leaseBefore = @0;
                NSNumber *licenseExpires = status[@"license_expires_at"];
                if (!licenseExpires) licenseExpires = @0;
                NSString *decision = nil;
                BOOL effectiveForce = NO;
                @synchronized (self) { effectiveForce = self.refreshForceRequested; }
                if (!effectiveForce && ![self automaticRefreshNeededForStatus:status reason:&decision]) {
                    if ([self finishSkippedRefresh:identity decision:decision ?: @"license_refresh_not_needed" trigger:trigger]) return;
                    effectiveForce = YES;
                }
                if (!effectiveForce && ![self backoffAllowsAttempt:&decision]) {
                    if ([self finishSkippedRefresh:identity decision:decision ?: @"license_refresh_backoff_active" trigger:trigger]) return;
                    effectiveForce = YES;
                }
                @synchronized (self) { effectiveForce = effectiveForce || self.refreshForceRequested; }
                [self updateDiagnostics:@{
                    @"request_in_flight": @YES,
                    @"operation": @"refresh",
                    @"last_attempt_at_ms": @([self nowMilliseconds]),
                    @"last_trigger": trigger ?: @"unknown",
                    @"last_decision": effectiveForce ? @"manual_force_refresh" : (decision ?: @"automatic_refresh"),
                }];
                dispatch_async(dispatch_get_main_queue(), ^{
                    [[NSNotificationCenter defaultCenter] postNotificationName:SCLicenseLifecycleDidChangeNotification object:self];
                });
                [self.manager refreshLeaseWithCompletion:^(BOOL success, NSString *message) {
                    if (![self claimRefreshResult:identity]) return;
                    @try {
                        try {
                            if (success) {
                                NSDictionary *updatedStatus = [self.manager localStatus];
                                NSNumber *leaseAfter = updatedStatus[@"lease_expires_at"];
                                if (!leaseAfter) leaseAfter = updatedStatus[@"expires_at"];
                                if (!leaseAfter) leaseAfter = @0;
                                NSNumber *updatedLicenseExpires = updatedStatus[@"license_expires_at"];
                                if (!updatedLicenseExpires) updatedLicenseExpires = licenseExpires;
                                NSTimeInterval extendedSeconds = [leaseAfter doubleValue] - [leaseBefore doubleValue];
                                [self performDiagnosticsBatch:^{
                                    [self updateDiagnostics:@{
                                        @"last_success_at_ms": @([self nowMilliseconds]),
                                        @"last_result": @"success",
                                        @"last_error": @"",
                                        @"consecutive_failures": @0,
                                        @"next_attempt_at_ms": @0,
                                        @"last_lease_before_expires_at": leaseBefore,
                                        @"last_lease_after_expires_at": leaseAfter,
                                        @"last_license_expires_at": updatedLicenseExpires,
                                        @"last_refresh_extended_seconds": @(extendedSeconds),
                                    } refreshHistoryEvent:@{
                                        @"at_ms": @([self nowMilliseconds]),
                                        @"trigger": trigger ?: @"unknown",
                                        @"result": @"success",
                                        @"lease_before_expires_at": leaseBefore,
                                        @"lease_after_expires_at": leaseAfter,
                                        @"license_expires_at": updatedLicenseExpires,
                                        @"extended_seconds": @(extendedSeconds),
                                    }];
                                    [self publishLicenseChange:@"refresh"];
                                    [self finishRefresh:identity success:success message:message];
                                }];
                            } else {
                                [self performDiagnosticsBatch:^{
                                    [self recordRefreshFailure:message trigger:trigger historyEvent:@{
                                        @"at_ms": @([self nowMilliseconds]),
                                        @"trigger": trigger ?: @"unknown",
                                        @"result": @"failed",
                                        @"lease_before_expires_at": leaseBefore,
                                        @"lease_after_expires_at": leaseBefore,
                                        @"license_expires_at": licenseExpires,
                                        @"extended_seconds": @0,
                                        @"error": message ?: @"license_refresh_failed",
                                    }];
                                    [self finishRefresh:identity success:success message:message];
                                }];
                            }
                        } catch (...) {
                            [self failRefreshException:identity ownsResult:YES];
                        }
                    } @catch (NSException *exception) {
                        (void)exception;
                        [self failRefreshException:identity ownsResult:YES];
                    }
                }];
            } catch (...) {
                [self failRefreshException:identity ownsResult:NO];
            }
        } @catch (NSException *exception) {
            (void)exception;
            [self failRefreshException:identity ownsResult:NO];
        }
    });
}

- (void)handleApplicationLaunch
{
    [self refreshLicenseUISnapshotAsyncForReason:@"app_launch"];
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), ^{
        [self updateDiagnostics:@{
            @"last_launch_at_ms": @([self nowMilliseconds]),
            @"lifecycle_policy": @"refresh_valid_under_6h_or_offline_grace_never_past_license_expiry",
            @"refresh_window_seconds": @(kTLinkLicenseRefreshWindow),
        }];
        [self refreshForTrigger:@"app_launch" force:NO completion:nil];
    });
}

- (void)handleApplicationDidBecomeActive
{
    [self refreshLicenseUISnapshotAsyncForReason:@"app_foreground"];
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), ^{
        [self updateDiagnostics:@{@"last_foreground_at_ms": @([self nowMilliseconds])}];
        [self refreshForTrigger:@"app_foreground" force:NO completion:nil];
    });
}

// BEGIN background refresh subscription API.
- (void)retireRefreshSubscriber:(NSUUID *)identifier
{
    @synchronized (self) {
        id callback = self.refreshSubscriberCallbacks[identifier];
        if (!callback) return;
        [self.pendingRefreshCompletions removeObjectIdenticalTo:callback];
        [self.refreshSubscriberCallbacks removeObjectForKey:identifier];
    }
}

- (id<SCLicenseRefreshSubscription>)subscribeToBackgroundRefreshWithCompletion:(SCLicenseLifecycleCompletion)completion
{
    NSUUID *identifier = [NSUUID UUID];
    __weak SCLicenseLifecycleCoordinator *weakSelf = self;
    SCBackgroundRefreshSubscription *subscription = [[SCBackgroundRefreshSubscription alloc]
        initWithCompletion:completion retirement:^{
            SCLicenseLifecycleCoordinator *coordinator = weakSelf;
            if (!coordinator) return;
            // Cancellation drops caller captures immediately, without waiting for the diagnostics monitor.
            dispatch_async(coordinator.refreshSubscriberQueue, ^{ [coordinator retireRefreshSubscriber:identifier]; });
        }];
    if (!subscription) return nil;
    SCLicenseLifecycleCompletion callback = [^(BOOL success, NSString *message) {
        [subscription deliverSuccess:success message:message];
    } copy];
    @synchronized (self) { self.refreshSubscriberCallbacks[identifier] = callback; }
    @try {
        try {
            [self performBackgroundRefreshWithCompletion:callback];
        } catch (...) {
            [subscription cancel];
            throw;
        }
    } @catch (NSException *exception) {
        [subscription cancel];
        @throw exception;
    }
    return subscription;
}
// END background refresh subscription API.

- (void)performBackgroundRefreshWithCompletion:(SCLicenseLifecycleCompletion)completion
{
    [self updateDiagnostics:@{@"last_background_trigger_at_ms": @([self nowMilliseconds])}];
    [self refreshForTrigger:@"bg_task" force:NO completion:completion];
}

- (void)activateLicenseKey:(NSString *)licenseKey completion:(SCLicenseLifecycleCompletion)completion
{
    [self activateLicenseKey:licenseKey intent:@"device_transfer" completion:completion];
}

- (void)activateLicenseKey:(NSString *)licenseKey
                    intent:(NSString *)intent
                completion:(SCLicenseLifecycleCompletion)completion
{
    if (![self beginOperation:@"activate" completion:nil]) {
        [self deliverCompletion:completion success:NO message:@"license_request_in_progress"];
        return;
    }
    [self.manager activateLicenseKey:licenseKey intent:intent completion:^(BOOL success, NSString *message) {
        [self performDiagnosticsBatch:^{
            [self updateDiagnostics:@{
                @"last_activation_at_ms": @([self nowMilliseconds]),
                @"last_activation_result": success ? @"success" : @"failed",
                @"last_activation_error": success ? @"" : (message ?: @"license_activation_failed"),
            }];
            if (success) [self publishLicenseChange:@"activation"];
            [self finishOperation:@"activate" success:success message:message completion:completion];
        }];
    }];
}

- (void)refreshManuallyWithCompletion:(SCLicenseLifecycleCompletion)completion
{
    [self refreshForTrigger:@"manual" force:YES completion:completion];
}

- (void)deactivateWithCompletion:(SCLicenseLifecycleCompletion)completion
{
    if (![self beginOperation:@"deactivate" completion:nil]) {
        [self deliverCompletion:completion success:NO message:@"license_request_in_progress"];
        return;
    }
    [self.manager deactivateLeaseWithCompletion:^(BOOL success, NSString *message) {
        [self performDiagnosticsBatch:^{
            [self updateDiagnostics:@{
                @"last_deactivation_at_ms": @([self nowMilliseconds]),
                @"last_deactivation_result": success ? @"success" : @"failed",
                @"last_deactivation_error": success ? @"" : (message ?: @"license_deactivation_failed"),
            }];
            if (success) [self publishLicenseChange:@"deactivation"];
            [self finishOperation:@"deactivate" success:success message:message completion:completion];
        }];
    }];
}

- (BOOL)removeLocalLease:(NSError **)error
{
    @synchronized (self) {
        if (self.requestInFlight) {
            if (error) {
                *error = [NSError errorWithDomain:@"TLinkLicense"
                                              code:70
                                          userInfo:@{NSLocalizedDescriptionKey: @"license_request_in_progress"}];
            }
            return NO;
        }
    }
    BOOL removed = [self.manager removeLocalLease:error];
    if (removed) [self publishLicenseChange:@"remove_local_lease"];
    return removed;
}

- (BOOL)repairDevicePublicKey:(NSError **)error
{
    @synchronized (self) {
        if (self.requestInFlight) {
            if (error) {
                *error = [NSError errorWithDomain:@"TLinkLicense"
                                             code:409
                                         userInfo:@{NSLocalizedDescriptionKey: @"license_request_in_progress"}];
            }
            return NO;
        }
    }
    BOOL repaired = [self.manager repairDevicePublicKey:error];
    if (repaired) [self publishLicenseChange:@"repair_device_public_key"];
    return repaired;
}

@end
