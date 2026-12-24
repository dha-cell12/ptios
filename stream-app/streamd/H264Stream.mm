// H264Stream.xm
#include "H264Stream.h"
#include "StreamCaptureSource.h"
#import "../../shared/TLinkLicenseVerifier.h"
#import "../../shared/TLinkAdaptiveStreaming.h"

#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import <VideoToolbox/VideoToolbox.h>
#import <CoreVideo/CoreVideo.h>
#import <CoreMedia/CoreMedia.h>

#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <unistd.h>
#include <errno.h>
#include <atomic>
#include <string.h>
#include <stdlib.h>
#include <os/lock.h>
#include "../../shared/TLinkH264Socket.h"
#include <stdarg.h>
static void ZXH264Log(const char *fmt, ...)
{
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    NSLog(@"[streamd][h264] %s", buf);
    printf("[streamd][h264] %s\n", buf);
    fflush(stdout);
}

typedef struct {
    int port;
    int width;
    int height;
    int targetFPS;
    int minFPS;
    int keyframeIntervalSeconds;
    int averageBitrate;
    bool rawAnnexB;
} ZXH264Profile;

static NSDictionary *zx_rtcControlStatus(void);

static NSString *zx_profileName(const ZXH264Profile *profile) {
    switch (profile->port) {
        case 7001: return @"fast"; case 7002: return @"eco"; case 7003: return @"raw";
        case 7004: return @"worker"; case 7005: return @"rtc_lan"; case 7006: return @"rtc_wan";
        default: return @"unknown";
    }
}

NSDictionary *TLinkH264AdaptiveStreamingStatus(void) {
    NSMutableDictionary *status = [TLinkAdaptiveStreamingStatus(@"trollstore") mutableCopy];
    status[@"capture_pipeline"] = SCCapturePipelineStatus();
    status[@"rtc_control"] = zx_rtcControlStatus();
    return status;
}

#include "../../shared/TLinkH264Profiles.inc"
// only one viewer
static std::atomic<int> gActiveClientFd{-1};
static std::atomic<uint32_t> gForceKeyframeMask{0};
static std::atomic<uint64_t> gForceKeyframeRequestCount{0};
static std::atomic<uint64_t> gForceKeyframeAppliedCount{0};
static os_unfair_lock gRTCControlLock = OS_UNFAIR_LOCK_INIT;
static int gLastForceKeyframePort = 0;
static NSString *gLastForceKeyframeSource = @"none";
static uint64_t gLastForceKeyframeAtMs = 0;

static uint32_t zx_portMask(int port) {
    if (port < 7001 || port > 7006) return 0;
    return (uint32_t)1u << (uint32_t)(port - 7001);
}

static void zx_requestKeyframe(int port, NSString *source) {
    uint32_t mask = zx_portMask(port);
    if (mask == 0) return;
    std::atomic_fetch_or(&gForceKeyframeMask, mask);
    std::atomic_fetch_add(&gForceKeyframeRequestCount, 1);
    os_unfair_lock_lock(&gRTCControlLock);
    gLastForceKeyframePort = port;
    gLastForceKeyframeSource = [source.length > 0 ? source : @"unknown" copy];
    gLastForceKeyframeAtMs = (uint64_t)(NSDate.date.timeIntervalSince1970 * 1000.0);
    os_unfair_lock_unlock(&gRTCControlLock);
}

static NSDictionary *zx_rtcControlStatus(void) {
    os_unfair_lock_lock(&gRTCControlLock);
    NSDictionary *status = @{
        @"schema": @"stream_control_v2",
        @"force_keyframe_requests": @(std::atomic_load(&gForceKeyframeRequestCount)),
        @"force_keyframe_applied": @(std::atomic_load(&gForceKeyframeAppliedCount)),
        @"pending_port_mask": @(std::atomic_load(&gForceKeyframeMask)),
        @"last_force_keyframe_port": @(gLastForceKeyframePort),
        @"last_force_keyframe_source": gLastForceKeyframeSource ?: @"none",
        @"last_force_keyframe_at_ms": @(gLastForceKeyframeAtMs),
    };
    os_unfair_lock_unlock(&gRTCControlLock);
    return status;
}

NSDictionary *TLinkH264HandleStreamControl(NSString *base64Body, NSString **error) {
    if (base64Body.length == 0 || base64Body.length > 32768) {
        if (error) *error = @"stream_control_invalid";
        return @{};
    }
    NSData *data = [[NSData alloc] initWithBase64EncodedString:base64Body options:0];
    NSDictionary *input = data.length <= 16384
        ? [NSJSONSerialization JSONObjectWithData:data options:0 error:nil]
        : nil;
    if (![input isKindOfClass:[NSDictionary class]] ||
        ![input[@"schema"] isEqualToString:@"stream_control_v2"]) {
        if (error) *error = @"stream_control_schema_invalid";
        return @{};
    }
    NSString *action = [input[@"action"] isKindOfClass:[NSString class]]
        ? [input[@"action"] lowercaseString]
        : @"";
    if ([action isEqualToString:@"force_keyframe"]) {
        NSInteger port = [input[@"port"] integerValue];
        if (port < 7001 || port > 7006) {
            if (error) *error = @"stream_control_port_invalid";
            return @{};
        }
        NSString *source = [input[@"source"] isKindOfClass:[NSString class]]
            ? input[@"source"]
            : @"rtc_bridge";
        zx_requestKeyframe((int)port, [source substringToIndex:MIN(source.length, 64)]);
    } else if ([action isEqualToString:@"set_capture_mode"]) {
        NSString *mode = [input[@"mode"] isKindOfClass:[NSString class]] ? input[@"mode"] : @"";
        if (!SCSetCapturePipelineMode(mode, [input[@"reset_metrics"] boolValue])) {
            if (error) *error = @"stream_capture_mode_invalid";
            return @{};
        }
    } else if (![action isEqualToString:@"status"]) {
        if (error) *error = @"stream_control_action_invalid";
        return @{};
    }

    return @{
        @"schema": @"stream_control_v2",
        @"state": @"ok",
        @"action": action,
        @"capture_pipeline": SCCapturePipelineStatus(),
        @"rtc_control": zx_rtcControlStatus(),
    };
}

#pragma mark - Utils

#include "../../shared/TLinkH264FramePipeline.inc"
static VTCompressionSessionRef createEncoder(const ZXH264Profile *profile) {
    VTCompressionSessionRef s = NULL;
    NSDictionary *sourceAttributes = @{
        (__bridge NSString *)kCVPixelBufferPixelFormatTypeKey: @(kCVPixelFormatType_32BGRA),
        (__bridge NSString *)kCVPixelBufferWidthKey: @(profile->width),
        (__bridge NSString *)kCVPixelBufferHeightKey: @(profile->height),
        (__bridge NSString *)kCVPixelBufferIOSurfacePropertiesKey: @{},
        (__bridge NSString *)kCVPixelBufferCGBitmapContextCompatibilityKey: @YES,
    };
    OSStatus st = VTCompressionSessionCreate(kCFAllocatorDefault,
                                             profile->width,
                                             profile->height,
                                             kCMVideoCodecType_H264,
                                             NULL,
                                             (__bridge CFDictionaryRef)sourceAttributes,
                                             NULL,
                                             H264OutputCallback,
                                             NULL,
                                             &s);
    if (st != noErr || !s) return NULL;

#include "../../shared/TLinkH264EncoderProperties.inc"
    return s;
}

static CVPixelBufferRef createEncoderPixelBuffer(VTCompressionSessionRef encoder,
                                                  const ZXH264Profile *profile) {
    CVPixelBufferRef pixelBuffer = NULL;
    CVPixelBufferPoolRef pool = encoder ? VTCompressionSessionGetPixelBufferPool(encoder) : NULL;
    if (pool) {
        CVReturn poolResult = CVPixelBufferPoolCreatePixelBuffer(
            kCFAllocatorDefault, pool, &pixelBuffer);
        if (poolResult == kCVReturnSuccess && pixelBuffer) return pixelBuffer;
        if (pixelBuffer) {
            CVPixelBufferRelease(pixelBuffer);
            pixelBuffer = NULL;
        }
    }

    NSDictionary *attributes = @{
        (__bridge NSString *)kCVPixelBufferIOSurfacePropertiesKey: @{},
        (__bridge NSString *)kCVPixelBufferCGBitmapContextCompatibilityKey: @YES,
    };
    CVReturn result = CVPixelBufferCreate(kCFAllocatorDefault,
                                          profile->width,
                                          profile->height,
                                          kCVPixelFormatType_32BGRA,
                                          (__bridge CFDictionaryRef)attributes,
                                          &pixelBuffer);
    return result == kCVReturnSuccess ? pixelBuffer : NULL;
}

#pragma mark - Stream loop

#include "../../shared/TLinkH264Tables.inc"
// BEGIN H264 client release.
static void zx_releaseStreamClient(int fd) {
    shutdown(fd, SHUT_RDWR);
    close(fd);
    int exp = fd;
    std::atomic_compare_exchange_strong(&gActiveClientFd, &exp, -1);
}
// END H264 client release.

static void streamLoop(int fd, const ZXH264Profile *profile) {
    @autoreleasepool {
        setClientSocketOptions(fd);
        TLinkH264Socket writer(fd);
        TLinkH264Pacer pacer(TLinkH264NowNs());
        uint64_t streamOrigin = TLinkH264NowNs();
        TLinkAdaptiveStreamingSampler *sampler = nil;
        NSString *sessionID = NSUUID.UUID.UUIDString;

        // Declare everything early to avoid goto / jump init problems
        VTCompressionSessionRef enc = NULL;
        CVPixelBufferRef pb = NULL;

        uint8_t patCC = 0, pmtCC = 0, vidCC = 0;
        int64_t frame = 0;
        int currentFPS = profile->targetFPS;
        int desiredFPS = profile->targetFPS;
        int currentBitrate = profile->averageBitrate;
        int desiredBitrate = profile->averageBitrate;
        int currentEncFps = profile->targetFPS;
        double streamSeconds = 0.0;
        double nextLicenseCheck = TLinkH264NowNs() / 1e9 + 5.0;
        NSString *endReason = @"client_closed";
        int encoderRecoveryCount = 0;
        int consecutiveSuccessfulFrames = 0;
        bool forceNextKeyframe = true;

        bool running = true;

        enc = createEncoder(profile);
        if (!enc) { running = false; endReason = @"encoder_create_failed"; }

        if (running) {
            pb = createEncoderPixelBuffer(enc, profile);
            if (!pb) { running = false; endReason = @"pixel_buffer_create_failed"; }
        }

        if (running && !profile->rawAnnexB) {
            // Send PAT/PMT immediately to help ffmpeg detect TS packet size
            writer.begin();
            if (!sendTables(writer, &patCC, &pmtCC)) { running = false; endReason = @"socket_send_failed"; }
        }

        if (running) {
            TLinkAdaptiveStreamingSessionStartedForSession(@"trollstore", profile->port, zx_profileName(profile),
                                                 profile->width, profile->height,
                                                 profile->targetFPS, profile->averageBitrate, sessionID);
        }

        if (running) {
            desiredFPS = MAX(profile->minFPS, zx_maxFpsForThermalState(profile->targetFPS));
            desiredBitrate = zx_maxBitrateForThermalState(profile->averageBitrate);
            sampler = [[TLinkAdaptiveStreamingSampler alloc] initWithFPS:desiredFPS minimumFPS:profile->minFPS bitrate:desiredBitrate decision:^{
                int thermalFPS = MAX(profile->minFPS, zx_maxFpsForThermalState(profile->targetFPS));
                int thermalBitrate = zx_maxBitrateForThermalState(profile->averageBitrate);
                return TLinkAdaptiveStreamingDecisionForSession(@"trollstore", profile->port, profile->targetFPS, profile->minFPS,
                                                     profile->averageBitrate, thermalFPS, thermalBitrate, sessionID);
            }];
            streamOrigin = TLinkH264NowNs(); pacer = TLinkH264Pacer(streamOrigin);
        }

        while (running) {
            @autoreleasepool {
                double now = TLinkH264NowNs() / 1e9;
                if (now >= nextLicenseCheck) {
                    nextLicenseCheck = now + 5.0;
                    NSString *licenseError = nil;
                    if (!TLinkLicenseFeatureAllowed(@"stream", &licenseError)) {
                        ZXH264Log("active client closed by license port=%d error=%s",
                                  profile->port,
                                  [(licenseError ?: @"license_revoked_during_execution") UTF8String]);
                        running = false;
                        endReason = @"license_revoked";
                        break;
                    }
                }

                // Capture reads a numeric snapshot and requests a coalesced refresh;
                // no file lock, JSON parse or thermal query runs on this thread.
                [sampler readTargetFPS:&desiredFPS bitrate:&desiredBitrate];
                if (currentFPS > desiredFPS) currentFPS = desiredFPS;
                if (desiredBitrate != currentBitrate || desiredFPS != currentEncFps) {
                    currentBitrate = desiredBitrate; currentEncFps = desiredFPS;
                    zx_applyEncoderRate(enc, desiredFPS, desiredBitrate);
                }
                const uint64_t frameStartNs = TLinkH264NowNs();
                streamSeconds = (frameStartNs - streamOrigin) / 1e9;
                uint64_t captureStartUs = zx_now_us();
                if (!SCCaptureScreenIntoPixelBuffer(pb)) {
                    // Rebuild cached surfaces and the accelerator once before
                    // ending the stream. The CoreGraphics fallback is already
                    // attempted inside SCCaptureScreenIntoPixelBuffer().
                    SCResetCapturePipeline();
                    if (!SCCaptureScreenIntoPixelBuffer(pb)) {
                        running = false;
                        endReason = @"capture_pipeline_failed";
                        break;
                    }
                    TLinkAdaptiveStreamingRecordRecoveryAsync(
                        @"trollstore", profile->port, @"capture_pipeline_reset", YES);
                }
                uint64_t captureDoneUs = zx_now_us();

                FrameCtx *f = acquireFrameCtx();
                if (!f) {
                    // Drop frame if pool exhausted.
                    // Keep pacing consistent.
                    TLinkH264WaitFrame(pacer, (unsigned)currentFPS);
                    frame++;
                    continue;
                }

                // Force keyframe on first frame
                CFMutableDictionaryRef opts = NULL;
                uint32_t portMask = zx_portMask(profile->port);
                uint32_t requestedMask = std::atomic_fetch_and(&gForceKeyframeMask, ~portMask);
                if ((requestedMask & portMask) != 0) {
                    forceNextKeyframe = true;
                    std::atomic_fetch_add(&gForceKeyframeAppliedCount, 1);
                }
                if (frame == 0 || forceNextKeyframe) {
                    opts = CFDictionaryCreateMutable(kCFAllocatorDefault, 1,
                                                     &kCFTypeDictionaryKeyCallBacks,
                                                     &kCFTypeDictionaryValueCallBacks);
                    if (opts) CFDictionarySetValue(opts, kVTEncodeFrameOptionKey_ForceKeyFrame, kCFBooleanTrue);
                }

                CMTime frameTime = CMTimeMakeWithSeconds(streamSeconds, 90000);
                OSStatus st = VTCompressionSessionEncodeFrame(enc,
                                                             pb,
                                                             frameTime,
                                                             kCMTimeInvalid,
                                                             opts,
                                                             f,
                                                             NULL);

                if (opts) CFRelease(opts);

                if (st != noErr) {
                    consecutiveSuccessfulFrames = 0;
                    releaseFrameCtx(f);
                    if (encoderRecoveryCount < 3) {
                        encoderRecoveryCount++;
                        VTCompressionSessionInvalidate(enc); CFRelease(enc);
                        enc = createEncoder(profile);
                        if (enc) {
                            forceNextKeyframe = true;
                            zx_applyEncoderRate(enc, desiredFPS, desiredBitrate);
                            TLinkAdaptiveStreamingRecordRecoveryAsync(@"trollstore", profile->port, @"encode_submit_failed", YES);
                            TLinkH264WaitFrame(pacer, (unsigned)currentFPS);
                            continue;
                        }
                    }
                    TLinkAdaptiveStreamingRecordRecoveryAsync(@"trollstore", profile->port, @"encode_submit_failed", NO);
                    running = false; endReason = @"encoder_recovery_exhausted"; break;
                }
                forceNextKeyframe = false;

                if (dispatch_semaphore_wait(f->sem, dispatch_time(DISPATCH_TIME_NOW, (int64_t)(1 * NSEC_PER_SEC))) != 0) {
                    consecutiveSuccessfulFrames = 0;
                    bool frameReleased = false;
                    if (encoderRecoveryCount < 3) {
                        encoderRecoveryCount++;
                        VTCompressionSessionInvalidate(enc); CFRelease(enc); enc = NULL;
                        // Invalidation drains encoder callbacks before the frame
                        // context is returned to the shared pool.
                        releaseFrameCtx(f);
                        frameReleased = true;
                        enc = createEncoder(profile);
                        if (enc) {
                            forceNextKeyframe = true;
                            zx_applyEncoderRate(enc, desiredFPS, desiredBitrate);
                            TLinkAdaptiveStreamingRecordRecoveryAsync(@"trollstore", profile->port, @"encode_timeout", YES);
                            TLinkH264WaitFrame(pacer, (unsigned)currentFPS);
                            continue;
                        }
                    }
                    if (enc) { VTCompressionSessionInvalidate(enc); CFRelease(enc); enc = NULL; }
                    if (!frameReleased) releaseFrameCtx(f);
                    TLinkAdaptiveStreamingRecordRecoveryAsync(@"trollstore", profile->port, @"encode_timeout", NO);
                    running = false; endReason = @"encoder_recovery_exhausted"; break;
                }

#include "../../shared/TLinkH264AccessUnit.inc"
                consecutiveSuccessfulFrames++;
                if (consecutiveSuccessfulFrames >= 300 && encoderRecoveryCount != 0) {
                    encoderRecoveryCount = 0;
                    consecutiveSuccessfulFrames = 0;
                    TLinkAdaptiveStreamingRecordRecoveryAsync(
                        @"trollstore", profile->port, @"encoder_recovery_budget_reset", YES);
                }

                frame++;
                // Never exceed desiredFPS (thermal throttle).
                if (currentFPS > desiredFPS) {
                    currentFPS = desiredFPS;
                }

                double budget = 1.0 / (double)currentFPS;
                double elapsed = (TLinkH264NowNs() - frameStartNs) / 1e9;
                if (elapsed > budget * 1.2 && currentFPS > profile->minFPS) {
                    currentFPS--;
                }
                // If we are running cool and below desiredFPS, slowly recover.
                if (elapsed < budget * 0.7 && currentFPS < desiredFPS) {
                    currentFPS++;
                }
                TLinkH264WaitFrame(pacer, (unsigned)currentFPS);
            }
        }

        if (pb) CVPixelBufferRelease(pb);

        if (enc) {
            VTCompressionSessionInvalidate(enc);
            CFRelease(enc);
        }

        [sampler invalidate];
        zx_releaseStreamClient(fd); // Do not hold the viewer slot during state-file persistence.
        TLinkAdaptiveStreamingSessionEndedForSession(@"trollstore", profile->port, endReason, sessionID);
    }
}

#pragma mark - Server

void startH264StreamServer(void) {
    void (^startServer)(const ZXH264Profile *) = ^(const ZXH264Profile *profile) {
        dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
            int s = socket(AF_INET, SOCK_STREAM, 0);
            if (s < 0) { ZXH264Log("socket failed port=%d errno=%d", profile->port, errno); return; }

            int yes = 1;
            setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));

            struct sockaddr_in a;
            memset(&a, 0, sizeof(a));
            a.sin_family = AF_INET;
            a.sin_addr.s_addr = htonl(INADDR_ANY);
            a.sin_port = htons(profile->port);

            if (bind(s, (struct sockaddr *)&a, sizeof(a)) != 0) {
                ZXH264Log("bind failed port=%d errno=%d", profile->port, errno);
                close(s);
                return;
            }
            if (listen(s, 16) != 0) {
                ZXH264Log("listen failed port=%d errno=%d", profile->port, errno);
                close(s);
                return;
            }
            ZXH264Log("listening port=%d size=%dx%d fps=%d raw=%d", profile->port, profile->width, profile->height, profile->targetFPS, profile->rawAnnexB ? 1 : 0);

            while (1) {
                int c = accept(s, NULL, NULL);
                if (c < 0) {
                    const int error = errno;
                    if (error == EINTR || error == ECONNABORTED) continue;
                    if (error == EBADF || error == EINVAL || error == ENOTSOCK) break;
                    std::this_thread::sleep_for(std::chrono::milliseconds(100));
                    continue;
                }

                NSString *licenseError = nil;
                if (!TLinkLicenseFeatureAllowed(@"stream", &licenseError)) {
                    ZXH264Log("client rejected by license port=%d error=%s",
                              profile->port,
                              [(licenseError ?: @"license_required") UTF8String]);
                    shutdown(c, SHUT_RDWR);
                    close(c);
                    continue;
                }

                int exp = -1;
                if (!std::atomic_compare_exchange_strong(&gActiveClientFd, &exp, c)) {
                    shutdown(c, SHUT_RDWR);
                    close(c);
                    continue;
                }

                setClientSocketOptions(c);

                dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
                    ZXH264Log("client accepted port=%d fd=%d", profile->port, c);
                    streamLoop(c, profile);
                });
            }
            close(s);
        });
    };

    startServer(&kH264ProfileFast);
    startServer(&kH264ProfileEco);
    startServer(&kH264ProfileRaw);
    startServer(&kH264ProfileRawWorker);
    startServer(&kH264ProfileRtcLan);
    startServer(&kH264ProfileRtcWan);
}
