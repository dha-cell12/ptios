#import "../pccontrol/TLinkTaskContext.h"
#include "../pccontrol/TLinkScreenGeometryRoot.inc"
static void rootGeometryCases(){
    clearCaptureFixtureFrames();captureClockOverride=0;
    TLinkNativeFrameCaptureRequest request;request.bgra=true;request.ttlMs=5000;
    request.sessionId="geometry-owner";request.runId="1";request.runtime="js";
    uint32_t identifier=0;TLinkNativeFrameCaptureValue value;NSError *error=nil;
    assert(captureStoredFrame(request,identifier,value,&error)&&identifier&&!error);
    auto held=zx_snapshotFrame(identifier);assert(held&&held->geometry.captured&&held->geometry.pixels.width==8);
    auto context=[TLinkTaskExecutionContext new];context.ownerSessionId=@"geometry-owner";context.ownerRunId=@"1";context.ownerRuntime=@"js";
    NSDictionary *options=@{@"frameId":@(identifier),@"convert":@{@"from":@"normalized",@"to":@"capture_pixels",@"point":@[@0.5,@0.5]}};
    NSString *body=TLinkGeometryBody(options),*encoded=TLinkRootScreenGeometry(body,context,&error);assert(encoded&&!error);
    NSDictionary *result=TLinkGeometryDecodeResult(@{@"ok":@YES,@"raw":[@"0;;" stringByAppendingString:encoded]});
    assert([result[@"geometry"][@"converted"][0] intValue]==4&&[result[@"geometry"][@"converted"][1] intValue]==4);
    assert([result[@"geometry"][@"orientation"] isEqual:@"unknown"]&&![result[@"geometry"][@"verified"] boolValue]);
    error=nil;assert(!TLinkRootScreenGeometry(body,nil,&error)&&[error.localizedDescription containsString:@"frame_owner_mismatch"]);
    context.ownerRunId=@"2";error=nil;assert(!TLinkRootScreenGeometry(body,context,&error));context.ownerRunId=@"1";
    {auto cancellation=std::make_shared<TLinkNativeCancellation>();cancellation->cancel();
        TLinkNativeBudgetScope scope(std::make_shared<TLinkNativeBudget>(cancellation,0,16384));error=nil;
        assert(!TLinkRootScreenGeometry(body,context,&error)&&[error.localizedDescription containsString:@"geometry_cancelled"]);}
    {TLinkNativeBudgetScope scope(std::make_shared<TLinkNativeBudget>(nullptr,0,32));error=nil;
        assert(!TLinkRootScreenGeometry(body,context,&error)&&[error.localizedDescription containsString:@"geometry_response_too_large"]);}
    // New maxAge=0 disables only the extra age constraint, never the TTL.
    captureClockOverride=held->createdAtMs+1500;error=nil;assert(TLinkRootScreenGeometry(body,context,&error));
    NSDictionary *aged=@{@"frameId":@(identifier),@"maxAgeMs":@1000};error=nil;
    assert(!TLinkRootScreenGeometry(TLinkGeometryBody(aged),context,&error)&&[error.localizedDescription containsString:@"frame_too_old"]);
    captureClockOverride=held->createdAtMs-1;error=nil;assert(!TLinkRootScreenGeometry(body,context,&error));
    captureClockOverride=held->expiresAtMs;error=nil;assert(!TLinkRootScreenGeometry(body,context,&error));
    assert(held->geometry.pixels.width==8);held.reset();captureClockOverride=0;clearCaptureFixtureFrames();
    puts("G1 Rootfull adapter passed: current capture snapshot, exact owner/run, stored-pixel conversion, parent cancellation/output, max-age/TTL/clock rollback; legacy capture goldens retained.");
}
