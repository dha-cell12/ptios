// H264Stream.xm
#include "H264Stream.h"
#include "Screen.h"
#import "../shared/TLinkRootfullLicensePolicy.h"
#import "../shared/TLinkAdaptiveStreaming.h"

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
#include "../shared/TLinkH264Socket.h"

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

static NSString *zx_profileName(const ZXH264Profile *profile) {
    switch (profile->port) {
        case 7001: return @"fast";
        case 7002: return @"eco";
        case 7003: return @"raw";
        case 7004: return @"worker";
        case 7005: return @"rtc_lan";
        case 7006: return @"rtc_wan";
        default: return @"unknown";
    }
}

NSDictionary *TLinkH264AdaptiveStreamingStatus(void) {
    return TLinkAdaptiveStreamingStatus(@"rootfull");
}

#include "../shared/TLinkH264Profiles.inc"
// only one viewer
static std::atomic<int> gActiveClientFd{-1};
static std::atomic<uint64_t> gLicenseDeniedAcceptCount{0};
static std::atomic<uint64_t> gLicenseRevokedClientCount{0};

uint64_t TLinkH264LicenseDeniedAcceptCount(void) {
    return std::atomic_load(&gLicenseDeniedAcceptCount);
}

uint64_t TLinkH264LicenseRevokedClientCount(void) {
    return std::atomic_load(&gLicenseRevokedClientCount);
}

int TLinkH264LicenseHeartbeatActive(void) {
    return std::atomic_load(&gActiveClientFd) >= 0 ? 1 : 0;
}

#pragma mark - Utils

#include "../shared/TLinkH264FramePipeline.inc"
static VTCompressionSessionRef createEncoder(const ZXH264Profile *profile) {
    VTCompressionSessionRef s = NULL;
    OSStatus st = VTCompressionSessionCreate(kCFAllocatorDefault,
                                             profile->width,
                                             profile->height,
                                             kCMVideoCodecType_H264,
                                             NULL,
                                             NULL,
                                             NULL,
                                             H264OutputCallback,
                                             NULL,
                                             &s);
    if (st != noErr || !s) return NULL;

#include "../shared/TLinkH264EncoderProperties.inc"
    return s;
}

#pragma mark - Stream loop

#include "../shared/TLinkH264Tables.inc"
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
        CGColorSpaceRef cs = NULL;
        CGContextRef cg = NULL;

        uint8_t patCC = 0, pmtCC = 0, vidCC = 0;
        int64_t frame = 0;
        int currentFPS = profile->targetFPS;
        int desiredFPS = profile->targetFPS;
        int currentBitrate = profile->averageBitrate;
        int desiredBitrate = profile->averageBitrate;
        int currentEncFps = profile->targetFPS;
        double streamSeconds = 0.0;
        double nextLicenseCheck = 0;
        NSString *endReason = @"client_closed";
        int encoderRecoveryCount = 0;
        bool forceNextKeyframe = true;

        bool running = true;

        enc = createEncoder(profile);
        if (!enc) { running = false; endReason = @"encoder_create_failed"; }

        if (running) {
             CVReturn cr = CVPixelBufferCreate(kCFAllocatorDefault,
                                               profile->width,
                                               profile->height,
                                               kCVPixelFormatType_32BGRA,
                                               NULL,
                                               &pb);
            if (cr != kCVReturnSuccess || !pb) running = false;
        }

        if (running) {
            cs = CGColorSpaceCreateDeviceRGB();
            if (!cs) running = false;
        }

        if (running && !profile->rawAnnexB) {
            // Send PAT/PMT immediately to help ffmpeg detect TS packet size
            writer.begin();
            if (!sendTables(writer, &patCC, &pmtCC)) { running = false; endReason = @"socket_send_failed"; }
        }

        if (running) {
            TLinkAdaptiveStreamingSessionStartedForSession(@"rootfull", profile->port, zx_profileName(profile),
                                                 profile->width, profile->height,
                                                 profile->targetFPS, profile->averageBitrate, sessionID);
        }

        if (running) {
            desiredFPS = MAX(profile->minFPS, zx_maxFpsForThermalState(profile->targetFPS));
            desiredBitrate = zx_maxBitrateForThermalState(profile->averageBitrate);
            sampler = [[TLinkAdaptiveStreamingSampler alloc] initWithFPS:desiredFPS minimumFPS:profile->minFPS bitrate:desiredBitrate decision:^{
                int thermalFPS = MAX(profile->minFPS, zx_maxFpsForThermalState(profile->targetFPS));
                int thermalBitrate = zx_maxBitrateForThermalState(profile->averageBitrate);
                return TLinkAdaptiveStreamingDecisionForSession(@"rootfull", profile->port, profile->targetFPS, profile->minFPS,
                                                     profile->averageBitrate, thermalFPS, thermalBitrate, sessionID);
            }];
            streamOrigin = TLinkH264NowNs(); pacer = TLinkH264Pacer(streamOrigin);
        }

        while (running) {
            @autoreleasepool {
                double now = TLinkH264NowNs() / 1e9;
                if (now >= nextLicenseCheck) {
                    NSString *licenseDenial = nil;
                    if (!TLinkRootfullLicenseComponentAllowed(@"stream",
                                                              @"h264_session",
                                                              &licenseDenial)) {
                        std::atomic_fetch_add(&gLicenseRevokedClientCount, 1);
                        NSLog(@"com.tlinkauto.h264: active client closed by license port=%d denial=%@",
                              profile->port,
                              licenseDenial ?: @"license_required");
                        running = false;
                        endReason = @"license_revoked";
                        break;
                    }
                    nextLicenseCheck = now + 5.0;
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
                CGImageRef img = [Screen createScreenShotCGImageRef];
                if (!img) { running = false; endReason = @"capture_failed"; break; }

                CVPixelBufferLockBaseAddress(pb, 0);

                if (!cg) {
                    cg = CGBitmapContextCreate(CVPixelBufferGetBaseAddress(pb),
                                               profile->width,
                                               profile->height,
                                               8,
                                               CVPixelBufferGetBytesPerRow(pb),
                                               cs,
                                               kCGBitmapByteOrder32Little | kCGImageAlphaPremultipliedFirst);
                }

                if (cg) {
                    CGContextDrawImage(cg, CGRectMake(0, 0, profile->width, profile->height), img);
                }

                CVPixelBufferUnlockBaseAddress(pb, 0);
                CGImageRelease(img);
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
                    releaseFrameCtx(f);
                    if (encoderRecoveryCount < 3) {
                        encoderRecoveryCount++;
                        VTCompressionSessionInvalidate(enc); CFRelease(enc);
                        enc = createEncoder(profile);
                        if (enc) {
                            forceNextKeyframe = true;
                            zx_applyEncoderRate(enc, desiredFPS, desiredBitrate);
                            TLinkAdaptiveStreamingRecordRecoveryAsync(@"rootfull", profile->port, @"encode_submit_failed", YES);
                            TLinkH264WaitFrame(pacer, (unsigned)currentFPS);
                            continue;
                        }
                    }
                    TLinkAdaptiveStreamingRecordRecoveryAsync(@"rootfull", profile->port, @"encode_submit_failed", NO);
                    running = false; endReason = @"encoder_recovery_exhausted"; break;
                }
                forceNextKeyframe = false;

                if (dispatch_semaphore_wait(f->sem, dispatch_time(DISPATCH_TIME_NOW, (int64_t)(1 * NSEC_PER_SEC))) != 0) {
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
                            TLinkAdaptiveStreamingRecordRecoveryAsync(@"rootfull", profile->port, @"encode_timeout", YES);
                            TLinkH264WaitFrame(pacer, (unsigned)currentFPS);
                            continue;
                        }
                    }
                    if (enc) { VTCompressionSessionInvalidate(enc); CFRelease(enc); enc = NULL; }
                    if (!frameReleased) releaseFrameCtx(f);
                    TLinkAdaptiveStreamingRecordRecoveryAsync(@"rootfull", profile->port, @"encode_timeout", NO);
                    running = false; endReason = @"encoder_recovery_exhausted"; break;
                }

#include "../shared/TLinkH264AccessUnit.inc"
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

        if (cg) CGContextRelease(cg);
        if (cs) CGColorSpaceRelease(cs);
        if (pb) CVPixelBufferRelease(pb);

        if (enc) {
            VTCompressionSessionInvalidate(enc);
            CFRelease(enc);
        }

        [sampler invalidate];
        zx_releaseStreamClient(fd); // Do not hold the viewer slot during state-file persistence.
        TLinkAdaptiveStreamingSessionEndedForSession(@"rootfull", profile->port, endReason, sessionID);
    }
}

#pragma mark - Server

void startH264StreamServer(void) {
    void (^startServer)(const ZXH264Profile *) = ^(const ZXH264Profile *profile) {
        dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
            int s = socket(AF_INET, SOCK_STREAM, 0);
            if (s < 0) return;

            int yes = 1;
            setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));

            struct sockaddr_in a;
            memset(&a, 0, sizeof(a));
            a.sin_family = AF_INET;
            a.sin_addr.s_addr = htonl(INADDR_ANY);
            a.sin_port = htons(profile->port);

            if (bind(s, (struct sockaddr *)&a, sizeof(a)) != 0) {
                close(s);
                return;
            }
            if (listen(s, 16) != 0) {
                close(s);
                return;
            }

            while (1) {
                int c = accept(s, NULL, NULL);
                if (c < 0) {
                    const int error = errno;
                    if (error == EINTR || error == ECONNABORTED) continue;
                    if (error == EBADF || error == EINVAL || error == ENOTSOCK) break;
                    std::this_thread::sleep_for(std::chrono::milliseconds(100));
                    continue;
                }

                NSString *licenseDenial = nil;
                if (!TLinkRootfullLicenseComponentAllowed(@"stream",
                                                          @"h264_accept",
                                                          &licenseDenial)) {
                    std::atomic_fetch_add(&gLicenseDeniedAcceptCount, 1);
                    NSLog(@"com.tlinkauto.h264: client rejected by license port=%d denial=%@",
                          profile->port,
                          licenseDenial ?: @"license_required");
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
