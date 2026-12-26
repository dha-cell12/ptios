#pragma once
#import <Foundation/Foundation.h>
#import <JavaScriptCore/JavaScriptCore.h>
#import "TLinkJSManifest.h"

// Staged S1: only runtime/module/sleep are supported. Registry membership never
// advertises a provider. Unmigrated operations remain explicitly unavailable.
FOUNDATION_EXPORT NSDictionary *TLinkJSSDKCapabilities(NSString *platform, NSString *execution);
FOUNDATION_EXPORT BOOL TLinkJSSDKRequested(NSDictionary *manifest);
FOUNDATION_EXPORT BOOL TLinkJSSDKPreflight(NSDictionary *manifest, NSString *platform, NSString *execution, NSError **error);
FOUNDATION_EXPORT BOOL TLinkJSSDKMatchesEntry(TLinkJSManifest *bundle, NSString *scriptPath, NSDictionary *manifest, NSError **error);
FOUNDATION_EXPORT TLinkJSManifest *TLinkJSSDKAdmitBundle(NSString *bundlePath, NSString *scriptPath,
    NSDictionary *manifest, NSString *platform, NSString *execution, NSError **error);
FOUNDATION_EXPORT BOOL TLinkJSSDKRun(JSContext *context, TLinkJSManifest *bundle,
    NSString *platform, NSString *execution, NSString *runId,
    NSString *(^stopCode)(void), void (^log)(NSString *, NSString *), BOOL (^mayLog)(void));
