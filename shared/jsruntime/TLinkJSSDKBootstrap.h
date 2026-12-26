#pragma once
#import <Foundation/Foundation.h>
#import <JavaScriptCore/JavaScriptCore.h>
#import "TLinkJSManifest.h"

// Production supports runtime/module/sleep. Touch methods have a typed component
// seam but remain gated until exclusive native owner admission is connected.
FOUNDATION_EXPORT NSDictionary *TLinkJSSDKCapabilities(NSString *platform, NSString *execution);
FOUNDATION_EXPORT BOOL TLinkJSSDKRequested(NSDictionary *manifest);
FOUNDATION_EXPORT BOOL TLinkJSSDKPreflight(NSDictionary *manifest, NSString *platform, NSString *execution, NSError **error);
FOUNDATION_EXPORT BOOL TLinkJSSDKMatchesEntry(TLinkJSManifest *bundle, NSString *scriptPath, NSDictionary *manifest, NSError **error);
FOUNDATION_EXPORT TLinkJSManifest *TLinkJSSDKAdmitBundle(NSString *bundlePath, NSString *scriptPath,
    NSDictionary *manifest, NSString *platform, NSString *execution, NSError **error);
FOUNDATION_EXPORT BOOL TLinkJSSDKRun(JSContext *context, TLinkJSManifest *bundle,
    NSString *platform, NSString *execution, NSString *runId,
    NSString *(^stopCode)(void), void (^log)(NSString *, NSString *), BOOL (^mayLog)(void));

#ifdef __cplusplus
#include "TLinkJSTouchCore.h"
// Trusted native integration seam only. Existing production runners deliberately
// pass no driver until an exclusive broker covers every native input producer.
FOUNDATION_EXPORT NSDictionary *TLinkJSSDKCapabilitiesWithTouch(NSString *platform,NSString *execution,
    const TLinkJSSDK::Touch::DriverPtr &driver);
FOUNDATION_EXPORT BOOL TLinkJSSDKPreflightWithTouch(NSDictionary *manifest,NSString *platform,NSString *execution,
    const TLinkJSSDK::Touch::DriverPtr &driver,NSError **error);
FOUNDATION_EXPORT BOOL TLinkJSSDKRunWithTouch(JSContext *context,TLinkJSManifest *bundle,
    NSString *platform,NSString *execution,NSString *runId,NSString *(^stopCode)(void),
    void (^log)(NSString *,NSString *),BOOL (^mayLog)(void),TLinkJSSDK::Touch::DriverPtr driver);
#endif
