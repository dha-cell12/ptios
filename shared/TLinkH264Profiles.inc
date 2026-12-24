// Profiles:
// - Fast: lower latency, higher CPU/heat.
// - Eco: higher latency tolerated, lower CPU/heat.
static const ZXH264Profile kH264ProfileFast = {
    .port = 7001,
    .width = 640,
    .height = 360,
    .targetFPS = 15,
    .minFPS = 8,
    .keyframeIntervalSeconds = 1,
    .averageBitrate = 2000000,
    .rawAnnexB = false,
};

static const ZXH264Profile kH264ProfileEco = {
    .port = 7002,
    .width = 426,
    .height = 240,
    .targetFPS = 12,
    .minFPS = 8,
    .keyframeIntervalSeconds = 3,
    .averageBitrate = 900000,
    .rawAnnexB = false,
};

// Raw Annex-B for browser WebCodecs/WebRTC ingestion. This bypasses MPEG-TS/MSE
// buffering and is the aggressive low-latency path.
static const ZXH264Profile kH264ProfileRaw = {
    .port = 7003,
    .width = 640,
    .height = 360,
    .targetFPS = 30,
    .minFPS = 15,
    .keyframeIntervalSeconds = 0,
    .averageBitrate = 2500000,
    .rawAnnexB = true,
};

static const ZXH264Profile kH264ProfileRawWorker = {
    .port = 7004,
    .width = 480,
    .height = 270,
    .targetFPS = 20,
    .minFPS = 12,
    .keyframeIntervalSeconds = 0,
    .averageBitrate = 1200000,
    .rawAnnexB = true,
};

static const ZXH264Profile kH264ProfileRtcLan = {
    .port = 7005,
    .width = 640,
    .height = 360,
    .targetFPS = 30,
    .minFPS = 15,
    .keyframeIntervalSeconds = 0,
    .averageBitrate = 2500000,
    .rawAnnexB = true,
};

static const ZXH264Profile kH264ProfileRtcWan = {
    .port = 7006,
    .width = 640,
    .height = 360,
    .targetFPS = 30,
    .minFPS = 18,
    .keyframeIntervalSeconds = 0,
    .averageBitrate = 2000000,
    .rawAnnexB = true,
};

static int zx_maxFpsForThermalState(int requested)
{
    // Throttle when device gets hot to avoid sustained overheating.
    // iOS 11+: NSProcessInfo.thermalState
    if (@available(iOS 11.0, *)) {
        NSProcessInfoThermalState st = [[NSProcessInfo processInfo] thermalState];
        // 0: nominal, 1: fair, 2: serious, 3: critical
        if (st >= NSProcessInfoThermalStateSerious) {
            // Keep UI usable but reduce load.
            if (requested > 12) requested = 12;
        }
        if (st >= NSProcessInfoThermalStateCritical) {
            if (requested > 8) requested = 8;
        }
    }
    return requested;
}

static int zx_maxBitrateForThermalState(int requested)
{
    if (@available(iOS 11.0, *)) {
        NSProcessInfoThermalState st = [[NSProcessInfo processInfo] thermalState];
        if (st >= NSProcessInfoThermalStateSerious) {
            requested = requested / 2;
        }
        if (st >= NSProcessInfoThermalStateCritical) {
            requested = requested / 2;
        }
    }
    // Keep a sane floor.
    if (requested < 200000) requested = 200000;
    return requested;
}

static void zx_applyEncoderRate(VTCompressionSessionRef enc, int fps, int bitrate)
{
    if (!enc) return;
    (void)VTSessionSetProperty(enc, kVTCompressionPropertyKey_ExpectedFrameRate,
                               (__bridge CFTypeRef)@(fps));
    (void)VTSessionSetProperty(enc, kVTCompressionPropertyKey_AverageBitRate,
                               (__bridge CFTypeRef)@(bitrate));
}
static const int kPCRIntervalFrames = 10;

// TS PIDs
static const uint16_t kTSPatPid = 0x0000;
static const uint16_t kTSPmtPid = 0x0100;
static const uint16_t kTSVideoPid = 0x0101;
static const uint16_t kTSProgramNumber = 1;

