#import "StreamSupervisor.h"
#include "../../shared/TLinkVPNHelperChild.h"
#include "../../shared/TLinkSupervisorHelper.h"
#include "../../shared/TLinkSupervisorTaskIO.h"
#include "../../shared/TLinkSupervisorWatch.h"
#include "../../shared/TLinkSupervisorEnsureAdmission.h"
#include "../../shared/TLinkManagedServiceDiagnosticsNative.h"
#import <spawn.h>
#import <signal.h>
#import <sys/wait.h>
#import <unistd.h>
#import <errno.h>
#import <sys/sysctl.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

extern char **environ;

extern "C" {
int posix_spawnattr_set_persona_np(posix_spawnattr_t *attr, uid_t persona_id, uint32_t flags);
int posix_spawnattr_set_persona_uid_np(posix_spawnattr_t *attr, uid_t uid);
int posix_spawnattr_set_persona_gid_np(posix_spawnattr_t *attr, uid_t gid);
}

#ifndef POSIX_SPAWN_PERSONA_FLAGS_OVERRIDE
#define POSIX_SPAWN_PERSONA_FLAGS_OVERRIDE 1
#endif

#ifndef PROC_PIDPATHINFO_MAXSIZE
#define PROC_PIDPATHINFO_MAXSIZE 4096
#endif

extern "C" int proc_pidpath(int pid, void *buffer, uint32_t buffersize);

// ---------------------------------------------------------------------------
// SCStreamSupervisor
//
// Minimal spawn + watchdog for the bundled streamd binary. Uses posix_spawn to
// launch streamd --daemon, then waits on the child on a background queue so an
// unexpected exit can trigger a throttled respawn. No root is used.
// ---------------------------------------------------------------------------

static const NSTimeInterval kSCRespawnThrottle = 3.0;
static NSString *const kSCRequiredStreamdServiceMarker = @"serviceVersion=23";
static NSString *const kSCRequiredVPNServiceMarker = @"vpnPhase=5";

@implementation SCStreamSupervisor {
    dispatch_queue_t _queue;
    pid_t _pid;
    BOOL _running;
    uint64_t _lastSpawnContinuous;
    BOOL _requiresReplacement;
    dispatch_source_t _respawnTimer;
    NSObject *_respawnIdentity;
    NSObject *_directChildIdentity;
    std::shared_ptr<TLinkSupervisorEnsureAdmission::State> _ensureAdmission;
    TLinkManagedServiceDiagnostics::Store _serviceDiagnostics;
}

- (instancetype)init
{
    self = [super init];
    if (self) {
        _queue = dispatch_queue_create("com.tlinkauto.streamcontrol.supervisor", DISPATCH_QUEUE_SERIAL);
        _ensureAdmission = std::make_shared<TLinkSupervisorEnsureAdmission::State>();
        _pid = -1;
        _running = NO;
        _requiresReplacement = NO;
        _autoRespawn = YES;
    }
    return self;
}

- (BOOL)running { return _running; }
- (pid_t)childPid { return _pid; }

- (NSDictionary *)localManagedServiceDiagnostics
{
    return SCServiceDiagnosticSnapshot(_serviceDiagnostics);
}

- (NSString *)streamdPath
{
    NSString *dir = [[NSBundle mainBundle] bundlePath];
    return [dir stringByAppendingPathComponent:@"streamd"];
}

- (NSString *)privhelperPath
{
    NSString *dir = [[NSBundle mainBundle] bundlePath];
    return [dir stringByAppendingPathComponent:@"privhelper"];
}

- (void)emitLog:(NSString *)line
{
    dispatch_async(dispatch_get_main_queue(), ^{
        if ([self.delegate respondsToSelector:@selector(supervisorDidLog:)]) {
            [self.delegate supervisorDidLog:line];
        }
    });
}

- (void)emitRunning:(BOOL)running pid:(pid_t)pid
{
    dispatch_async(dispatch_get_main_queue(), ^{
        if ([self.delegate respondsToSelector:@selector(supervisorDidChangeRunning:pid:)]) {
            [self.delegate supervisorDidChangeRunning:running pid:pid];
        }
    });
}

- (void)start
{
    [self ensureService];
}

// BEGIN owned supervisor respawn.
- (void)cancelPendingRespawnLocked
{
    dispatch_source_t timer = self->_respawnTimer;
    self->_respawnTimer = nullptr;
    self->_respawnIdentity = nil;
    if (timer) {
        dispatch_source_set_event_handler(timer, ^{});
        dispatch_source_cancel(timer);
    }
}

- (void)scheduleRespawnLockedWithDelay:(NSTimeInterval)delay
{
    [self cancelPendingRespawnLocked];
    NSObject *identity = [NSObject new];
    if (!identity) {
        self->_serviceDiagnostics.failure(TLinkManagedServiceDiagnostics::Cause::RespawnUnavailable,SCServiceDiagnosticNow());
        [self emitLog:@"supervisor: respawn token unavailable; explicit ensure required"];
        return;
    }
    dispatch_source_t timer = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, self->_queue);
    if (!timer) {
        self->_serviceDiagnostics.failure(TLinkManagedServiceDiagnostics::Cause::RespawnUnavailable,SCServiceDiagnosticNow());
        [self emitLog:@"supervisor: respawn timer unavailable; explicit ensure required"];
        return;
    }
    dispatch_resume(timer); // Resumed but unarmed until ownership and handler are installed.
    self->_respawnTimer = timer;
    self->_respawnIdentity = identity;
    @try {
        try {
            dispatch_source_set_event_handler(timer, ^{
                if (self->_respawnIdentity != identity) return;
                [self cancelPendingRespawnLocked];
                if (self->_autoRespawn && !self->_running) {
                    [self spawnLocked];
                }
            });
            dispatch_source_set_timer(timer, dispatch_time(DISPATCH_TIME_NOW, (int64_t)(delay * NSEC_PER_SEC)), DISPATCH_TIME_FOREVER, 0);
        } catch (...) {
            [self cancelPendingRespawnLocked];
            throw;
        }
    } @catch (NSException *exception) {
        (void)exception;
        [self cancelPendingRespawnLocked];
        @throw;
    }
}
// END owned supervisor respawn.

- (void)ensureService
{
    [self ensureServiceWithCompletion:nil];
}

- (void)ensureServiceWithCompletion:(void (^)(BOOL running, NSString *detail))completion
{
    [self ensureServiceWithStartPermission:nil completion:completion];
}

- (void)ensureServiceWithStartPermission:(BOOL (^)(void))startPermission
                            completion:(void (^)(BOOL running, NSString *detail))completion
{
    // BEGIN bounded supervisor ensure admission.
    auto ensureLease = std::make_shared<TLinkSupervisorEnsureAdmission::Lease>(_ensureAdmission);
    if (!ensureLease->held()) {
        if (completion) dispatch_async(dispatch_get_main_queue(), ^{ completion(NO, @"supervisor_ensure_queue_full"); });
        else [self emitLog:@"supervisor: ensure queue full; explicit retry required"];
        return;
    }
    // END bounded supervisor ensure admission.
    dispatch_async(_queue, ^{
        TLinkSupervisorEnsureAdmission::Scope admissionScope{ensureLease};
        // BEGIN supervisor ensure start permission.
        if (startPermission) {
            BOOL admitted = NO;
            NSString *refusal = @"supervisor_ensure_cancelled_before_start";
            @try {
                try {
                    admitted = startPermission();
                } catch (...) {
                    refusal = @"supervisor_ensure_admission_exception";
                }
            } @catch (NSException *exception) {
                (void)exception;
                refusal = @"supervisor_ensure_admission_exception";
            }
            if (!admitted) {
                ensureLease->release();
                if (completion) dispatch_async(dispatch_get_main_queue(), ^{ completion(NO, refusal); });
                return;
            }
        }
        // END supervisor ensure start permission.
        if ([self helperBusyLocked:@"ensure"]) {
            ensureLease->release();
            if (completion) dispatch_async(dispatch_get_main_queue(), ^{ completion(NO, @"supervisor_helper_pending"); });
            return;
        }
        self->_serviceDiagnostics.action(TLinkManagedServiceDiagnostics::Action::Ensure,SCServiceDiagnosticNow());
        [self cancelPendingRespawnLocked];
        self->_autoRespawn = YES;
        BOOL running = [self ensureServiceLockedWithReplace:NO reason:@"ensure"];
        if (!running) {
            [self emitLog:@"supervisor: helper ensure failed; falling back to direct app spawn"];
            [self spawnLocked];
            for (int i = 0; i < 8 && !running; i++) {
                usleep(250000);
                running = [self probeTaskServerAndUpdateLocked:@"direct-spawn"];
            }
        }
        if (!running) self->_serviceDiagnostics.failure(TLinkManagedServiceDiagnostics::Cause::EnsureProbeFailed,SCServiceDiagnosticNow());
        if (completion) {
            NSString *detail = [NSString stringWithFormat:@"streamd_probe_%@ pid=%d service_marker=%@ vpn_marker=%@",
                                running ? @"ok" : @"failed",
                                self->_pid,
                                kSCRequiredStreamdServiceMarker,
                                kSCRequiredVPNServiceMarker];
            ensureLease->release();
            dispatch_async(dispatch_get_main_queue(), ^{
                completion(running, detail);
            });
        }
    });
}

- (void)stop
{
    dispatch_async(_queue, ^{
        [self cancelPendingRespawnLocked];
        self->_autoRespawn = NO;
        if ([self helperBusyLocked:@"stop"]) return;
        self->_serviceDiagnostics.action(TLinkManagedServiceDiagnostics::Action::Stop,SCServiceDiagnosticNow());
        self->_directChildIdentity = nil;
        [self requestTaskServerShutdownLocked:@"stop"];
        if (self->_pid > 0) {
            [self emitLog:[NSString stringWithFormat:@"supervisor: terminating pid=%d", self->_pid]];
            kill(self->_pid, SIGTERM);
            usleep(300000);
            self->_running = NO;
            self->_pid = -1;
            [self emitRunning:NO pid:-1];
            [self killStaleStreamdLocked];
            [self runPrivhelperKillStreamdLocked];
        } else {
            [self emitLog:@"supervisor: stop requested; scanning for stale streamd"];
            [self killStaleStreamdLocked];
            [self runPrivhelperKillStreamdLocked];
        }
        // The legacy stop has no final identity-checked observation of exit.
        self->_serviceDiagnostics.unknown(TLinkManagedServiceDiagnostics::Cause::StopUnverified,SCServiceDiagnosticNow());
    });
}

- (void)restart
{
    dispatch_async(_queue, ^{
        if ([self helperBusyLocked:@"restart"]) return;
        self->_serviceDiagnostics.action(TLinkManagedServiceDiagnostics::Action::Restart,SCServiceDiagnosticNow());
        self->_directChildIdentity = nil;
        [self cancelPendingRespawnLocked];
        [self emitLog:@"supervisor: restart requested; replacing service streamd"];
        self->_autoRespawn = NO;
        self->_running = NO;
        self->_pid = -1;
        [self emitRunning:NO pid:-1];
        self->_autoRespawn = YES;
        if ([self ensureServiceLockedWithReplace:YES reason:@"restart"]) {
            return;
        }
        [self emitLog:@"supervisor: helper restart failed; falling back to direct app spawn"];
        [self spawnLocked];
    });
}

- (NSString *)sendLocalTaskLineLocked:(NSString *)line timeout:(int)timeoutSec
{
    const auto baseIO = TLinkHelperIO::posixOps();
    const auto budget = TLinkSupervisorTaskIO::window(baseIO.now(baseIO.context), timeoutSec);
    TLinkVPNBrokerClientIO::BoundedOps bounded(baseIO, budget);
    const auto io = bounded.ops();
    TLinkHelperIO::Socket descriptor(socket(AF_INET, SOCK_STREAM, 0));
    if (descriptor.fd() < 0 || !descriptor.prepare().ok()) return nil;
    NSString *payload = [line hasSuffix:@"\n"] ? line : [line stringByAppendingString:@"\n"];
    const char *bytes = [payload UTF8String];
    if (!bytes) return nil;
    auto connectOps = TLinkVPNBrokerClientIO::posixConnectOps();
    connectOps.begin = [](void *, int fd, int &error) {
        sockaddr_in address{}; address.sin_family = AF_INET; address.sin_port = htons(6000);
        inet_pton(AF_INET, "127.0.0.1", &address.sin_addr);
        const int result = ::connect(fd, reinterpret_cast<sockaddr *>(&address), sizeof(address));
        if (result < 0) error = errno;
        return result;
    };
    auto reply = TLinkSupervisorTaskIO::request(io, connectOps, descriptor.fd(),
        reinterpret_cast<const uint8_t *>(bytes), strlen(bytes), budget);
    descriptor.close();
    if (!reply.ok || !budget.remaining(io.now(io.context))) return nil;
    NSString *result = [[NSString alloc] initWithBytes:reply.bytes.data()
        length:reply.bytes.size() encoding:NSUTF8StringEncoding];
    return budget.remaining(io.now(io.context)) ? result : nil;
}

- (NSDictionary *)streamdHelloStatusLocked
{
    NSString *response = [self sendLocalTaskLineLocked:@"60\n" timeout:2];
    if (![response hasPrefix:@"0;;"]) return nil;
    NSString *payload = [[response substringFromIndex:3] stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
    NSData *jsonData = [[NSData alloc] initWithBase64EncodedString:payload options:0];
    if (jsonData.length == 0) return nil;
    NSDictionary *json = [NSJSONSerialization JSONObjectWithData:jsonData options:0 error:nil];
    return [json isKindOfClass:[NSDictionary class]] ? json : nil;
}

- (pid_t)streamdPidFromHelloStatusLocked
{
    NSDictionary *json = [self streamdHelloStatusLocked];
    return (pid_t)[json[@"pid"] intValue];
}

- (NSString *)streamdLaunchPathFromHelloStatusLocked
{
    NSDictionary *json = [self streamdHelloStatusLocked];
    NSString *path = json[@"launch_executable_path"];
    return [path isKindOfClass:[NSString class]] ? path : @"";
}

- (BOOL)probeTaskServerAndUpdateLocked:(NSString *)reason
{
    NSString *status = [self sendLocalTaskLineLocked:@"97\n" timeout:2];
    if (status.length == 0) {
        self->_serviceDiagnostics.unknown(TLinkManagedServiceDiagnostics::Cause::NoResponse,SCServiceDiagnosticNow());
        [self emitLog:[NSString stringWithFormat:@"supervisor: %@ probe tcp/6000 no response", reason ?: @"service"]];
        self->_running = NO;
        self->_pid = -1;
        self->_requiresReplacement = NO;
        [self emitRunning:NO pid:-1];
        return NO;
    }

    // One probe-local hello keeps PID and fallback path in the same response.
    NSDictionary *hello = [self streamdHelloStatusLocked];
    pid_t pid = (pid_t)[hello[@"pid"] intValue];
    BOOL versionMatches =
        [status containsString:kSCRequiredStreamdServiceMarker] &&
        [status containsString:kSCRequiredVPNServiceMarker];
    BOOL pathMatches = YES;
    bool diagnosticKernelPath=false,diagnosticReportedPath=false;
    NSString *runningPath = @"";
    if (pid > 0) {
        char pathBuffer[PROC_PIDPATHINFO_MAXSIZE] = {0};
        int pathLength = proc_pidpath(pid, pathBuffer, sizeof(pathBuffer));
        if (pathLength > 0) {
            runningPath = [NSString stringWithUTF8String:pathBuffer] ?: @"";
            NSString *expectedPath = [[[self streamdPath] stringByStandardizingPath] stringByResolvingSymlinksInPath];
            NSString *actualPath = [[runningPath stringByStandardizingPath] stringByResolvingSymlinksInPath];
            pathMatches = expectedPath.length > 0 && [actualPath isEqualToString:expectedPath];
            diagnosticKernelPath=runningPath.length>0;
        } else {
            // proc_pidpath can fail across the app/root process boundary. The
            // daemon records argv[0] at startup so we can still distinguish a
            // live binary from one in a removed TrollStore container.
            NSString *reportedPath = hello[@"launch_executable_path"];
            runningPath = [reportedPath isKindOfClass:[NSString class]] ? reportedPath : @"";
            NSString *expectedPath = [[[self streamdPath] stringByStandardizingPath] stringByResolvingSymlinksInPath];
            NSString *actualPath = [[runningPath stringByStandardizingPath] stringByResolvingSymlinksInPath];
            pathMatches = expectedPath.length > 0 && actualPath.length > 0 && [actualPath isEqualToString:expectedPath];
            diagnosticReportedPath=runningPath.length>0;
            if (runningPath.length == 0) runningPath = @"unresolvable";
        }
    }
    SCServiceDiagnosticProbe(self->_serviceDiagnostics,hello,status,pid,versionMatches,pathMatches,diagnosticKernelPath,diagnosticReportedPath,kSCRequiredStreamdServiceMarker,kSCRequiredVPNServiceMarker);
    if (!versionMatches || !pathMatches) {
        self->_running = NO;
        self->_pid = pid > 0 ? pid : -1;
        self->_requiresReplacement = YES;
        [self emitRunning:NO pid:self->_pid];
        [self emitLog:[NSString stringWithFormat:@"supervisor: %@ found stale streamd pid=%d version=%@ path=%@; replacement required",
                       reason ?: @"service",
                       self->_pid,
                       versionMatches ? @"current" : @"outdated",
                       runningPath.length > 0 ? runningPath : @"unknown"]];
        return NO;
    }

    self->_running = YES;
    self->_pid = pid > 0 ? pid : self->_pid;
    self->_requiresReplacement = NO;
    [self emitRunning:YES pid:self->_pid];
    [self emitLog:[NSString stringWithFormat:@"supervisor: %@ probe ok pid=%d -> %@",
                   reason ?: @"service",
                   self->_pid,
                   [status stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]]]];
    return YES;
}

- (BOOL)ensureServiceLockedWithReplace:(BOOL)replaceExisting reason:(NSString *)reason
{
    if (!replaceExisting && [self probeTaskServerAndUpdateLocked:reason ?: @"ensure"]) {
        int auxiliaryExit = [self runPrivhelperEnsureStreamdLocked:NO];
        [self emitLog:[NSString stringWithFormat:@"supervisor: auxiliary service ensure exit=%d", auxiliaryExit]];
        return YES;
    }

    BOOL shouldReplace = replaceExisting || self->_requiresReplacement;
    if (shouldReplace) self->_directChildIdentity = nil;
    if (shouldReplace) self->_serviceDiagnostics.forgetDirect();
    int exitCode = [self runPrivhelperEnsureStreamdLocked:shouldReplace];
    [self emitLog:[NSString stringWithFormat:@"supervisor: privhelper ensure exit=%d replace=%d", exitCode, shouldReplace ? 1 : 0]];

    for (int i = 0; i < 8; i++) {
        if ([self probeTaskServerAndUpdateLocked:reason ?: @"ensure"]) return YES;
        usleep(250000);
    }
    return NO;
}

- (void)requestTaskServerShutdownLocked:(NSString *)reason
{
    NSString *status = [self sendLocalTaskLineLocked:@"97\n" timeout:1];
    if (status.length > 0) {
        [self emitLog:[NSString stringWithFormat:@"supervisor: tcp/6000 before %@ -> %@", reason, [status stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]]]];
    }

    NSString *shutdown = [self sendLocalTaskLineLocked:@"96\n" timeout:1];
    if (shutdown.length > 0) {
        [self emitLog:[NSString stringWithFormat:@"supervisor: task96 shutdown response -> %@", [shutdown stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]]]];
        usleep(400000);
    }
}

// BEGIN supervisor helper fence.
- (BOOL)helperBusyLocked:(NSString *)operation
{
    if (!TLinkSupervisorHelper::busy()) return NO;
    [self emitLog:[NSString stringWithFormat:@"supervisor: helper pending; %@ requires retry", operation]];
    return YES;
}
// END supervisor helper fence.

- (int)runPrivhelperKillStreamdLocked
{
    NSString *path = [self privhelperPath];
    if (![[NSFileManager defaultManager] isExecutableFileAtPath:path]) {
        [self emitLog:[NSString stringWithFormat:@"supervisor: privhelper missing/not executable at %@", path]];
        return -1;
    }

    // BEGIN supervised helper owner.
    auto helperLease = std::make_shared<TLinkSupervisorHelper::Lease>();
    if (!helperLease->held()) {
        [self emitLog:@"supervisor: helper admission busy"];
        return -EBUSY;
    }
    TLinkVPNHelperChild::Owner child(TLinkVPNHelperChild::posixOps(), helperLease);
    if (!child.admitted()) {
        [self emitLog:@"supervisor: shared helper capacity busy"];
        return -EBUSY;
    }
    if (!child.ready()) {
        [self emitLog:@"supervisor: helper monitor unavailable"];
        return -ENOMEM;
    }
    // END supervised helper owner.
    const char *cpath = [path fileSystemRepresentation];
    NSString *except = self->_pid > 0 ? [NSString stringWithFormat:@"%d", self->_pid] : @"-1";
    char *arg0 = strdup(cpath);
    char *arg1 = strdup("--kill-streamd");
    char *arg2 = strdup("--except-pid");
    char *arg3 = strdup([except UTF8String]);
    if (!arg0 || !arg1 || !arg2 || !arg3) {
        free(arg0); free(arg1); free(arg2); free(arg3);
        [self emitLog:@"supervisor: privhelper argv alloc failed"];
        return -2;
    }
    char *const argv[] = { arg0, arg1, arg2, arg3, NULL };

    posix_spawnattr_t attr;
    int attrResult = posix_spawnattr_init(&attr);
    if (attrResult != 0) {
        free(arg0); free(arg1); free(arg2); free(arg3);
        [self emitLog:@"supervisor: helper spawn attributes failed"];
        return attrResult;
    }
    int persona = posix_spawnattr_set_persona_np(&attr, 99, POSIX_SPAWN_PERSONA_FLAGS_OVERRIDE);
    int personaUid = posix_spawnattr_set_persona_uid_np(&attr, 0);
    int personaGid = posix_spawnattr_set_persona_gid_np(&attr, 0);

    pid_t pid = -1;
    int rc = posix_spawn(&pid, cpath, NULL, &attr, argv, environ);
    if (rc == 0) child.adopted(pid);
    posix_spawnattr_destroy(&attr);
    free(arg0); free(arg1); free(arg2); free(arg3);

    if (rc != 0) {
        [self emitLog:[NSString stringWithFormat:@"supervisor: privhelper spawn failed rc=%d persona=%d uid=%d gid=%d", rc, persona, personaUid, personaGid]];
        return rc;
    }

    // BEGIN supervised helper wait.
    const TLinkVPNHelperChild::Result result = child.wait();
    const int status = result.status;
    const pid_t w = result.reason == TLinkVPNHelperChild::Reason::Finished && result.retired ? pid : -1;
    int exitCode = result.reason == TLinkVPNHelperChild::Reason::Timeout ? -ETIMEDOUT :
        (result.reason == TLinkVPNHelperChild::Reason::WaitFailed ? -ECHILD : -1);
    if (result.reason != TLinkVPNHelperChild::Reason::Finished) {
        [self emitLog:[NSString stringWithFormat:@"supervisor: helper wait failed exit=%d errno=%d signal_errno=%d reap_pending=%d",
                       exitCode, result.error, result.signalError, result.retired ? 0 : 1]];
    }
    // END supervised helper wait.
    if (w == pid && WIFEXITED(status)) exitCode = WEXITSTATUS(status);
    [self emitLog:[NSString stringWithFormat:@"supervisor: privhelper pid=%d wait=%d status=%d exit=%d persona=%d uid=%d gid=%d",
                   pid, w, status, exitCode, persona, personaUid, personaGid]];
    return exitCode;
}

- (int)runPrivhelperEnsureStreamdLocked:(BOOL)replaceExisting
{
    NSString *helperPath = [self privhelperPath];
    NSString *streamdPath = [self streamdPath];
    if (![[NSFileManager defaultManager] isExecutableFileAtPath:helperPath]) {
        [self emitLog:[NSString stringWithFormat:@"supervisor: privhelper missing/not executable at %@", helperPath]];
        return -1;
    }
    if (![[NSFileManager defaultManager] isExecutableFileAtPath:streamdPath]) {
        [self emitLog:[NSString stringWithFormat:@"supervisor: streamd missing/not executable at %@", streamdPath]];
        return -2;
    }

    // BEGIN supervised helper owner.
    auto helperLease = std::make_shared<TLinkSupervisorHelper::Lease>();
    if (!helperLease->held()) {
        [self emitLog:@"supervisor: helper admission busy"];
        return -EBUSY;
    }
    TLinkVPNHelperChild::Owner child(TLinkVPNHelperChild::posixOps(), helperLease);
    if (!child.admitted()) {
        [self emitLog:@"supervisor: shared helper capacity busy"];
        return -EBUSY;
    }
    if (!child.ready()) {
        [self emitLog:@"supervisor: helper monitor unavailable"];
        return -ENOMEM;
    }
    // END supervised helper owner.
    const char *cpath = [helperPath fileSystemRepresentation];
    char *arg0 = strdup(cpath);
    char *arg1 = strdup("--ensure-streamd");
    char *arg2 = strdup([streamdPath fileSystemRepresentation]);
    char *arg3 = replaceExisting ? strdup("--replace") : NULL;
    if (!arg0 || !arg1 || !arg2 || (replaceExisting && !arg3)) {
        free(arg0); free(arg1); free(arg2); free(arg3);
        [self emitLog:@"supervisor: privhelper ensure argv alloc failed"];
        return -3;
    }
    char *const argv[] = { arg0, arg1, arg2, arg3, NULL };

    posix_spawnattr_t attr;
    int attrResult = posix_spawnattr_init(&attr);
    if (attrResult != 0) {
        free(arg0); free(arg1); free(arg2); free(arg3);
        [self emitLog:@"supervisor: helper spawn attributes failed"];
        return attrResult;
    }
    int persona = posix_spawnattr_set_persona_np(&attr, 99, POSIX_SPAWN_PERSONA_FLAGS_OVERRIDE);
    int personaUid = posix_spawnattr_set_persona_uid_np(&attr, 0);
    int personaGid = posix_spawnattr_set_persona_gid_np(&attr, 0);

    pid_t pid = -1;
    int rc = posix_spawn(&pid, cpath, NULL, &attr, argv, environ);
    if (rc == 0) child.adopted(pid);
    posix_spawnattr_destroy(&attr);
    free(arg0); free(arg1); free(arg2); free(arg3);

    if (rc != 0) {
        [self emitLog:[NSString stringWithFormat:@"supervisor: privhelper ensure spawn failed rc=%d persona=%d uid=%d gid=%d", rc, persona, personaUid, personaGid]];
        return rc;
    }

    // BEGIN supervised helper wait.
    const TLinkVPNHelperChild::Result result = child.wait();
    const int status = result.status;
    const pid_t w = result.reason == TLinkVPNHelperChild::Reason::Finished && result.retired ? pid : -1;
    int exitCode = result.reason == TLinkVPNHelperChild::Reason::Timeout ? -ETIMEDOUT :
        (result.reason == TLinkVPNHelperChild::Reason::WaitFailed ? -ECHILD : -1);
    if (result.reason != TLinkVPNHelperChild::Reason::Finished) {
        [self emitLog:[NSString stringWithFormat:@"supervisor: helper wait failed exit=%d errno=%d signal_errno=%d reap_pending=%d",
                       exitCode, result.error, result.signalError, result.retired ? 0 : 1]];
    }
    // END supervised helper wait.
    if (w == pid && WIFEXITED(status)) exitCode = WEXITSTATUS(status);
    [self emitLog:[NSString stringWithFormat:@"supervisor: privhelper ensure pid=%d wait=%d status=%d exit=%d persona=%d uid=%d gid=%d",
                   pid, w, status, exitCode, persona, personaUid, personaGid]];
    return exitCode;
}

- (BOOL)preparePortForSpawnLocked
{
    NSString *before = [self sendLocalTaskLineLocked:@"97\n" timeout:1];
    if (before.length > 0) {
        [self emitLog:[NSString stringWithFormat:@"supervisor: tcp/6000 currently responds -> %@", [before stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]]]];
    } else {
        [self emitLog:@"supervisor: tcp/6000 has no responder before spawn"];
    }

    [self requestTaskServerShutdownLocked:@"spawn"];
    [self killStaleStreamdLocked];
    [self runPrivhelperKillStreamdLocked];
    if ([self helperBusyLocked:@"spawn cleanup"]) return NO;
    usleep(300000);

    NSString *after = [self sendLocalTaskLineLocked:@"97\n" timeout:1];
    if (after.length > 0) {
        [self emitLog:[NSString stringWithFormat:@"supervisor: warning tcp/6000 still responds after cleanup -> %@", [after stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]]]];
        return NO;
    } else {
        [self emitLog:@"supervisor: tcp/6000 cleanup complete; no responder"];
        return YES;
    }
}

- (void)killStaleStreamdLocked
{
    pid_t selfPid = getpid();
    int mib[4] = { CTL_KERN, KERN_PROC, KERN_PROC_ALL, 0 };
    size_t len = 0;
    if (sysctl(mib, 4, NULL, &len, NULL, 0) != 0 || len == 0) {
        [self emitLog:[NSString stringWithFormat:@"supervisor: stale streamd scan failed len=%zu errno=%d", len, errno]];
        return;
    }

    struct kinfo_proc *procs = (struct kinfo_proc *)calloc(1, len);
    if (!procs) {
        [self emitLog:@"supervisor: stale streamd scan alloc failed"];
        return;
    }

    if (sysctl(mib, 4, procs, &len, NULL, 0) != 0) {
        [self emitLog:[NSString stringWithFormat:@"supervisor: stale streamd scan sysctl failed errno=%d", errno]];
        free(procs);
        return;
    }

    int count = (int)(len / sizeof(struct kinfo_proc));
    int killed = 0;
    for (int i = 0; i < count; i++) {
        pid_t pid = procs[i].kp_proc.p_pid;
        if (pid <= 1 || pid == selfPid) continue;

        const char *comm = procs[i].kp_proc.p_comm;
        BOOL isStreamd = (comm && strcmp(comm, "streamd") == 0);

        if (!isStreamd) {
            char pathbuf[PROC_PIDPATHINFO_MAXSIZE] = {0};
            int got = proc_pidpath(pid, pathbuf, sizeof(pathbuf));
            if (got > 0) {
                const char *base = strrchr(pathbuf, '/');
                base = base ? base + 1 : pathbuf;
                isStreamd = (strcmp(base, "streamd") == 0);
            }
        }

        if (!isStreamd) continue;

        errno = 0;
        int rc = kill(pid, SIGTERM);
        [self emitLog:[NSString stringWithFormat:@"supervisor: stale streamd pid=%d kill rc=%d errno=%d", pid, rc, errno]];
        if (rc == 0) killed++;
    }
    free(procs);

    if (killed > 0) {
        usleep(500000);
    } else {
        [self emitLog:@"supervisor: no stale streamd process found by sysctl"];
    }
}
- (void)spawnLocked
{
    if ([self helperBusyLocked:@"spawn"]) return;
    self->_serviceDiagnostics.forgetDirect();
    [self cancelPendingRespawnLocked];
    NSString *path = [self streamdPath];
    if (![[NSFileManager defaultManager] fileExistsAtPath:path]) {
        self->_serviceDiagnostics.failure(TLinkManagedServiceDiagnostics::Cause::MissingBinary,SCServiceDiagnosticNow());
        [self emitLog:[NSString stringWithFormat:@"supervisor: streamd not found at %@", path]];
        return;
    }

    if (![self preparePortForSpawnLocked]) {
        self->_serviceDiagnostics.failure(TLinkManagedServiceDiagnostics::Cause::OccupiedPort,SCServiceDiagnosticNow());
        [self emitLog:@"supervisor: refusing to spawn because tcp/6000 is still occupied"];
        self->_running = NO;
        self->_pid = -1;
        [self emitRunning:NO pid:-1];
        return;
    }

    NSObject *childIdentity = [NSObject new];
    if (!childIdentity) {
        self->_serviceDiagnostics.failure(TLinkManagedServiceDiagnostics::Cause::ChildIdentityUnavailable,SCServiceDiagnosticNow());
        [self emitLog:@"supervisor: child identity unavailable; explicit ensure required"];
        return;
    }
    self->_lastSpawnContinuous = TLinkHelperIO::nowMs();

    const char *cpath = [path fileSystemRepresentation];
    char *const argv[] = { (char *)cpath, (char *)"--daemon", NULL };

    pid_t pid = -1;
    int rc = posix_spawn(&pid, cpath, NULL, NULL, argv, environ);
    if (rc != 0) {
        self->_serviceDiagnostics.failure(TLinkManagedServiceDiagnostics::Cause::SpawnFailed,SCServiceDiagnosticNow());
        [self emitLog:[NSString stringWithFormat:@"supervisor: posix_spawn failed rc=%d", rc]];
        return;
    }

    self->_directChildIdentity = childIdentity;
    self->_pid = pid;
    self->_running = YES;
    self->_serviceDiagnostics.directSpawn(pid,SCServiceDiagnosticNow());
    [self emitLog:[NSString stringWithFormat:@"supervisor: spawned streamd pid=%d", pid]];
    [self emitRunning:YES pid:pid];

    // Wait for the child on a concurrent queue so the serial _queue stays free.
    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
        int status = 0;
        pid_t w;
        do {
            w = waitpid(pid, &status, 0);
        } while (w < 0 && errno == EINTR);
        dispatch_async(self->_queue, ^{
            [self retireDirectChildLocked:childIdentity waitResult:w status:status expectedPid:pid];
        });
    });
}

// BEGIN direct child retirement identity.
- (void)retireDirectChildLocked:(NSObject *)identity waitResult:(pid_t)w status:(int)status expectedPid:(pid_t)expectedPid
{
    if (!identity || self->_directChildIdentity != identity) return;
    self->_directChildIdentity = nil;
    [self handleChildExit:w status:status expectedPid:expectedPid];
}
// END direct child retirement identity.

- (void)handleChildExit:(pid_t)w status:(int)status expectedPid:(pid_t)expectedPid
{
    if (self->_pid != expectedPid) {
        // A newer child already replaced this one; ignore stale exit.
        return;
    }

    self->_serviceDiagnostics.directExit(w==expectedPid&&WIFEXITED(status)?TLinkManagedServiceDiagnostics::Cause::ChildExited:
        (w==expectedPid&&WIFSIGNALED(status)?TLinkManagedServiceDiagnostics::Cause::ChildSignalled:TLinkManagedServiceDiagnostics::Cause::WaitFailed),SCServiceDiagnosticNow());
    [self cancelPendingRespawnLocked];
    self->_running = NO;
    self->_pid = -1;
    [self emitRunning:NO pid:-1];

    if (w < 0) {
        [self emitLog:@"supervisor: waitpid failed"];
    } else if (WIFEXITED(status)) {
        [self emitLog:[NSString stringWithFormat:@"supervisor: streamd exited code=%d", WEXITSTATUS(status)]];
    } else if (WIFSIGNALED(status)) {
        [self emitLog:[NSString stringWithFormat:@"supervisor: streamd killed signal=%d", WTERMSIG(status)]];
    }

    if (!self->_autoRespawn) {
        [self emitLog:@"supervisor: respawn disabled; staying stopped"];
        return;
    }

    // Throttle respawn so a crash-loop doesn't spin.
    const uint64_t delayMs = TLinkSupervisorWatch::remainingMs(self->_lastSpawnContinuous,
        TLinkHelperIO::nowMs(), static_cast<uint64_t>(kSCRespawnThrottle * 1000.0));
    NSTimeInterval delay = delayMs / 1000.0;
    [self emitLog:[NSString stringWithFormat:@"supervisor: respawning in %.1fs", delay]];
    self->_serviceDiagnostics.action(TLinkManagedServiceDiagnostics::Action::Respawn,SCServiceDiagnosticNow());
    [self scheduleRespawnLockedWithDelay:delay];
}

@end
