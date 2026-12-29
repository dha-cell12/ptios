#pragma once
#import <Foundation/Foundation.h>
#import <JavaScriptCore/JavaScriptCore.h>
#import "TLinkJSManifest.h"

// Runtime/module/sleep/system.info plus native touch when the process has installed
// its numeric endpoint. Helper touch requires a separately negotiated owner RPC.
// app.running/app.info/app.state/app.list use local licensed observation providers;
// helper app queries remain unsupported.
// system.battery uses a licensed native read-only observer; helper is unsupported.
// system.status reuses partial S1 observations; peer services remain unobserved.
// settings.read reuses S2a paired read-only samples; no setters are exposed.
// screen.size observes native-display pixels; capture/UI mapping is unverified.
// screen.geometry reuses G1 live samples; frame queries/UI transforms are unavailable.
// wait.until is shared ES5 composition; wait.app requires the app.state provider.
// wait.color owns/closes each temporary frame and requires capture/findColor intent.
// wait.image uses a private bounded capture/match/close probe on an existing ImageHandle.
// frame.ocr uses a bounded native Tesseract observation on an existing FrameHandle.
// wait.text uses a private absolute-deadline capture/OCR/literal-match/close probe.
// screen.screenshot creates only a managed bundle storage PNG/JPEG, never a pixel array or album entry.
// storage.readText/readJSON/exists read only the pinned bundle/storage descriptor.
// image.open opens a bounded pinned bundle/assets image; private run-local close.
// feedback.toast queues one bounded, run-owned native UI presentation. Root native only until a trusted TrollStore host exists.
// feedback.alert/dialog return only a closed, owned modal user response; Root native only, no text entry.
FOUNDATION_EXPORT NSDictionary *TLinkJSSDKCapabilities(NSString *platform, NSString *execution);
FOUNDATION_EXPORT BOOL TLinkJSSDKRequested(NSDictionary *manifest);
FOUNDATION_EXPORT BOOL TLinkJSSDKPreflight(NSDictionary *manifest, NSString *platform, NSString *execution, NSError **error);
FOUNDATION_EXPORT BOOL TLinkJSSDKMatchesEntry(TLinkJSManifest *bundle, NSString *scriptPath, NSDictionary *manifest, NSError **error);
FOUNDATION_EXPORT TLinkJSManifest *TLinkJSSDKAdmitBundle(NSString *bundlePath, NSString *scriptPath,
    NSDictionary *manifest, NSString *platform, NSString *execution, NSError **error);
// Helper pins the bundle first and preflights the negotiated provider before user modules.
FOUNDATION_EXPORT TLinkJSManifest *TLinkJSSDKOpenBundle(NSString *bundlePath,NSString *scriptPath,
    NSDictionary *manifest,NSString *platform,NSError **error);
FOUNDATION_EXPORT BOOL TLinkJSSDKRun(JSContext *context, TLinkJSManifest *bundle,
    NSString *platform, NSString *execution, NSString *runId,
    NSString *(^stopCode)(void), void (^log)(NSString *, NSString *), BOOL (^mayLog)(void));

#ifdef __cplusplus
#include "TLinkJSTouchCore.h"
// Trusted native integration seam only; JS/manifest data cannot supply a driver.
FOUNDATION_EXPORT NSDictionary *TLinkJSSDKCapabilitiesWithTouch(NSString *platform,NSString *execution,
    const TLinkJSSDK::Touch::DriverPtr &driver);
FOUNDATION_EXPORT BOOL TLinkJSSDKPreflightWithTouch(NSDictionary *manifest,NSString *platform,NSString *execution,
    const TLinkJSSDK::Touch::DriverPtr &driver,NSError **error);
FOUNDATION_EXPORT BOOL TLinkJSSDKRunWithTouch(JSContext *context,TLinkJSManifest *bundle,
    NSString *platform,NSString *execution,NSString *runId,NSString *(^stopCode)(void),
    void (^log)(NSString *,NSString *),BOOL (^mayLog)(void),TLinkJSSDK::Touch::DriverPtr driver);
#endif
