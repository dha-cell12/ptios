    VTSessionSetProperty(s, kVTCompressionPropertyKey_RealTime, kCFBooleanTrue);
    VTSessionSetProperty(s, kVTCompressionPropertyKey_ProfileLevel, kVTProfileLevel_H264_Baseline_AutoLevel);
    VTSessionSetProperty(s, kVTCompressionPropertyKey_AllowFrameReordering, kCFBooleanFalse);

    int keyframeFrames = profile->targetFPS * profile->keyframeIntervalSeconds;
    double keyframeDuration = (double)profile->keyframeIntervalSeconds;
    if (profile->rawAnnexB && profile->keyframeIntervalSeconds == 0) {
        keyframeFrames = profile->targetFPS / 2;
        if (keyframeFrames < 1) keyframeFrames = 1;
        keyframeDuration = 0.5;
    }
    VTSessionSetProperty(s, kVTCompressionPropertyKey_MaxKeyFrameInterval,
                         (__bridge CFTypeRef)@(keyframeFrames));
    VTSessionSetProperty(s, kVTCompressionPropertyKey_MaxKeyFrameIntervalDuration,
                         (__bridge CFTypeRef)@(keyframeDuration));
    VTSessionSetProperty(s, kVTCompressionPropertyKey_ExpectedFrameRate,
                         (__bridge CFTypeRef)@(profile->targetFPS));
    VTSessionSetProperty(s, kVTCompressionPropertyKey_AverageBitRate,
                         (__bridge CFTypeRef)@(profile->averageBitrate));

    VTCompressionSessionPrepareToEncodeFrames(s);
