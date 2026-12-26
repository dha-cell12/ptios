#import "TLinkTaskContext.h"
#import "TLinkautoJSRuntime.h"
#import "../shared/jsruntime/TLinkJSSDKBootstrap.h"
#include "../shared/jsruntime/TLinkJSTouchRPCBindings.h"
#include "../shared/TLinkAppQueriesJS.h" // A2b2 local script boundary.
#include "../shared/TLinkClipboardMetadataBindings.h" // C1b local metadata capability.
#import "TLinkDiagnostic.h"
#import <os/lock.h>

#import <UIKit/UIKit.h>
#import <JavaScriptCore/JavaScriptCore.h>
#include <atomic>
#include <dlfcn.h>
#include <math.h>

#include "Screen.h"
#include "RuntimeUtils.h"

#import "jsruntime/TLinkJSRuntimeCore.h"
#import "jsruntime/TLinkInProcessNativeBridge.h"
#import "jsruntime/TLinkautoDeviceBridge.h"
#import "jsruntime/TLinkJSHelperClient.h"
#import "../shared/TLinkJSFileHandle.h"
#include "../shared/TLinkHelperConfigSnapshot.h"
#include "../shared/TLinkHelperRPCReplay.h"
#include "../shared/TLinkHelperRPCIdentity.h"
#include "../shared/TLinkHelperRuntimeWait.h"

typedef NS_ENUM(int, TLinkJSRuntimeTaskCode) {
    TASK_PERFORM_TOUCH = 10,
    TASK_PROCESS_BRING_FOREGROUND = 11,
    TASK_SHOW_ALERT_BOX = 12,
    TASK_RUN_SHELL = 13,
    TASK_TEMPLATE_MATCH = 21,
    TASK_SHOW_TOAST = 22,
    TASK_COLOR_PICKER = 23,
    TASK_TEXT_INPUT = 24,
    TASK_GET_DEVICE_INFO = 25,
    TASK_TOUCH_INDICATOR = 26,
    TASK_COLOR_SEARCHER = 28,
    TASK_SCREENSHOT = 29,
    TASK_HARDWARE_KEY = 30,
    TASK_APP_KILL = 31,
    TASK_APP_STATE = 32,
    TASK_APP_INFO = 33,
    TASK_FRONTMOST_APP_ID = 34,
    TASK_FRONTMOST_APP_ORIENTATION = 35,
    TASK_SET_AUTO_LAUNCH = 36,
    TASK_LIST_AUTO_LAUNCH = 37,
    TASK_SET_TIMER = 38,
    TASK_REMOVE_TIMER = 39,
    TASK_KEEP_AWAKE = 40,
    TASK_DIALOG = 42,
    TASK_CLEAR_DIALOG = 43,
    TASK_ROOT_DIR = 44,
    TASK_CURRENT_DIR = 45,
    TASK_BOT_PATH = 46,
    TASK_IMAGE_OBJECT = 48,
    TASK_FIND_IMAGE = 49,
    TASK_APP_PID = 50,
    TASK_FRONTMOST_PID = 51,
    TASK_APP_PATHS = 52,
    TASK_LIST_BUNDLES = 53,
    TASK_OPEN_URL = 54,
    TASK_WIFI = 55,
    TASK_BLUETOOTH = 56,
    TASK_AIRPLANE = 57,
    TASK_CELLULAR_DATA = 58,
    TASK_NATIVE_TAP = 62,
    TASK_NATIVE_SWIPE = 63,
    TASK_NATIVE_GESTURE = 64,
    TASK_NATIVE_BATCH = 65,
    TASK_FRAME_CAPTURE = 66,
    TASK_FRAME_RELEASE = 67,
    TASK_FIND_IMAGE_IN_FRAME = 68,
    TASK_COLOR_IN_FRAME = 69,
    TASK_FRAME_BATCH = 70,
    TASK_RUN_SHELL_V2 = 71,
    TASK_UI_TREE_CAPABILITY = 77,
    TASK_UI_TREE_SNAPSHOT = 78,
    TASK_UI_TREE_FIND = 79,
    TASK_UI_TREE_AT = 80,
    TASK_UI_TREE_TAP = 81,
    TASK_OCR_TESSERACT_REGION = 91,
};

typedef bool (*TLinkautoJSShouldTerminateCallback)(JSContextRef ctx, void *opaque);
typedef void (*TLinkautoJSSetExecutionTimeLimitFn)(JSContextGroupRef group, double limit, TLinkautoJSShouldTerminateCallback callback, void *opaque);
typedef void (*TLinkautoJSClearExecutionTimeLimitFn)(JSContextGroupRef group);

static const double kTLinkautoJSWatchdogInterval = 0.1;
static const NSUInteger kTLinkautoJSMaxResponseBytes = 1024 * 1024;
static const unsigned long long kTLinkautoJSMaxBundleFileBytes = 512 * 1024;
static const unsigned long long kTLinkautoJSMaxStorageFileBytes = 512 * 1024;
static const unsigned long long kTLinkautoJSMaxConsoleLogBytes = 512 * 1024;
static const NSUInteger kTLinkautoJSMaxOpenFiles = 32;
static NSString * const kTLinkautoJSHelperConfigPath = @"/var/mobile/Library/TLinkauto/config.json";

// BEGIN cached helper config snapshot.
static NSDictionary *TLinkautoJSHelperConfigSnapshot(void)
{
    static TLinkHelperConfigSnapshot config(kTLinkautoJSHelperConfigPath);
    return config.read();
}
// END cached helper config snapshot.

static BOOL TLinkautoJSHelperRuntimeEnabledFromConfig(void)
{
    return [TLinkautoJSHelperConfigSnapshot()[@"enabled"] boolValue];
}

static BOOL TLinkautoJSHelperRPCMethodIsAdmin(NSString *method, NSArray *arguments)
{
    if (![method isKindOfClass:[NSString class]]) return YES;
    if ([method isEqualToString:TLinkJSNativeMethodRawTask]) return YES;
    if ([method isEqualToString:TLinkJSNativeMethodRunShell]) return YES;
    if ([method isEqualToString:TLinkJSNativeMethodKillApp]) return YES;
    if ([method isEqualToString:TLinkJSNativeMethodHardwareKey]) return YES;
    if ([method isEqualToString:TLinkJSNativeMethodPressHardwareKey]) return YES;
    if ([method isEqualToString:TLinkJSNativeMethodSetAutoLaunch]) return YES;
    if ([method isEqualToString:TLinkJSNativeMethodSetTimer]) return YES;
    if ([method isEqualToString:TLinkJSNativeMethodRemoveTimer]) return YES;
    if ([method isEqualToString:TLinkJSNativeMethodConnectivity]) {
        id value = ([arguments isKindOfClass:[NSArray class]] && [arguments count] > 2) ? arguments[2] : [NSNull null];
        return value && value != [NSNull null];
    }
    return NO;
}

static NSSet<NSString *> *TLinkautoJSHelperRPCAllowlist(void)
{
    static NSSet<NSString *> *methods = nil;
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        methods = [NSSet setWithArray:@[
            TLinkJSNativeMethodToast, TLinkJSNativeMethodTap, TLinkJSNativeMethodSwipe,
            TLinkJSNativeMethodLongPress, TLinkJSNativeMethodGesture, TLinkJSNativeMethodZoom, TLinkJSNativeMethodPickColor,
            TLinkJSNativeMethodScreenshotRegion, TLinkJSNativeMethodScreenshotTo,
            TLinkJSNativeMethodGetScreenSize, TLinkJSNativeMethodFrontMostAppId,
            TLinkJSNativeMethodFrontMostPid, TLinkJSNativeMethodOrientation,
            TLinkJSNativeMethodOpenApp, TLinkJSNativeMethodOpenUrl,
            TLinkJSNativeMethodAppState, TLinkJSNativeMethodAppInfo, TLinkJSNativeMethodAppPid,
            TLinkJSNativeMethodAppPaths, TLinkJSNativeMethodListBundles,
            TLinkJSNativeMethodConnectivity, TLinkJSNativeMethodRootDir,
            TLinkJSNativeMethodCurrentDir, TLinkJSNativeMethodBotPath,
            TLinkJSNativeMethodInfo, TLinkJSNativeMethodBatteryInfo,
            TLinkJSNativeMethodAlert, TLinkJSNativeMethodDialog,
            TLinkJSNativeMethodClearDialogValues, TLinkJSNativeMethodKeyboard,
            TLinkJSNativeMethodKeepAwake, TLinkJSNativeMethodTouchIndicator,
            TLinkJSNativeMethodCaptureFrame, TLinkJSNativeMethodReleaseFrame,
            TLinkJSNativeMethodReleaseAllFrames, TLinkJSNativeMethodOpenImage,
            TLinkJSNativeMethodCaptureImage, TLinkJSNativeMethodReleaseImage,
            TLinkJSNativeMethodFramePickColor, TLinkJSNativeMethodFramePickColors,
            TLinkJSNativeMethodFrameFindColor, TLinkJSNativeMethodFrameIsColors,
            TLinkJSNativeMethodFrameFindMultiColor, TLinkJSNativeMethodFindImageInFrame,
            TLinkJSNativeMethodOcrLanguages, TLinkJSNativeMethodOcrFrame, TLinkJSNativeMethodOcr,
            TLinkJSNativeMethodRunShell, TLinkJSNativeMethodKillApp,
            TLinkJSNativeMethodHardwareKey, TLinkJSNativeMethodPressHardwareKey,
            TLinkJSNativeMethodSetAutoLaunch, TLinkJSNativeMethodSetTimer,
            TLinkJSNativeMethodRemoveTimer,
        ]];
    });
    return methods;
}

static NSDictionary *TLinkautoJSHelperRPCPolicy(NSString *method, NSArray *arguments, NSDictionary *(^configProvider)(void))
{
    if (![method isKindOfClass:[NSString class]] || [method length] == 0) {
        return @{ @"allowed": @NO, @"reason": @"missing_method", @"admin": @YES };
    }
    // Helper batch adds only structured touch operations; RAW remains refused.
    if([method isEqualToString:@"batch"]){
        id commands=arguments.count?arguments[0]:nil;
        BOOL valid=[commands isKindOfClass:[NSArray class]]&&[commands count]<=256;
        if(valid)for(id command in commands){
            if(![command isKindOfClass:[NSDictionary class]]){valid=NO;break;}
            id type=command[@"type"];
            if(![type isKindOfClass:[NSString class]]||![@[@"tap",@"swipe",@"gesture"] containsObject:[type lowercaseString]]){valid=NO;break;}
        }
        return valid?@{@"allowed":@YES,@"reason":@"allowed",@"admin":@NO}:@{@"allowed":@NO,@"reason":@"method_not_allowlisted",@"admin":@YES};
    }
    if (![TLinkautoJSHelperRPCAllowlist() containsObject:method]) {
        return @{ @"allowed": @NO, @"reason": @"method_not_allowlisted", @"admin": @YES };
    }
    BOOL admin = TLinkautoJSHelperRPCMethodIsAdmin(method, arguments);
    // Ordinary methods never consume this flag. Keep fresh config admission for
    // every new admin request, after the unchanged method/argument classification.
    BOOL allowAdmin = admin && configProvider ? [configProvider()[@"allowAdminRPC"] boolValue] : NO;
    if (admin && !allowAdmin) {
        return @{ @"allowed": @NO, @"reason": @"admin_rpc_disabled", @"admin": @YES };
    }
    return @{ @"allowed": @YES, @"reason": @"allowed", @"admin": @(admin) };
}

@class TLinkautoJSRuntime;

struct TLinkautoJSCancelState {
    std::atomic<bool> aborted;
};

struct TLinkautoJSWatchdogProbeState {
    std::atomic<int> callbacks;
};

@interface TLinkautoJSRuntime () {
    TLinkautoJSCancelState *_cancelState;
    NSCondition *_sleepCondition;
    NSMutableSet<NSNumber *> *_ownedFrameIds;
    NSMutableSet<NSNumber *> *_ownedImageIds;

    TLinkautoJSSetExecutionTimeLimitFn _setExecutionTimeLimit;
    TLinkautoJSClearExecutionTimeLimitFn _clearExecutionTimeLimit;
    BOOL _watchdogAvailable;

    dispatch_queue_t _logQueue;
    os_unfair_lock _logStateLock;
    BOOL _acceptingLogs;

    os_unfair_lock _handlesLock;
    BOOL _acceptingHandles;

    BOOL _running;
    NSString *_runId;
    NSString *_bundlePath;
    NSDictionary *_manifest;
    NSString *_consoleLogPath;
    NSString *_consoleLatestLogPath;
    JSContext *_context;

    TLinkJSRuntimeCore *_core;
    TLinkInProcessNativeBridge *_bridge;
    TLinkTaskExecutionContext *_taskContext;
    BOOL _helperRunning;
    NSString *_helperSessionId;
    NSString *_helperRunId;
    NSString *_helperConsoleLogPath;
    NSString *_helperConsoleLatestLogPath;
    TLinkHelperRPCReplay _helperNativeRPCReplay;
    NSUInteger _helperRPCCount;
    NSUInteger _helperDuplicateRPCCount;
    NSUInteger _helperBlockedRPCCount;
    NSUInteger _helperAutoReleasedFrameCount;
    NSUInteger _helperAutoReleasedImageCount;
    BOOL _lastHelperRequested;
    BOOL _lastHelperAllowed;
    BOOL _lastHelperExplicitRequested;
    BOOL _lastHelperDefaultRequested;
    BOOL _lastHelperDefaultFallback;
    NSString *_lastEffectiveRuntimeLocation;
    NSString *_lastHelperConfigError;
    NSString *_lastHelperDefaultFallbackReason;
}

- (void)beginOwnedHandleTracking;
- (void)releaseOwnedHandles;
- (NSUInteger)releaseOwnedFramesOnly;
- (void)recordLastScriptError:(NSString *)message;
- (void)showDebugToast:(NSString *)message type:(int)type;
- (void)appendConsoleLogWithLevel:(NSString *)level message:(NSString *)message;
- (NSDictionary *)bundleTextForRelativePath:(NSString *)relativePath;
- (BOOL)runScriptInHelperAtPath:(NSString *)scriptPath bundlePath:(NSString *)bundlePath manifest:(NSDictionary *)manifest context:(TLinkTaskExecutionContext *)context error:(NSError **)error;
- (void)trackFrameId:(int)frameId;
- (void)untrackFrameId:(int)frameId;
- (void)untrackAllFrameIds;
- (void)trackImageId:(int)imageId;
- (void)untrackImageId:(int)imageId;
- (NSUInteger)helperRPCCount;
- (NSUInteger)helperDuplicateRPCCount;
- (NSUInteger)helperBlockedRPCCount;
- (NSUInteger)helperAutoReleasedFrameCount;
- (BOOL)helperDefaultFallbackForDebug;
- (NSString *)helperDefaultFallbackReasonForDebug;
@end

static bool TLinkautoJSShouldTerminate(JSContextRef ctx, void *opaque)
{
    (void)ctx;
    TLinkautoJSCancelState *state = (TLinkautoJSCancelState *)opaque;
    return state && state->aborted.load(std::memory_order_acquire);
}

static bool TLinkautoJSWatchdogProbeCallback(JSContextRef ctx, void *opaque)
{
    (void)ctx;
    TLinkautoJSWatchdogProbeState *state = (TLinkautoJSWatchdogProbeState *)opaque;
    if (state) {
        state->callbacks.fetch_add(1, std::memory_order_relaxed);
    }
    return false;
}

static BOOL TLinkautoJSRunWatchdogSelfTest(TLinkautoJSSetExecutionTimeLimitFn setLimit, TLinkautoJSClearExecutionTimeLimitFn clearLimit)
{
    if (!setLimit || !clearLimit) return NO;

    TLinkautoJSWatchdogProbeState state;
    state.callbacks.store(0, std::memory_order_relaxed);

    JSGlobalContextRef ctx = JSGlobalContextCreate(NULL);
    if (!ctx) return NO;

    JSContextGroupRef group = JSContextGetGroup(ctx);
    setLimit(group, 0.001, TLinkautoJSWatchdogProbeCallback, &state);

    JSStringRef script = JSStringCreateWithUTF8CString("var end = Date.now() + 20; var x = 0; while (Date.now() < end) { x++; } x;");
    JSValueRef exception = NULL;
    JSEvaluateScript(ctx, script, NULL, NULL, 1, &exception);
    JSStringRelease(script);
    clearLimit(group);
    JSGlobalContextRelease(ctx);

    return exception == NULL && state.callbacks.load(std::memory_order_relaxed) > 0;
}

static BOOL TLinkautoJSWatchdogCapability(TLinkautoJSSetExecutionTimeLimitFn setLimit, TLinkautoJSClearExecutionTimeLimitFn clearLimit)
{
    static dispatch_once_t onceToken;
    static BOOL capable = NO;
    dispatch_once(&onceToken, ^{
        capable = TLinkautoJSRunWatchdogSelfTest(setLimit, clearLimit);
    });
    return capable;
}

static BOOL TLinkautoJSIsFiniteNumber(double value)
{
    return isfinite(value);
}

static NSString *TLinkautoJSSanitizePayload(NSString *payload)
{
    if (!payload) return @"";
    if ([payload length] > 8192) {
        return [payload substringToIndex:8192];
    }
    return payload;
}

static NSString *TLinkautoJSSanitizeProtocolText(NSString *text, NSUInteger maxLength)
{
    NSString *safe = [text isKindOfClass:[NSString class]] ? text : [text description];
    safe = safe ?: @"";
    safe = [safe stringByReplacingOccurrencesOfString:@";;" withString:@"; "];
    safe = [safe stringByReplacingOccurrencesOfString:@"\r" withString:@" "];
    safe = [safe stringByReplacingOccurrencesOfString:@"\n" withString:@" "];
    if ([safe length] > maxLength) {
        safe = [safe substringToIndex:maxLength];
    }
    return safe;
}

static NSString *TLinkautoJSBase64Encode(NSString *text)
{
    NSData *data = [(text ?: @"") dataUsingEncoding:NSUTF8StringEncoding];
    return [data base64EncodedStringWithOptions:0] ?: @"";
}

static NSString *TLinkautoJSBase64Decode(NSString *text)
{
    if (![text isKindOfClass:[NSString class]] || [text length] == 0) return @"";
    NSData *data = [[NSData alloc] initWithBase64EncodedString:text options:0];
    if (!data) return @"";
    return [[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding] ?: @"";
}

static id TLinkautoJSJSONFromBase64(NSString *text)
{
    NSString *json = TLinkautoJSBase64Decode(text);
    NSData *data = [json dataUsingEncoding:NSUTF8StringEncoding];
    if (!data) return nil;
    return [NSJSONSerialization JSONObjectWithData:data options:0 error:nil];
}

static NSString *TLinkautoJSSafeStringPart(NSArray *parts, NSUInteger index)
{
    if (index >= [parts count]) return @"";
    id value = parts[index];
    return [value isKindOfClass:[NSString class]] ? (NSString *)value : [value description];
}

static NSDictionary *TLinkautoJSResultByAdding(NSDictionary *result, NSDictionary *extra)
{
    NSMutableDictionary *out = [NSMutableDictionary dictionaryWithDictionary:result ?: @{}];
    [out addEntriesFromDictionary:extra ?: @{}];
    return out;
}

static NSString *TLinkautoJSSanitizeFileComponent(NSString *value)
{
    if (!value || [value length] == 0) return @"script";
    NSCharacterSet *allowed = [NSCharacterSet characterSetWithCharactersInString:@"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-"].invertedSet;
    NSArray *parts = [value componentsSeparatedByCharactersInSet:allowed];
    NSString *joined = [parts componentsJoinedByString:@"_"];
    return [joined length] > 0 ? joined : @"script";
}

static BOOL TLinkautoJSStringContainsAny(NSString *value, NSArray<NSString *> *needles)
{
    if (![value isKindOfClass:[NSString class]]) return YES;
    for (NSString *needle in needles) {
        if ([value rangeOfString:needle].location != NSNotFound) return YES;
    }
    return NO;
}

static double TLinkautoJSDoubleOption(NSDictionary *options, NSString *key, double defaultValue)
{
    if (![options isKindOfClass:[NSDictionary class]]) return defaultValue;
    id value = options[key];
    return value ? [value doubleValue] : defaultValue;
}

static int TLinkautoJSIntOption(NSDictionary *options, NSString *key, int defaultValue)
{
    if (![options isKindOfClass:[NSDictionary class]]) return defaultValue;
    id value = options[key];
    return value ? [value intValue] : defaultValue;
}

static NSString *TLinkautoJSStringOption(NSDictionary *options, NSString *key, NSString *defaultValue)
{
    if (![options isKindOfClass:[NSDictionary class]]) return defaultValue;
    id value = options[key];
    return [value isKindOfClass:[NSString class]] && [value length] > 0 ? (NSString *)value : defaultValue;
}

static BOOL TLinkautoJSValidToken(NSString *value)
{
    return [value isKindOfClass:[NSString class]] && !TLinkautoJSStringContainsAny(value, @[@";;", @"||", @"@@", @",", @"\r", @"\n"]);
}

static BOOL TLinkautoJSValidProtocolString(NSString *value)
{
    return [value isKindOfClass:[NSString class]] && [value length] > 0 && !TLinkautoJSStringContainsAny(value, @[@";;", @"\r", @"\n"]);
}

static NSDictionary *TLinkautoJSStateResult(NSDictionary *result, NSString *key)
{
    NSArray *parts = result[@"parts"];
    if (![result[@"ok"] boolValue] || [parts count] < 2) return result;
    BOOL enabled = [TLinkautoJSSafeStringPart(parts, 1) intValue] != 0;
    return TLinkautoJSResultByAdding(result, @{ (key ?: @"enabled"): @(enabled), @"value": @(enabled) });
}

static int TLinkautoJSHardwareKeyType(NSString *key)
{
    NSString *k = [[key ?: @"" lowercaseString] stringByReplacingOccurrencesOfString:@"_" withString:@"-"];
    if ([k isEqualToString:@"home"]) return 1;
    if ([k isEqualToString:@"volume-up"] || [k isEqualToString:@"vol-up"]) return 2;
    if ([k isEqualToString:@"volume-down"] || [k isEqualToString:@"vol-down"]) return 3;
    if ([k isEqualToString:@"lock"] || [k isEqualToString:@"power"]) return 4;
    return 0;
}

static int TLinkautoJSHardwareKeyAction(NSString *action)
{
    NSString *a = [[action ?: @"" lowercaseString] stringByReplacingOccurrencesOfString:@"_" withString:@"-"];
    if ([a isEqualToString:@"down"]) return 1;
    if ([a isEqualToString:@"up"]) return 0;
    return -1;
}

static int TLinkautoJSTouchIndicatorAction(NSString *action)
{
    NSString *a = [[action ?: @"" lowercaseString] stringByReplacingOccurrencesOfString:@"_" withString:@"-"];
    if ([a isEqualToString:@"hide"] || [a isEqualToString:@"off"]) return 0;
    if ([a isEqualToString:@"show"] || [a isEqualToString:@"on"]) return 1;
    if ([a isEqualToString:@"reload"]) return 2;
    return -1;
}

static BOOL TLinkautoJSEncodePoint(id point, double *outX, double *outY)
{
    if ([point isKindOfClass:[NSArray class]] && [point count] >= 2) {
        NSArray *arrayPoint = (NSArray *)point;
        double x = [arrayPoint[0] doubleValue];
        double y = [arrayPoint[1] doubleValue];
        if (!TLinkautoJSIsFiniteNumber(x) || !TLinkautoJSIsFiniteNumber(y)) return NO;
        if (outX) *outX = x;
        if (outY) *outY = y;
        return YES;
    }
    if ([point isKindOfClass:[NSDictionary class]]) {
        NSDictionary *dictPoint = (NSDictionary *)point;
        double x = [dictPoint[@"x"] doubleValue];
        double y = [dictPoint[@"y"] doubleValue];
        if (!TLinkautoJSIsFiniteNumber(x) || !TLinkautoJSIsFiniteNumber(y)) return NO;
        if (outX) *outX = x;
        if (outY) *outY = y;
        return YES;
    }
    return NO;
}

static NSString *TLinkautoJSEncodeGesturePoints(NSArray *points)
{
    if (![points isKindOfClass:[NSArray class]] || [points count] < 2 || [points count] > 512) return nil;
    NSMutableArray<NSString *> *encoded = [NSMutableArray arrayWithCapacity:[points count]];
    for (id point in points) {
        double x = 0;
        double y = 0;
        if (!TLinkautoJSEncodePoint(point, &x, &y)) return nil;
        [encoded addObject:[NSString stringWithFormat:@"%.2f,%.2f", x, y]];
    }
    return [encoded componentsJoinedByString:@"|"];
}

static BOOL TLinkautoJSEncodePointColor(id point, int *outX, int *outY, int *outR, int *outG, int *outB)
{
    int x = 0, y = 0, r = 0, g = 0, b = 0;
    if ([point isKindOfClass:[NSArray class]] && [point count] >= 5) {
        NSArray *arrayPoint = (NSArray *)point;
        x = [arrayPoint[0] intValue];
        y = [arrayPoint[1] intValue];
        r = [arrayPoint[2] intValue];
        g = [arrayPoint[3] intValue];
        b = [arrayPoint[4] intValue];
    } else if ([point isKindOfClass:[NSDictionary class]]) {
        NSDictionary *dictPoint = (NSDictionary *)point;
        x = [dictPoint[@"x"] intValue];
        y = [dictPoint[@"y"] intValue];
        r = dictPoint[@"red"] ? [dictPoint[@"red"] intValue] : [dictPoint[@"r"] intValue];
        g = dictPoint[@"green"] ? [dictPoint[@"green"] intValue] : [dictPoint[@"g"] intValue];
        b = dictPoint[@"blue"] ? [dictPoint[@"blue"] intValue] : [dictPoint[@"b"] intValue];
    } else {
        return NO;
    }
    if (r < 0 || r > 255 || g < 0 || g > 255 || b < 0 || b > 255) return NO;
    if (outX) *outX = x;
    if (outY) *outY = y;
    if (outR) *outR = r;
    if (outG) *outG = g;
    if (outB) *outB = b;
    return YES;
}

static NSString *TLinkautoJSEncodePointColorTable(NSArray *points)
{
    if (![points isKindOfClass:[NSArray class]] || [points count] == 0 || [points count] > 512) return nil;
    NSMutableArray<NSString *> *encoded = [NSMutableArray arrayWithCapacity:[points count]];
    for (id point in points) {
        int x = 0, y = 0, r = 0, g = 0, b = 0;
        if (!TLinkautoJSEncodePointColor(point, &x, &y, &r, &g, &b)) return nil;
        [encoded addObject:[NSString stringWithFormat:@"%d,,%d,,%d,,%d,,%d", x, y, r, g, b]];
    }
    return [encoded componentsJoinedByString:@"|"];
}

static NSDictionary *TLinkautoJSOCRResultByAddingDecodedError(NSDictionary *result)
{
    NSArray *parts = result[@"parts"];
    if ([result[@"ok"] boolValue] || [parts count] < 3) return result;
    return TLinkautoJSResultByAdding(result, @{
        @"errorCode": TLinkautoJSSafeStringPart(parts, 1),
        @"errorMessage": TLinkautoJSBase64Decode(TLinkautoJSSafeStringPart(parts, 2)),
    });
}

@implementation TLinkautoJSRuntime

- (instancetype)init
{
    self = [super init];
    if (self) {
        _cancelState = new TLinkautoJSCancelState();
        _cancelState->aborted.store(false, std::memory_order_release);
        _sleepCondition = [[NSCondition alloc] init];
        _ownedFrameIds = [NSMutableSet set];
        _ownedImageIds = [NSMutableSet set];
        _lastEffectiveRuntimeLocation = @"in-process";
        _lastHelperDefaultFallbackReason = @"";
        _setExecutionTimeLimit = (TLinkautoJSSetExecutionTimeLimitFn)dlsym(RTLD_DEFAULT, "JSContextGroupSetExecutionTimeLimit");
        _clearExecutionTimeLimit = (TLinkautoJSClearExecutionTimeLimitFn)dlsym(RTLD_DEFAULT, "JSContextGroupClearExecutionTimeLimit");
        _watchdogAvailable = TLinkautoJSWatchdogCapability(_setExecutionTimeLimit, _clearExecutionTimeLimit);
        
        _logQueue = dispatch_queue_create("com.tlinkauto.js.log", DISPATCH_QUEUE_SERIAL);
        _logStateLock = OS_UNFAIR_LOCK_INIT;
        _acceptingLogs = NO;

        _handlesLock = OS_UNFAIR_LOCK_INIT;
        _acceptingHandles = NO;

        _core = [[TLinkJSRuntimeCore alloc] init];
        _bridge = [[TLinkInProcessNativeBridge alloc] init];
        _bridge.host = self;
        _core.nativeBridge = _bridge;
    }
    return self;
}

- (void)dealloc
{
    delete _cancelState;
}

- (BOOL)running
{
    return _core.running || _helperRunning;
}

- (NSString *)runId
{
    return _helperRunning ? (_helperRunId ?: @"") : (_core.runId ?: @"");
}

- (BOOL)watchdogAvailable
{
    return _core.watchdogAvailable;
}

- (NSString *)currentBundlePath
{
    return _core.currentBundlePath ?: @"";
}

- (NSString *)currentConsoleLogPath
{
    if ([_lastEffectiveRuntimeLocation isEqualToString:@"helper"]) return _helperConsoleLogPath ?: @"";
    return _core.currentConsoleLogPath ?: @"";
}

- (NSString *)currentConsoleLatestLogPath
{
    if ([_lastEffectiveRuntimeLocation isEqualToString:@"helper"]) return _helperConsoleLatestLogPath ?: @"";
    return _core.currentConsoleLatestLogPath ?: @"";
}

- (NSDictionary *)currentManifest
{
    return _core.currentManifest ?: @{};
}

- (void)prepareConsoleLogFiles
{
    if (![_bundlePath isKindOfClass:[NSString class]] || [_bundlePath length] == 0 || ![_runId isKindOfClass:[NSString class]]) return;
    NSString *dir = [_bundlePath stringByAppendingPathComponent:@"_logs"];
    [[NSFileManager defaultManager] createDirectoryAtPath:dir withIntermediateDirectories:YES attributes:nil error:nil];
    _consoleLogPath = [dir stringByAppendingPathComponent:[NSString stringWithFormat:@"%@.log", TLinkautoJSSanitizeFileComponent(_runId)]];
    _consoleLatestLogPath = [dir stringByAppendingPathComponent:@"latest.log"];
    NSString *header = [NSString stringWithFormat:@"[%@] run %@ started\n", [[NSDate date] description], _runId ?: @""];
    [header writeToFile:_consoleLogPath atomically:YES encoding:NSUTF8StringEncoding error:nil];
    [header writeToFile:_consoleLatestLogPath atomically:YES encoding:NSUTF8StringEncoding error:nil];
}

- (void)appendLine:(NSString *)line toConsolePath:(NSString *)path
{
    if (![path isKindOfClass:[NSString class]] || [path length] == 0) return;
    NSDictionary *attrs = [[NSFileManager defaultManager] attributesOfItemAtPath:path error:nil];
    if ([attrs[NSFileSize] unsignedLongLongValue] > kTLinkautoJSMaxConsoleLogBytes) {
        [[NSFileManager defaultManager] removeItemAtPath:path error:nil];
    }
    NSData *data = [line dataUsingEncoding:NSUTF8StringEncoding];
    if (!data) return;
    if (![[NSFileManager defaultManager] fileExistsAtPath:path]) {
        [data writeToFile:path atomically:YES];
        return;
    }
    NSFileHandle *handle = [NSFileHandle fileHandleForWritingAtPath:path];
    if (!handle) return;
    [handle seekToEndOfFile];
    [handle writeData:data];
    [handle closeFile];
}

- (void)appendConsoleLogWithLevel:(NSString *)level message:(NSString *)message
{
    os_unfair_lock_lock(&_logStateLock);
    if (!_acceptingLogs) {
        os_unfair_lock_unlock(&_logStateLock);
        return;
    }
    os_unfair_lock_unlock(&_logStateLock);

    NSString *safeLevel = TLinkautoJSSanitizeFileComponent(level ?: @"log");
    NSString *safeMessage = [message isKindOfClass:[NSString class]] ? message : [message description];
    safeMessage = safeMessage ?: @"";
    safeMessage = [safeMessage stringByReplacingOccurrencesOfString:@"\r" withString:@"\\r"];
    NSString *line = [NSString stringWithFormat:@"[%@][%@][%@] %@\n", [[NSDate date] description], _runId ?: @"", safeLevel, safeMessage];
    
    NSString *path1 = _consoleLogPath;
    NSString *path2 = _consoleLatestLogPath;
    
    dispatch_async(_logQueue, ^{
        [self appendLine:line toConsolePath:path1];
        [self appendLine:line toConsolePath:path2];
    });
}

- (void)beginOwnedHandleTracking
{
    os_unfair_lock_lock(&_handlesLock);
    _acceptingHandles = YES;
    [_ownedFrameIds removeAllObjects];
    [_ownedImageIds removeAllObjects];
    os_unfair_lock_unlock(&_handlesLock);
}

- (void)trackFrameId:(int)frameId
{
    if (frameId > 0) {
        os_unfair_lock_lock(&_handlesLock);
        if (_acceptingHandles) [_ownedFrameIds addObject:@(frameId)];
        os_unfair_lock_unlock(&_handlesLock);
    }
}

- (void)untrackFrameId:(int)frameId
{
    if (frameId > 0) {
        os_unfair_lock_lock(&_handlesLock);
        [_ownedFrameIds removeObject:@(frameId)];
        os_unfair_lock_unlock(&_handlesLock);
    }
}

- (void)untrackAllFrameIds
{
    os_unfair_lock_lock(&_handlesLock);
    [_ownedFrameIds removeAllObjects];
    os_unfair_lock_unlock(&_handlesLock);
}

- (void)trackImageId:(int)imageId
{
    if (imageId > 0) {
        os_unfair_lock_lock(&_handlesLock);
        if (_acceptingHandles) [_ownedImageIds addObject:@(imageId)];
        os_unfair_lock_unlock(&_handlesLock);
    }
}

- (void)untrackImageId:(int)imageId
{
    if (imageId > 0) {
        os_unfair_lock_lock(&_handlesLock);
        [_ownedImageIds removeObject:@(imageId)];
        os_unfair_lock_unlock(&_handlesLock);
    }
}

- (NSUInteger)releaseOwnedFramesOnly
{
    os_unfair_lock_lock(&_handlesLock);
    NSArray<NSNumber *> *frameIds = [_ownedFrameIds allObjects];
    [_ownedFrameIds removeAllObjects];
    os_unfair_lock_unlock(&_handlesLock);

    bool wasAborted = _cancelState->aborted.load(std::memory_order_acquire);
    _cancelState->aborted.store(false, std::memory_order_release);
    for (NSNumber *frameId in frameIds) {
        [self executeNativeRequest:TLinkJSNativeMethodReleaseFrame arguments:@[frameId]];
    }
    _cancelState->aborted.store(wasAborted, std::memory_order_release);
    return [frameIds count];
}

- (void)releaseOwnedHandles
{
    os_unfair_lock_lock(&_handlesLock);
    _acceptingHandles = NO;
    NSArray<NSNumber *> *frameIds = [_ownedFrameIds allObjects];
    NSArray<NSNumber *> *imageIds = [_ownedImageIds allObjects];
    [_ownedFrameIds removeAllObjects];
    [_ownedImageIds removeAllObjects];
    os_unfair_lock_unlock(&_handlesLock);

    bool wasAborted = _cancelState->aborted.load(std::memory_order_acquire);
    _cancelState->aborted.store(false, std::memory_order_release);
    for (NSNumber *frameId in frameIds) {
        [self executeNativeRequest:TLinkJSNativeMethodReleaseFrame arguments:@[frameId]];
    }
    for (NSNumber *imageId in imageIds) {
        [self executeNativeRequest:TLinkJSNativeMethodReleaseImage arguments:@[imageId]];
    }
    _cancelState->aborted.store(wasAborted, std::memory_order_release);
}

- (void)requestStop
{
    _cancelState->aborted.store(true, std::memory_order_release);
    [_sleepCondition lock];
    [_sleepCondition broadcast];
    [_sleepCondition unlock];
    [_core requestStop];
    os_unfair_lock_lock(&_handlesLock);
    NSString *sessionId = [_helperSessionId copy];
    os_unfair_lock_unlock(&_handlesLock);
    if (sessionId.length > 0) {
        TLinkJSHelperClient *helper = [[TLinkJSHelperClient alloc] init];
        [helper stopSessionId:sessionId timeoutMs:250];
    }
}

- (BOOL)isAborted
{
    return _cancelState->aborted.load(std::memory_order_acquire) || [_core isAborted];
}

- (void)setAbortExceptionIfNeeded
{
    if (![self isAborted] || !_context) return;
    _context.exception = [JSValue valueWithNewErrorFromMessage:@"AbortError: script execution was stopped" inContext:_context];
}

- (BOOL)interruptibleSleepMs:(double)ms
{
    if (!TLinkautoJSIsFiniteNumber(ms) || ms < 0) {
        [self throwError:@"sleep(ms) requires a finite non-negative number"];
        return false;
    }
    if (ms > 24.0 * 60.0 * 60.0 * 1000.0) {
        ms = 24.0 * 60.0 * 60.0 * 1000.0;
    }
    NSDate *deadline = [NSDate dateWithTimeIntervalSinceNow:(ms / 1000.0)];
    [_sleepCondition lock];
    while (![self isAborted]) {
        if (![_sleepCondition waitUntilDate:deadline]) {
            break;
        }
    }
    [_sleepCondition unlock];
    [self setAbortExceptionIfNeeded];
    return ![self isAborted];
}

- (void)throwError:(NSString *)message
{
    [_core throwError:(message ?: @"JavaScript runtime error")];
}

- (void)recordLastScriptError:(NSString *)message
{
    setLastScriptError(message ?: @"JavaScript exception");
}

- (void)showDebugToast:(NSString *)message type:(int)type
{
    NSString *safeMessage = TLinkautoJSSanitizeProtocolText(message ?: @"JavaScript error", 180);
    NSString *payload = [NSString stringWithFormat:@"22%d;;%@;;3;;0;;14", type, safeMessage];
    [self executeNativeRequest:TLinkJSNativeMethodRawTask arguments:@[payload ?: @""]];
}

- (NSDictionary *)bundleTextForRelativePath:(NSString *)relativePath
{
    NSString *bundlePath = [_bundlePath stringByStandardizingPath];
    if (![bundlePath isKindOfClass:[NSString class]] || [bundlePath length] == 0) {
        return @{ @"ok": @NO, @"error": @"bundle path is unavailable" };
    }
    if (![relativePath isKindOfClass:[NSString class]] || [relativePath length] == 0) {
        return @{ @"ok": @NO, @"error": @"module path is required" };
    }
    if ([relativePath hasPrefix:@"/"] || [relativePath rangeOfString:@"\0"].location != NSNotFound) {
        return @{ @"ok": @NO, @"error": @"module path must be bundle-relative" };
    }

    NSString *candidate = [[bundlePath stringByAppendingPathComponent:relativePath] stringByStandardizingPath];
    NSString *prefix = [bundlePath hasSuffix:@"/"] ? bundlePath : [bundlePath stringByAppendingString:@"/"];
    if (![candidate isEqualToString:bundlePath] && ![candidate hasPrefix:prefix]) {
        return @{ @"ok": @NO, @"error": @"module path escapes bundle" };
    }

    NSString *extension = [[candidate pathExtension] lowercaseString];
    if (!([extension isEqualToString:@"js"] || [extension isEqualToString:@"json"])) {
        return @{ @"ok": @NO, @"error": @"module extension must be .js or .json" };
    }

    NSDictionary *attrs = [[NSFileManager defaultManager] attributesOfItemAtPath:candidate error:nil];
    if (!attrs) {
        return @{ @"ok": @NO, @"error": @"module file not found", @"path": candidate };
    }
    if ([attrs[NSFileSize] unsignedLongLongValue] > kTLinkautoJSMaxBundleFileBytes) {
        return @{ @"ok": @NO, @"error": @"module file is too large", @"path": candidate };
    }

    NSError *readError = nil;
    NSString *source = [NSString stringWithContentsOfFile:candidate encoding:NSUTF8StringEncoding error:&readError];
    if (!source) {
        return @{ @"ok": @NO, @"error": readError.localizedDescription ?: @"failed to read module", @"path": candidate };
    }
    NSString *canonical = [candidate substringFromIndex:[prefix length]];
    return @{ @"ok": @YES, @"path": candidate, @"id": canonical ?: relativePath, @"source": source };
}

- (NSDictionary *)bundleStoragePathForRelativePath:(NSString *)relativePath createParent:(BOOL)createParent
{
    return [_core bundleStoragePathForRelativePath:relativePath createParent:createParent];
}

- (void)installWatchdogForContext:(JSContext *)context
{
    if (!_watchdogAvailable || !context) return;
    JSContextRef ctx = [context JSGlobalContextRef];
    JSContextGroupRef group = JSContextGetGroup(ctx);
    _setExecutionTimeLimit(group, kTLinkautoJSWatchdogInterval, TLinkautoJSShouldTerminate, _cancelState);
}

- (void)clearWatchdogForContext:(JSContext *)context
{
    if (!_watchdogAvailable || !context) return;
    JSContextRef ctx = [context JSGlobalContextRef];
    JSContextGroupRef group = JSContextGetGroup(ctx);
    _clearExecutionTimeLimit(group);
}

- (BOOL)runScriptAtPath:(NSString *)scriptPath bundlePath:(NSString *)bundlePath manifest:(NSDictionary *)manifest context:(TLinkTaskExecutionContext *)context error:(NSError **)error
{
    _cancelState->aborted.store(false, std::memory_order_release);
    id helperFlag = manifest[@"helperRuntimeEnabled"] ?: manifest[@"helper_runtime_enabled"];
    NSString *runtimeLocation = [manifest[@"runtimeLocation"] isKindOfClass:[NSString class]] ? [manifest[@"runtimeLocation"] lowercaseString] : @"";
    BOOL sdkV2=TLinkJSSDKRequested(manifest);
    if(sdkV2 && !TLinkJSValidateManifestV2(manifest,error))return NO;
    BOOL explicitInProcess = sdkV2?[manifest[@"execution"] isEqual:@"native"]:([runtimeLocation isEqualToString:@"in-process"] || [runtimeLocation isEqualToString:@"inprocess"]);
    BOOL explicitHelper = sdkV2?[manifest[@"execution"] isEqual:@"helper"]:[runtimeLocation isEqualToString:@"helper"];
    BOOL legacyHelperFlag = [helperFlag respondsToSelector:@selector(boolValue)] && [helperFlag boolValue];
    NSDictionary *helperConfig = TLinkautoJSHelperConfigSnapshot();
    BOOL helperExecutionAllowed = [helperConfig[@"enabled"] boolValue];
    BOOL helperRuntimeDefault = [helperConfig[@"runtimeDefault"] boolValue];
    BOOL explicitHelperRequest = explicitInProcess ? NO : (explicitHelper || legacyHelperFlag);
    BOOL defaultHelperRequest = (!explicitInProcess && !explicitHelperRequest && helperRuntimeDefault);
    BOOL requestedHelper = explicitHelperRequest || (defaultHelperRequest && helperExecutionAllowed);
    _lastHelperRequested = requestedHelper;
    _lastHelperAllowed = helperExecutionAllowed;
    _lastHelperExplicitRequested = explicitHelperRequest;
    _lastHelperDefaultRequested = defaultHelperRequest;
    _lastHelperDefaultFallback = NO;
    _lastHelperDefaultFallbackReason = @"";
    _lastHelperConfigError = [helperConfig[@"error"] isKindOfClass:[NSString class]] ? [helperConfig[@"error"] copy] : @"";
    _lastEffectiveRuntimeLocation = requestedHelper ? @"helper" : @"in-process";
    if (explicitHelperRequest && !helperExecutionAllowed) {
        if (error) *error = [NSError errorWithDomain:@"com.tlinkauto.tlinkautosp" code:999 userInfo:@{NSLocalizedDescriptionKey:@"-1;;helper runtime requested but disabled by /var/mobile/Library/TLinkauto/config.json javascript_helper_runtime_enabled\r\n"}];
        return NO;
    }
    if (defaultHelperRequest && !helperExecutionAllowed) {
        _lastHelperDefaultFallback = YES;
        _lastHelperDefaultFallbackReason = @"helper_disabled";
        _lastEffectiveRuntimeLocation = @"in-process";
        NSLog(@"tlinkauto-helper-default: fallback to in-process reason=helper_disabled");
    }
    if (requestedHelper) {
        NSError *helperError = nil;
        BOOL helperOK = [self runScriptInHelperAtPath:scriptPath bundlePath:bundlePath manifest:manifest context:context error:&helperError];
        if (helperOK) return YES;
        if (explicitHelperRequest) {
            if (error) *error = helperError;
            return NO;
        }
        NSString *helperMessage = helperError.localizedDescription ?: @"helper_failed";
        // A lost start acknowledgement may already have run the script in the helper.
        BOOL infrastructureFailure = [helperError.userInfo[@"helperFallbackSafe"] boolValue];
        if (!infrastructureFailure) {
            if (error) *error = helperError;
            return NO;
        }
        _lastHelperDefaultFallback = YES;
        _lastHelperDefaultFallbackReason = ([helperMessage rangeOfString:@"busy"].location != NSNotFound) ? @"helper_busy" : @"helper_start_failed";
        _lastEffectiveRuntimeLocation = @"in-process";
        NSLog(@"tlinkauto-helper-default: fallback to in-process reason=%@ message=%@", _lastHelperDefaultFallbackReason ?: @"", helperMessage ?: @"");
    }
    [self beginOwnedHandleTracking];
    _taskContext = context;
    @try {
        return [_core runScriptAtPath:scriptPath bundlePath:bundlePath manifest:manifest context:context facade:self error:error];
    } @finally {
        _taskContext = nil;
    }
}

// BEGIN helper runtime wait loop.
- (BOOL)runScriptInHelperAtPath:(NSString *)scriptPath bundlePath:(NSString *)bundlePath manifest:(NSDictionary *)manifest context:(TLinkTaskExecutionContext *)context error:(NSError **)error
{
    const BOOL sdkV2=[manifest[@"apiVersion"] isKindOfClass:NSNumber.class]&&[manifest[@"apiVersion"] isEqual:@2];
    if (_helperRunning) {
        if (error) *error = [NSError errorWithDomain:@"com.tlinkauto.tlinkautosp" code:999 userInfo:@{NSLocalizedDescriptionKey:@"-1;;JavaScript helper runtime is busy.\r\n",@"helperFallbackSafe":@(false)}];
        return NO;
    }
    auto parentBudget=context?[context nativeBudget]:TLinkNativeBudgetPtr{};
    if (!parentBudget) parentBudget=TLinkCurrentNativeBudget();
    if (_cancelState->aborted.load(std::memory_order_acquire) || [context.cancellationToken isCancelled] || (parentBudget&&parentBudget->stopped())) {
        if(error)*error=[NSError errorWithDomain:@"com.tlinkauto.tlinkautosp" code:999 userInfo:@{NSLocalizedDescriptionKey:@"-1;;JavaScript helper caller is stopped\r\n"}];
        return false;
    }
    int startBudget=parentBudget?static_cast<int>(floor(parentBudget->remainingSeconds(1.0)*1000.0)):1000;
    if (startBudget<=0) {
        if(error)*error=[NSError errorWithDomain:@"com.tlinkauto.tlinkautosp" code:999 userInfo:@{NSLocalizedDescriptionKey:@"-1;;JavaScript helper caller deadline exceeded\r\n"}];
        return false;
    }
    TLinkJSHelperClient *helper = [[TLinkJSHelperClient alloc] init];
    TLinkautoJSCancelState *startCancel=_cancelState;
    TLinkCancellationToken *startToken=context.cancellationToken;
    [helper setCancellationCheck:^BOOL{return startCancel->aborted.load(std::memory_order_acquire)||[startToken isCancelled]||(parentBudget&&parentBudget->stopped());}];
    NSDictionary *start = [helper startScriptAtPath:scriptPath bundlePath:bundlePath manifest:manifest ?: @{} timeoutMs:startBudget];
    if (![start[@"ok"] boolValue]) {
        NSString *message = [start[@"error"] isKindOfClass:[NSDictionary class]] ? start[@"error"][@"message"] : [start[@"error"] description];
        NSString *code=TLinkHelperRuntimeErrorCode(start);
        const bool callerStopped=_cancelState->aborted.load(std::memory_order_acquire)||[context.cancellationToken isCancelled]||(parentBudget&&parentBudget->stopped());
        const bool safe=!callerStopped&&[@[@"helper_busy",@"connect_failed",@"socket_setup_failed"] containsObject:code];
        if (error) *error = [NSError errorWithDomain:@"com.tlinkauto.tlinkautosp" code:999 userInfo:@{NSLocalizedDescriptionKey:[NSString stringWithFormat:@"-1;;JavaScript helper start failed: %@\r\n", message ?: @"unknown"],@"helperFallbackSafe":@(safe)}];
        return NO;
    }
    NSDictionary *response = start[@"response"];
    NSDictionary *payload = [response[@"payload"] isKindOfClass:[NSDictionary class]] ? response[@"payload"] : @{};
    _helperRunning = YES;
    _helperNativeRPCReplay.clear();
    _helperRPCCount = 0;
    _helperDuplicateRPCCount = 0;
    _helperBlockedRPCCount = 0;
    _helperAutoReleasedFrameCount = 0;
    _helperAutoReleasedImageCount = 0;
    [self beginOwnedHandleTracking];
    os_unfair_lock_lock(&_handlesLock);
    _helperSessionId = [response[@"sessionId"] copy];
    os_unfair_lock_unlock(&_handlesLock);
    NSString *helperInstanceId = [response[@"helperInstanceId"] copy];
    [helper setConnectionReuseEnabled:true];
    _helperRunId = [payload[@"runId"] copy];

    _helperConsoleLogPath = [payload[@"consoleLogPath"] copy];
    _helperConsoleLatestLogPath = [payload[@"consoleLatestLogPath"] copy];
    id timeoutValue = manifest[@"helperTimeoutMs"] ?: manifest[@"helper_timeout_ms"];
    double timeoutMs = [timeoutValue respondsToSelector:@selector(doubleValue)] ? [timeoutValue doubleValue] : 10000.0;
    if (!TLinkautoJSIsFiniteNumber(timeoutMs) || timeoutMs <= 0) timeoutMs = 10000.0;
    if (timeoutMs > 5.0 * 60.0 * 1000.0) timeoutMs = 5.0 * 60.0 * 1000.0;
    const TLinkHelperRuntimeWindow window(TLinkHelperIO::nowMs(),static_cast<uint64_t>(ceil(timeoutMs)));
    TLinkTaskExecutionContext *helperContext=[[TLinkTaskExecutionContext alloc] init];
    helperContext.cancellationToken=context.cancellationToken;
    helperContext.defaultTimeoutSeconds=context.defaultTimeoutSeconds;helperContext.defaultMaxOutputBytes=context.defaultMaxOutputBytes;
    helperContext.allowsAutomationForOwner=context.allowsAutomationForOwner;helperContext.didInjectTouchPayload=context.didInjectTouchPayload;
    const uint64_t nativeDeadline=TLinkNativeDeadline(timeoutMs/1000.0);
    TLinkNativeBudgetPtr helperBudget=parentBudget?std::make_shared<TLinkNativeBudget>(nativeDeadline,parentBudget):
        std::make_shared<TLinkNativeBudget>(context.cancellationToken?[context.cancellationToken nativeCancellation]:std::shared_ptr<TLinkNativeCancellation>{},nativeDeadline,
            context.defaultMaxOutputBytes?std::min<NSUInteger>(context.defaultMaxOutputBytes,1024*1024):1024*1024);
    [helperContext setNativeBudget:helperBudget];
    _taskContext=helperContext;
    helperContext.ownerSessionId=_helperSessionId ?: @"";helperContext.ownerRunId=_helperRunId ?: @"";helperContext.ownerRuntime=@"helper";
    TLinkautoJSCancelState *cancellationState=_cancelState;
    NSString *(^stopReason)(void)=^NSString *{
        if(cancellationState->aborted.load(std::memory_order_acquire)||[context.cancellationToken isCancelled])return @"JavaScript helper execution was stopped";
        if(window.expired(TLinkHelperIO::nowMs()))return [NSString stringWithFormat:@"JavaScript helper timed out after %.0f ms",timeoutMs];
        switch(helperBudget->reason()){
            case TLinkNativeStop::Cancelled:return @"JavaScript helper execution was stopped";
            case TLinkNativeStop::Deadline:return @"JavaScript helper caller deadline exceeded";
            case TLinkNativeStop::OutputLimit:return @"JavaScript helper caller output limit exceeded";
            case TLinkNativeStop::None:return nil;
        }
        return @"JavaScript helper caller is stopped";
    };
    int (^ioBudget)(int)=^int(int maximum){
        const int remaining=window.budget(TLinkHelperIO::nowMs(),maximum);
        return std::min(remaining,static_cast<int>(floor(helperBudget->remainingSeconds(static_cast<double>(remaining)/1000.0)*1000.0)));
    };
    void (^delay)(int)=^(int milliseconds){
        const TLinkHelperIO::Deadline end(TLinkHelperIO::nowMs(),milliseconds);
        while(!stopReason()){
            const int remaining=end.remaining(TLinkHelperIO::nowMs());if(!remaining)break;
            [NSThread sleepForTimeInterval:static_cast<double>(std::min(remaining,50))/1000.0];
        }
    };
    TLinkHelperStatusRecovery statusRecovery;
    TLinkHelperStatusRecovery *recovery=&statusRecovery;
    // The client invokes this synchronously; finally clears it before recovery dies.
    [helper setCancellationCheck:^BOOL{return stopReason()!=nil||recovery->expired(TLinkHelperIO::nowMs());}];
    BOOL useWait=false,negotiated=false;
    uint64_t previousSequence=0;
    NSString *lastStatusError=nil;
    BOOL ok = NO;
    NSString *failure = nil;
    @try {
        for (;;) { @autoreleasepool {
            failure=stopReason();if(failure)break;
            const int statusBudget=statusRecovery.begin(TLinkHelperIO::nowMs(),ioBudget(TLinkHelperStatusRecovery::AttemptMs));
            if(!statusBudget){failure=statusRecovery.expired(TLinkHelperIO::nowMs())?@"helper_status_recovery_timeout":(lastStatusError?:@"JavaScript helper caller deadline exceeded");break;}
            NSDictionary *status = [helper statusForSessionId:_helperSessionId timeoutMs:statusBudget];
            failure=stopReason();if(failure)break;
            if(statusRecovery.expired(TLinkHelperIO::nowMs())){failure=@"helper_status_recovery_timeout";break;}
            if (![status[@"ok"] boolValue]) {
                lastStatusError=TLinkHelperRuntimeErrorCode(status);
                const int pause=std::min(statusRecovery.retryDelay(TLinkHelperIO::nowMs()),ioBudget(TLinkHelperStatusRecovery::BackoffMs));
                if(TLinkHelperRuntimeRetryStatus(status)&&pause>0){delay(pause);continue;}
                failure = lastStatusError;
                break;
            }
            NSDictionary *statusResponse = status[@"response"];
            NSString *identityError = TLinkHelperRPCStatusError(statusResponse, helperInstanceId, _helperSessionId);
            if (identityError) { failure = identityError; break; }

            NSDictionary *statusPayload = [statusResponse[@"payload"] isKindOfClass:[NSDictionary class]] ? statusResponse[@"payload"] : @{};
            uint64_t sequence=0;
            const int capability=TLinkHelperRuntimeCursor(statusPayload,sequence);
            if(!negotiated){useWait=capability==1;negotiated=true;}
            if((capability<0)||(useWait&&(capability!=1||sequence<previousSequence))){failure=@"invalid_helper_change_cursor";break;}
            if(statusRecovery.expired(TLinkHelperIO::nowMs())){failure=@"helper_status_recovery_timeout";break;}
            if(useWait)previousSequence=sequence;
            statusRecovery.reset();lastStatusError=nil; // Only a validated snapshot ends an outage.
            BOOL responseFailed=false;
            NSString *state = [statusPayload[@"state"] isKindOfClass:[NSString class]] ? statusPayload[@"state"] : @"unknown";
            NSDictionary *nativeRPC = [statusPayload[@"nativeRPCRequest"] isKindOfClass:[NSDictionary class]] ? statusPayload[@"nativeRPCRequest"] : nil;
            if (nativeRPC) {
                failure=stopReason();if(failure)break;
                NSString *nativeRequestId = [nativeRPC[@"requestId"] isKindOfClass:[NSString class]] ? nativeRPC[@"requestId"] : @"";
                NSString *method = [nativeRPC[@"method"] isKindOfClass:[NSString class]] ? nativeRPC[@"method"] : @"";
                NSArray *arguments = [nativeRPC[@"arguments"] isKindOfClass:[NSArray class]] ? nativeRPC[@"arguments"] : @[];
                _helperRPCCount++;
                TLinkHelperRPCReplay::Decision decision;
                NSDictionary *result = TLinkHelperRPCDispatch(_helperNativeRPCReplay, nativeRequestId, method, arguments, ^NSDictionary *{
                    NSString *stopped=stopReason();if(stopped)return @{@"ok":@(false),@"error":stopped};
                    if(TLinkJSSDK::Touch::RPC::method(method)){
                        using namespace TLinkJSSDK::Touch;
                        if(!sdkV2||![TLinkautoJSHelperConfigSnapshot()[@"enabled"] boolValue])return reply(RPC::failure(Code::PermissionDenied));
                        if(![statusPayload[@"runId"] isEqual:helperContext.ownerRunId])return reply(RPC::failure(Code::OwnerMismatch));
                        if([method isEqual:RPC::effectMethod()]&&![state isEqual:@"running"])return reply(RPC::failure(Code::PermissionDenied));
                        NSDictionary *owner=RPC::identity(helperInstanceId,helperContext.ownerSessionId,helperContext.ownerRunId);
                        std::function<Code()> callerStop=[cancellationState,context,helperBudget,window]{
                            if(cancellationState->aborted.load(std::memory_order_acquire)||[context.cancellationToken isCancelled])return Code::Cancelled;
                            if(window.expired(TLinkHelperIO::nowMs()))return Code::Timeout;
                            switch(helperBudget->reason()){
                                case TLinkNativeStop::Cancelled:return Code::Cancelled;case TLinkNativeStop::Deadline:return Code::Timeout;
                                case TLinkNativeStop::OutputLimit:return Code::OutputLimit;case TLinkNativeStop::None:return Code::OK;
                            }return Code::Cancelled;
                        };
                        if([method isEqual:RPC::snapshotMethod()])return RPC::serve(method,arguments,owner,callerStop);
                        NSDictionary *body=nil;RPC::Window requestWindow;
                        if(!RPC::readRequest(method,arguments,owner,body,requestWindow))return reply(RPC::failure(Code::OwnerMismatch));
                        RPC::PeerWatch peer([callerStop,requestWindow,helperInstanceId,helperContext,nativeRequestId]{
                            @autoreleasepool {
                                try{@try{
                                    Code code=callerStop();if(code!=Code::OK)return code;
                                    if(![TLinkautoJSHelperConfigSnapshot()[@"enabled"] boolValue])return Code::PermissionDenied;
                                    const uint64_t now=TLinkHelperIO::nowMs();if(!requestWindow.live(now)||now>=requestWindow.executionEnd())return Code::Timeout;
                                    TLinkJSHelperClient *probe=[[TLinkJSHelperClient alloc] init];
                                    [probe setCancellationCheck:^BOOL{return callerStop()!=Code::OK;}];
                                    NSDictionary *status=[probe statusForSessionId:helperContext.ownerSessionId timeoutMs:100];
                                    code=callerStop();if(code!=Code::OK)return code;
                                    if(![status[@"ok"] boolValue])return Code::BackendUnavailable;
                                    NSDictionary *response=status[@"response"];
                                    if(TLinkHelperRPCStatusError(response,helperInstanceId,helperContext.ownerSessionId))return Code::OwnerMismatch;
                                    NSDictionary *payload=response[@"payload"];
                                    if(![payload[@"runId"] isEqual:helperContext.ownerRunId])return Code::OwnerMismatch;
                                    if(![payload[@"state"] isEqual:@"running"])return Code::Cancelled;
                                    if(![payload[@"nativeRPCRequest"][@"requestId"] isEqual:nativeRequestId])return Code::OwnerMismatch;
                                    return Code::OK;
                                }@catch(__unused NSException *exception){return Code::BackendUnavailable;}}
                                catch(...){return Code::BackendUnavailable;}
                            }
                        });
                        if(peer.status()!=Code::OK)return reply(RPC::failure(peer.status()));
                        return RPC::serve(method,arguments,owner,[callerStop,&peer]{const Code code=callerStop();return code==Code::OK?peer.status():code;});
                    }
                    NSDictionary *policy = TLinkautoJSHelperRPCPolicy(method, arguments, ^NSDictionary *{ return TLinkautoJSHelperConfigSnapshot(); });
                    if (![policy[@"allowed"] boolValue]) {
                        _helperBlockedRPCCount++;
                        return @{ @"ok": @(false), @"error": @"helper RPC method blocked by policy", @"method": method ?: @"", @"reason": policy[@"reason"] ?: @"blocked" };
                    }
                    stopped=stopReason();if(stopped)return @{@"ok":@(false),@"error":stopped};
                    return [self executeNativeRequest:method arguments:arguments];
                }, decision);
                if (decision == TLinkHelperRPCReplay::Decision::Replay) _helperDuplicateRPCCount++;
                else if (decision != TLinkHelperRPCReplay::Decision::Execute) _helperBlockedRPCCount++;
                NSLog(@"tlinkauto-helper-rpc: method=%@ id=%@ decision=%d ok=%d replayBytes=%lu identities=%lu", method, nativeRequestId,
                      (int)decision, [result[@"ok"] boolValue], (unsigned long)_helperNativeRPCReplay.bytes(), (unsigned long)_helperNativeRPCReplay.identities());
                failure=stopReason();if(failure)break;
                const int replyBudget=ioBudget(500);
                if(!replyBudget){failure=@"JavaScript helper caller deadline exceeded";break;}
                NSDictionary *ack=[helper sendNativeRPCResponse:result ?: @{} requestId:nativeRequestId sessionId:_helperSessionId timeoutMs:replyBudget];
                failure=stopReason();if(failure)break;
                responseFailed=![ack[@"ok"] boolValue];
                if(responseFailed){
                    NSString *code=TLinkHelperRuntimeErrorCode(ack);
                    if(!TLinkHelperRuntimeRetryWait(code)){failure=code;break;}
                }
            }
            id activeSession = statusPayload[@"activeSessionId"];
            if ([state isEqualToString:@"idle"] || (activeSession && activeSession != [NSNull null] && ![activeSession isEqual:_helperSessionId])) {
                failure = @"JavaScript helper session disappeared";
                break;
            }
            if ([statusPayload[@"runId"] isKindOfClass:[NSString class]]) _helperRunId = [statusPayload[@"runId"] copy];
            if ([statusPayload[@"consoleLogPath"] isKindOfClass:[NSString class]]) _helperConsoleLogPath = [statusPayload[@"consoleLogPath"] copy];
            if ([statusPayload[@"consoleLatestLogPath"] isKindOfClass:[NSString class]]) _helperConsoleLatestLogPath = [statusPayload[@"consoleLatestLogPath"] copy];
            if ([state isEqualToString:@"completed"]) {
                ok = YES;
                break;
            }
            if ([state isEqualToString:@"failed"] || [state isEqualToString:@"cancelled"] || [state isEqualToString:@"crashed"]) {
                failure = [statusPayload[@"lastError"] isKindOfClass:[NSString class]] && [statusPayload[@"lastError"] length] ? statusPayload[@"lastError"] : state;
                break;
            }
            if(!useWait||responseFailed){delay(responseFailed?100:200);continue;}
            const int waitBudget=ioBudget(1000);
            if(waitBudget<=TLinkHelperChangeWait::OutputReserveMs){delay(1);continue;}
            NSDictionary *hint=[helper waitForChangeAfterSequence:sequence sessionId:_helperSessionId waitMs:TLinkHelperChangeWait::MaxWaitMs timeoutMs:waitBudget];
            failure=stopReason();if(failure)break;
            if(![hint[@"ok"] boolValue]){
                NSString *code=TLinkHelperRuntimeErrorCode(hint);
                if([code isEqual:@"unsupported_command"]){useWait=false;delay(200);continue;}
                if(TLinkHelperRuntimeRetryWait(code)){delay(100);continue;}
                failure=code;break;
            }
            // Hints cannot advance the cursor or carry native effects. Always fetch fresh status.
            failure=TLinkHelperRuntimeHintError(hint[@"response"],sequence);if(failure)break;
        }}
    } @finally {
        [helper setCancellationCheck:nil];
        [helper setConnectionReuseEnabled:false];
        if(!ok){try {@try {[helper stopSessionId:_helperSessionId timeoutMs:250];} @catch(NSException *exception){(void)exception;}}catch(...){}}

        NSUInteger ownedFrameCount = 0;
        NSUInteger ownedImageCount = 0;
        os_unfair_lock_lock(&_handlesLock);
        ownedFrameCount = [_ownedFrameIds count];
        ownedImageCount = [_ownedImageIds count];
        os_unfair_lock_unlock(&_handlesLock);
        [self releaseOwnedHandles];
        _helperAutoReleasedFrameCount += ownedFrameCount;
        _helperAutoReleasedImageCount += ownedImageCount;
        NSLog(@"tlinkauto-helper-summary: session=%@ state=%@ rpc=%lu duplicate=%lu blocked=%lu autoReleasedFrames=%lu autoReleasedImages=%lu", _helperSessionId ?: @"", ok ? @"completed" : @"failed", (unsigned long)_helperRPCCount, (unsigned long)_helperDuplicateRPCCount, (unsigned long)_helperBlockedRPCCount, (unsigned long)_helperAutoReleasedFrameCount, (unsigned long)_helperAutoReleasedImageCount);
        _taskContext.ownerSessionId = nil;
        _taskContext.ownerRunId = nil;
        _taskContext.ownerRuntime = nil;
        _taskContext = nil;
        _helperNativeRPCReplay.clear();
        _helperRunning = NO;
        os_unfair_lock_lock(&_handlesLock);
        _helperSessionId = nil;
        os_unfair_lock_unlock(&_handlesLock);
    }
    if (!ok && error) {
        *error = [NSError errorWithDomain:@"com.tlinkauto.tlinkautosp" code:999 userInfo:@{NSLocalizedDescriptionKey:[NSString stringWithFormat:@"-1;;%@\r\n", failure ?: @"JavaScript helper execution failed"]}];
    }
    return ok;
}

// END helper runtime wait loop.

- (NSDictionary *)executeNativeRequest:(NSString *)method arguments:(NSArray *)arguments {
    if (_helperRunning && [method isEqualToString:TLinkJSNativeMethodReleaseAllFrames]) {
        NSUInteger released = [self releaseOwnedFramesOnly];
        _helperAutoReleasedFrameCount += released;
        return @{ @"ok": @YES, @"released": @(released), @"sessionScoped": @YES };
    }
    TLinkJSNativeRequest *request = [[TLinkJSNativeRequest alloc] initWithMethod:method arguments:arguments];
    TLinkTaskExecutionContext *ctx = _taskContext ?: [[TLinkTaskExecutionContext alloc] init];
    TLinkJSNativeResponse *response = [_bridge executeRequest:request context:ctx error:nil];
    if (response.ok) {
        return response.value ?: @{@"ok": @YES};
    } else {
        [self throwError:response.errorMessage ?: @"Native request failed"];
        return @{@"ok": @NO, @"error": response.errorMessage ?: @"Unknown error"};
    }
}

- (NSUInteger)helperRPCCount { return _helperRPCCount; }
- (NSUInteger)helperDuplicateRPCCount { return _helperDuplicateRPCCount; }
- (NSUInteger)helperBlockedRPCCount { return _helperBlockedRPCCount; }
- (NSUInteger)helperAutoReleasedFrameCount { return _helperAutoReleasedFrameCount; }
- (NSUInteger)helperAutoReleasedImageCount { return _helperAutoReleasedImageCount; }

- (NSUInteger)ownedFrameCount
{
    os_unfair_lock_lock(&_handlesLock);
    NSUInteger count = [_ownedFrameIds count];
    os_unfair_lock_unlock(&_handlesLock);
    return count;
}

- (NSUInteger)ownedImageCount
{
    os_unfair_lock_lock(&_handlesLock);
    NSUInteger count = [_ownedImageIds count];
    os_unfair_lock_unlock(&_handlesLock);
    return count;
}

- (BOOL)acceptingHandlesForDebug
{
    os_unfair_lock_lock(&_handlesLock);
    BOOL accepting = _acceptingHandles;
    os_unfair_lock_unlock(&_handlesLock);
    return accepting;
}

- (BOOL)helperRunningForDebug { return _helperRunning; }

- (BOOL)helperDefaultFallbackForDebug { return _lastHelperDefaultFallback; }

- (NSString *)helperDefaultFallbackReasonForDebug { return _lastHelperDefaultFallbackReason ?: @""; }


@end

@interface TLinkautoDeviceBridge ()
@property(nonatomic, strong) NSMutableDictionary<NSNumber *, TLinkJSFileHandle *> *openFileHandles;
@property(nonatomic, assign) NSUInteger nextOpenFileHandleId;
@end

@implementation TLinkautoDeviceBridge

- (instancetype)init
{
    self = [super init];
    if (self) {
        _openFileHandles = [NSMutableDictionary dictionary];
        _nextOpenFileHandleId = 1;
    }
    return self;
}

- (void)dealloc
{
    [self closeOpenFiles];
}

- (void)closeOpenFiles
{
    NSArray<TLinkJSFileHandle *> *handles = nil;
    @synchronized (self) {
        handles = [self.openFileHandles.allValues copy];
        [self.openFileHandles removeAllObjects];
    }
    for (TLinkJSFileHandle *handle in handles) [handle close];
}

- (NSDictionary *)resolvedOpenFilePath:(NSString *)relativePath writing:(BOOL)writing
{
    NSString *bundlePath = [[[self.runtime currentBundlePath] stringByStandardizingPath] stringByResolvingSymlinksInPath];
    if (![bundlePath isKindOfClass:[NSString class]] || bundlePath.length == 0) {
        return @{ @"ok": @NO, @"error": @"script_session_unavailable" };
    }
    if (![relativePath isKindOfClass:[NSString class]] || relativePath.length == 0) {
        return @{ @"ok": @NO, @"error": @"storage_missing_path" };
    }
    if ([relativePath hasPrefix:@"/"]) return @{ @"ok": @NO, @"error": @"storage_path_must_be_relative" };
    if ([relativePath rangeOfString:@"\0"].location != NSNotFound) return @{ @"ok": @NO, @"error": @"storage_path_contains_nul" };

    NSString *candidate = [[[bundlePath stringByAppendingPathComponent:relativePath] stringByStandardizingPath] stringByResolvingSymlinksInPath];
    NSString *prefix = [bundlePath hasSuffix:@"/"] ? bundlePath : [bundlePath stringByAppendingString:@"/"];
    if (![candidate hasPrefix:prefix]) return @{ @"ok": @NO, @"error": @"storage_path_outside_bundle" };
    if (writing) {
        NSString *name = [candidate lastPathComponent];
        if ([name isEqualToString:@"manifest.json"] || [name isEqualToString:@"info.plist"] ||
            [[[candidate pathExtension] lowercaseString] isEqualToString:@"js"]) {
            return @{ @"ok": @NO, @"error": @"storage_path_is_protected" };
        }
        NSError *mkdirError = nil;
        NSString *parent = [candidate stringByDeletingLastPathComponent];
        if (![[NSFileManager defaultManager] createDirectoryAtPath:parent
                                       withIntermediateDirectories:YES
                                                        attributes:nil
                                                             error:&mkdirError]) {
            return @{ @"ok": @NO, @"error": mkdirError.localizedDescription ?: @"create_parent_failed", @"path": candidate ?: @"" };
        }
    }
    return @{ @"ok": @YES, @"path": candidate ?: @"" };
}

- (NSDictionary *)runTask:(int)task payload:(NSString *)payload
{
    if (!self.runtime) return @{ @"ok": @NO, @"raw": @"1;;runtime_missing\r\n", @"parts": @[@"1", @"runtime_missing"] };
    if (task < 0 || task > 99) {
        [self.runtime throwError:@"runTask task code out of range"];
        return @{ @"ok": @NO, @"raw": @"1;;task_out_of_range\r\n", @"parts": @[@"1", @"task_out_of_range"] };
    }
    NSString *wire = [NSString stringWithFormat:@"%02d%@", task, TLinkautoJSSanitizePayload(payload)];
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodRawTask arguments:@[wire ?: @""]];
}

- (NSDictionary *)toast:(NSString *)message options:(NSDictionary *)options
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodToast arguments:@[message ?: @"", options ?: @{}]];
}

- (NSDictionary *)tap:(double)x y:(double)y
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodTap arguments:@[@(x), @(y)]];
}

- (NSDictionary *)swipe:(double)x1 y1:(double)y1 x2:(double)x2 y2:(double)y2 duration:(double)duration
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodSwipe arguments:@[@(x1), @(y1), @(x2), @(y2), @(duration)]];
}

- (NSDictionary *)longPress:(double)x y:(double)y duration:(double)duration
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodLongPress arguments:@[@(x), @(y), @(duration)]];
}

- (NSDictionary *)gesture:(NSArray *)points options:(NSDictionary *)options
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodGesture arguments:@[points ?: @[], options ?: @{}]];
}

- (NSDictionary *)zoom:(double)centerX centerY:(double)centerY startRadius:(double)startRadius endRadius:(double)endRadius options:(NSDictionary *)options
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodZoom
                                    arguments:@[@(centerX), @(centerY), @(startRadius), @(endRadius), options ?: @{}]];
}

- (NSDictionary *)pickColor:(double)x y:(double)y
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodPickColor arguments:@[@(x), @(y)]];
}

- (NSString *)defaultScreenshotPath
{
    NSString *dir = [self.runtime currentBundlePath];
    if (!dir || [dir length] == 0) {
        dir = @"/tmp";
    }
    NSString *name = [NSString stringWithFormat:@"screenshot_%@.png", TLinkautoJSSanitizeFileComponent([self.runtime runId])];
    return [dir stringByAppendingPathComponent:name];
}

- (NSDictionary *)screenshot
{
    return [self screenshotTo:[self defaultScreenshotPath]];
}

- (NSDictionary *)screenshotTo:(NSString *)path
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodScreenshotTo arguments:@[path ?: @""]];
}

- (NSDictionary *)screenshotRegion:(NSString *)path options:(NSDictionary *)options
{
    NSString *targetPath = ([path isKindOfClass:[NSString class]] && [path length] > 0) ? path : [self defaultScreenshotPath];
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodScreenshotRegion arguments:@[targetPath ?: @"", options ?: @{}]];
}

- (NSDictionary *)frontMostAppId
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodFrontMostAppId arguments:@[]];
}

- (NSDictionary *)orientation
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodOrientation arguments:@[]];
}

- (NSDictionary *)batch:(NSArray *)commands
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodBatch arguments:@[commands ?: @[]]];
}

- (NSDictionary *)captureFrame:(NSDictionary *)options
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodCaptureFrame arguments:@[options ?: @{}]];
}

- (NSDictionary *)releaseFrame:(int)frameId
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodReleaseFrame arguments:@[@(frameId)]];
}

- (NSDictionary *)releaseAllFrames
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodReleaseAllFrames arguments:@[]];
}

- (NSDictionary *)openImage:(NSString *)path
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodOpenImage arguments:@[path ?: @""]];
}

- (NSDictionary *)captureImage:(double)x y:(double)y width:(double)width height:(double)height
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodCaptureImage arguments:@[@(x), @(y), @(width), @(height)]];
}

- (NSDictionary *)releaseImage:(int)imageId
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodReleaseImage arguments:@[@(imageId)]];
}

- (NSDictionary *)framePickColor:(int)frameId x:(double)x y:(double)y options:(NSDictionary *)options
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodFramePickColor arguments:@[@(frameId), @(x), @(y), options ?: @{}]];
}

- (NSDictionary *)framePickColors:(int)frameId points:(NSArray *)points options:(NSDictionary *)options
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodFramePickColors arguments:@[@(frameId), points ?: @[], options ?: @{}]];
}

- (NSDictionary *)frameFindColor:(int)frameId options:(NSDictionary *)options
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodFrameFindColor arguments:@[@(frameId), options ?: @{}]];
}

- (NSDictionary *)frameIsColors:(int)frameId points:(NSArray *)points options:(NSDictionary *)options
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodFrameIsColors arguments:@[@(frameId), points ?: @[], options ?: @{}]];
}

- (NSDictionary *)frameFindMultiColor:(int)frameId points:(NSArray *)points options:(NSDictionary *)options
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodFrameFindMultiColor arguments:@[@(frameId), points ?: @[], options ?: @{}]];
}

- (NSDictionary *)findImageInFrame:(int)frameId imageId:(int)imageId options:(NSDictionary *)options
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodFindImageInFrame arguments:@[@(frameId), @(imageId), options ?: @{}]];
}

- (NSDictionary *)ocrLanguages
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodOcrLanguages arguments:@[]];
}

- (NSDictionary *)ocrFrame:(int)frameId options:(NSDictionary *)options
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodOcrFrame arguments:@[@(frameId), options ?: @{}]];
}

- (NSDictionary *)ocr:(NSDictionary *)options
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodOcr arguments:@[options ?: @{}]];
}

- (NSDictionary *)openApp:(NSString *)bundleId
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodOpenApp arguments:@[bundleId ?: @""]];
}

- (NSDictionary *)killApp:(NSString *)bundleId
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodKillApp arguments:@[bundleId ?: @""]];
}

- (NSDictionary *)appState:(NSString *)bundleId
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodAppState arguments:@[bundleId ?: @""]];
}

- (NSDictionary *)appInfo:(NSString *)bundleId
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodAppInfo arguments:@[bundleId ?: @""]];
}

- (NSDictionary *)appPid:(NSString *)bundleId
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodAppPid arguments:@[bundleId ?: @""]];
}

- (NSDictionary *)frontMostPid
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodFrontMostPid arguments:@[]];
}

- (NSDictionary *)appPaths:(NSString *)bundleId
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodAppPaths arguments:@[bundleId ?: @""]];
}

- (NSDictionary *)listBundles:(BOOL)withInfo
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodListBundles arguments:@[@(withInfo)]];
}

- (NSDictionary *)openUrl:(NSString *)url
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodOpenUrl arguments:@[url ?: @""]];
}

- (NSDictionary *)connectivityTask:(int)task enabledKey:(NSString *)enabledKey value:(NSNumber *)value
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodConnectivity arguments:@[@(task), enabledKey ?: @"enabled", value ?: [NSNull null]]];
}

- (NSDictionary *)wifi
{
    return [self connectivityTask:TASK_WIFI enabledKey:@"enabled" value:nil];
}

- (NSDictionary *)setWifi:(BOOL)enabled
{
    return [self connectivityTask:TASK_WIFI enabledKey:@"enabled" value:@(enabled)];
}

- (NSDictionary *)bluetooth
{
    return [self connectivityTask:TASK_BLUETOOTH enabledKey:@"enabled" value:nil];
}

- (NSDictionary *)setBluetooth:(BOOL)enabled
{
    return [self connectivityTask:TASK_BLUETOOTH enabledKey:@"enabled" value:@(enabled)];
}

- (NSDictionary *)airplaneMode
{
    return [self connectivityTask:TASK_AIRPLANE enabledKey:@"enabled" value:nil];
}

- (NSDictionary *)setAirplaneMode:(BOOL)enabled
{
    return [self connectivityTask:TASK_AIRPLANE enabledKey:@"enabled" value:@(enabled)];
}

- (NSDictionary *)cellularData
{
    return [self connectivityTask:TASK_CELLULAR_DATA enabledKey:@"enabled" value:nil];
}

- (NSDictionary *)setCellularData:(BOOL)enabled
{
    return [self connectivityTask:TASK_CELLULAR_DATA enabledKey:@"enabled" value:@(enabled)];
}

- (NSDictionary *)alert:(NSString *)title message:(NSString *)message duration:(int)duration
{
    NSString *safeTitle = TLinkautoJSSanitizeProtocolText(title ?: @"TLinkauto", 80);
    NSString *safeMessage = TLinkautoJSSanitizeProtocolText(message ?: @"", 300);
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodAlert arguments:@[safeTitle ?: @"TLinkauto", safeMessage ?: @"", @(duration)]];
}

- (NSDictionary *)dialog:(NSDictionary *)options
{
    NSString *title = TLinkautoJSSanitizeProtocolText(TLinkautoJSStringOption(options, @"title", @"TLinkauto"), 80);
    NSString *message = TLinkautoJSSanitizeProtocolText(TLinkautoJSStringOption(options, @"message", @""), 300);
    NSString *ok = TLinkautoJSSanitizeProtocolText(TLinkautoJSStringOption(options, @"ok", @"OK"), 40);
    NSString *cancel = TLinkautoJSSanitizeProtocolText(TLinkautoJSStringOption(options, @"cancel", @"Cancel"), 40);
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodDialog arguments:@[title ?: @"TLinkauto", message ?: @"", ok ?: @"OK", cancel ?: @"Cancel"]];
}

- (NSDictionary *)clearDialogValues
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodClearDialogValues arguments:@[]];
}

- (NSDictionary *)keyboardTask:(int)kind content:(NSString *)content
{
    NSString *safeContent = content ? TLinkautoJSSanitizeProtocolText(content, 2048) : nil;
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodKeyboard arguments:@[@(kind), safeContent ?: [NSNull null]]];
}

- (NSDictionary *)showKeyboard
{
    return [self keyboardTask:2 content:@"2"];
}

- (NSDictionary *)hideKeyboard
{
    return [self keyboardTask:2 content:@"1"];
}

- (NSDictionary *)pasteFromClipboard
{
    return [self keyboardTask:5 content:nil];
}

- (NSDictionary *)getClipboardText
{
    NSDictionary *result = [self keyboardTask:6 content:nil];
    NSArray *parts = result[@"parts"];
    if (![result[@"ok"] boolValue] || [parts count] < 2) return result;
    return TLinkautoJSResultByAdding(result, @{ @"text": TLinkautoJSSafeStringPart(parts, 1) });
}

- (NSDictionary *)setClipboardText:(NSString *)text
{
    return [self keyboardTask:7 content:(text ?: @"")];
}

- (NSDictionary *)setClipboardImage:(NSString *)path
{
    if ([path length] == 0) {
        [self.runtime throwError:@"setClipboardImage(path) requires a non-empty file path"];
        return @{ @"ok": @NO };
    }
    NSString *safePath = [path stringByReplacingOccurrencesOfString:@"\r" withString:@" "];
    safePath = [safePath stringByReplacingOccurrencesOfString:@"\n" withString:@" "];
    if ([safePath length] > 2048) safePath = [safePath substringToIndex:2048];
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodKeyboard arguments:@[@8, [NSString stringWithFormat:@"file;;%@", safePath]]];
}

- (NSDictionary *)insertText:(NSString *)text
{
    return [self keyboardTask:1 content:(text ?: @"")];
}

- (NSDictionary *)deleteCharacters:(int)count
{
    if (count <= 0) count = 1;
    if (count > 1024) count = 1024;
    return [self keyboardTask:4 content:[NSString stringWithFormat:@"%d", count]];
}

- (NSDictionary *)moveCursor:(int)offset
{
    if (offset > 1024) offset = 1024;
    if (offset < -1024) offset = -1024;
    return [self keyboardTask:3 content:[NSString stringWithFormat:@"%d", offset]];
}

- (NSDictionary *)hardwareKey:(NSString *)key action:(NSString *)action
{
    int keyType = TLinkautoJSHardwareKeyType(key);
    int keyAction = TLinkautoJSHardwareKeyAction(action);
    if (keyType <= 0 || keyAction < 0) {
        [self.runtime throwError:@"hardwareKey(key, action) supports key home/volume-up/volume-down/lock and action down/up"];
        return @{ @"ok": @NO };
    }
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodHardwareKey arguments:@[@(keyAction), @(keyType)]];
}

- (NSDictionary *)pressHardwareKey:(NSString *)key
{
    int keyType = TLinkautoJSHardwareKeyType(key);
    if (keyType <= 0) {
        [self.runtime throwError:@"pressHardwareKey(key) supports key home/volume-up/volume-down/lock"];
        return @{ @"ok": @NO };
    }
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodPressHardwareKey arguments:@[@(keyType)]];
}

- (NSDictionary *)keepAwake:(BOOL)enabled
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodKeepAwake arguments:@[@(enabled)]];
}

- (NSDictionary *)touchIndicator:(NSString *)action
{
    int value = TLinkautoJSTouchIndicatorAction(action);
    if (value < 0) {
        [self.runtime throwError:@"touchIndicator(action) supports show/hide/reload"];
        return @{ @"ok": @NO };
    }
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodTouchIndicator arguments:@[@(value)]];
}

- (NSDictionary *)pathTask:(int)task key:(NSString *)key
{
    if (task == TASK_ROOT_DIR) return [self.runtime executeNativeRequest:TLinkJSNativeMethodRootDir arguments:@[]];
    if (task == TASK_CURRENT_DIR) return [self.runtime executeNativeRequest:TLinkJSNativeMethodCurrentDir arguments:@[]];
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodBotPath arguments:@[]];
}

- (NSDictionary *)rootDir
{
    return [self pathTask:TASK_ROOT_DIR key:@"rootDir"];
}

- (NSDictionary *)currentDir
{
    return [self pathTask:TASK_CURRENT_DIR key:@"currentDir"];
}

- (NSDictionary *)botPath
{
    return [self pathTask:TASK_BOT_PATH key:@"botPath"];
}

- (NSDictionary *)runShell:(NSString *)command timeoutSeconds:(double)timeoutSeconds
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodRunShell arguments:@[command ?: @"", @(timeoutSeconds)]];
}

- (NSDictionary *)describeScreen:(NSDictionary *)options
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodDescribeScreen arguments:@[options?:@{}]];
}

- (NSDictionary *)screenGeometry:(NSDictionary *)options
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodScreenGeometry arguments:@[options?:@{}]];
}

- (NSDictionary *)systemStatus
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodSystemStatus arguments:@[]];
}

- (NSDictionary *)settings
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodSettings arguments:@[]];
}

// BEGIN A2b2 public local app-query methods.
- (NSDictionary *)appQueryFromURL:(JSValue *)url options:(JSValue *)options lookup:(BOOL)lookup
{
    id<TLinkAppQueryActor> actor=self.runtime;NSString *run=[self.appQueryRunId copy];
    if(!run.length||![actor running]||[actor isAborted]||![[actor runId] isEqual:run])return TLinkAppQueryFailure(@"app_query_cancelled");
    NSDictionary *request=TLinkAppQueryJSRequest(lookup,url,options);
    if(!request)return TLinkAppQueryFailure(@"app_query_invalid_request");
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodAppQuery arguments:@[request,run]];
}
- (NSDictionary *)listRunningApps:(JSValue *)options{return [self appQueryFromURL:nil options:options lookup:NO];}
- (NSDictionary *)canHandleURL:(JSValue *)url options:(JSValue *)options{return [self appQueryFromURL:url options:options lookup:YES];}
// END A2b2 public local app-query methods.

// BEGIN C1b local clipboard-info method.
- (NSDictionary *)clipboardInfo:(JSValue *)unused
{
    id<TLinkAppQueryActor> actor=self.runtime;NSString *run=[self.appQueryRunId copy];
    if(!run.length||![actor running]||[actor isAborted]||![[actor runId] isEqual:run])return TLinkClipboardInfoFailure(@"clipboard_info_cancelled");
    if(unused&&!unused.isUndefined&&!unused.isNull)return TLinkClipboardInfoFailure(@"clipboard_info_invalid_request");
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodClipboardInfo arguments:@[run]];
}
// END C1b local clipboard-info method.

- (NSDictionary *)info
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodInfo arguments:@[]];
}

- (NSDictionary *)batteryInfo
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodBatteryInfo arguments:@[]];
}

- (NSDictionary *)saveScreenshotToAlbum:(NSString *)path
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodSaveScreenshotToAlbum arguments:@[path ?: @""]];
}

- (NSDictionary *)clearScreenshotAlbum
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodClearScreenshotAlbum arguments:@[]];
}

- (NSDictionary *)matchTemplate:(NSString *)path options:(NSDictionary *)options
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodMatchTemplate arguments:@[path ?: @"", options ?: @{}]];
}

- (NSDictionary *)findColor:(NSDictionary *)options
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodFindColor arguments:@[options ?: @{}]];
}

- (NSDictionary *)isColors:(NSArray *)points options:(NSDictionary *)options
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodIsColors arguments:@[points ?: @[], options ?: @{}]];
}

- (NSDictionary *)findMultiColor:(NSArray *)points options:(NSDictionary *)options
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodFindMultiColor arguments:@[points ?: @[], options ?: @{}]];
}

- (NSDictionary *)setAutoLaunch:(NSString *)name script:(NSString *)script enabled:(BOOL)enabled
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodSetAutoLaunch arguments:@[name ?: @"", script ?: @"", @(enabled)]];
}

- (NSDictionary *)listAutoLaunch
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodListAutoLaunch arguments:@[]];
}

- (NSDictionary *)setTimer:(NSString *)name interval:(double)interval repeat:(BOOL)repeat script:(NSString *)script
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodSetTimer arguments:@[name ?: @"", @(interval), @(repeat), script ?: @""]];
}

- (NSDictionary *)removeTimer:(NSString *)name
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodRemoveTimer arguments:@[name ?: @""]];
}

- (NSDictionary *)readText:(NSString *)path
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodReadText arguments:@[path ?: @""]];
}

- (NSDictionary *)writeText:(NSString *)path text:(NSString *)text
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodWriteText arguments:@[path ?: @"", text ?: @""]];
}

- (NSDictionary *)decodedUITreeTask:(int)task request:(NSDictionary *)request
{
    NSDictionary *safeRequest = [request isKindOfClass:[NSDictionary class]] ? request : @{};
    NSString *payload = @"";
    if (task != TASK_UI_TREE_CAPABILITY || safeRequest.count > 0) {
        NSData *json = [NSJSONSerialization dataWithJSONObject:safeRequest options:0 error:nil];
        if (json.length == 0) return @{@"ok": @NO, @"error": @"ui_request_json_failed"};
        payload = [json base64EncodedStringWithOptions:0] ?: @"";
    }
    NSDictionary *transport = [self runTask:task payload:payload];
    if (![transport[@"ok"] boolValue]) return transport;
    NSArray *parts = [transport[@"parts"] isKindOfClass:[NSArray class]] ? transport[@"parts"] : @[];
    if (parts.count < 2) return TLinkautoJSResultByAdding(transport, @{@"ok": @NO, @"error": @"ui_response_missing"});
    NSData *decoded = [[NSData alloc] initWithBase64EncodedString:TLinkautoJSSafeStringPart(parts, 1) options:0];
    id object = decoded ? [NSJSONSerialization JSONObjectWithData:decoded options:0 error:nil] : nil;
    if (![object isKindOfClass:[NSDictionary class]]) {
        return TLinkautoJSResultByAdding(transport, @{@"ok": @NO, @"error": @"ui_response_json_invalid"});
    }
    return object;
}

- (NSDictionary *)uiTreeCapability
{
    return [self decodedUITreeTask:TASK_UI_TREE_CAPABILITY request:@{}];
}

- (NSDictionary *)uiTree:(NSDictionary *)options
{
    NSDictionary *safeOptions = [options isKindOfClass:[NSDictionary class]] ? options : @{};
    return [self decodedUITreeTask:TASK_UI_TREE_SNAPSHOT request:safeOptions];
}

- (NSDictionary *)uiFind:(NSDictionary *)selector
{
    if (![selector isKindOfClass:[NSDictionary class]]) return @{@"ok": @NO, @"error": @"ui_selector_invalid"};
    return [self decodedUITreeTask:TASK_UI_TREE_FIND request:selector];
}

- (NSDictionary *)uiAt:(double)x y:(double)y
{
    if (!isfinite(x) || !isfinite(y)) return @{@"ok": @NO, @"error": @"ui_hit_test_coordinates_invalid"};
    return [self decodedUITreeTask:TASK_UI_TREE_AT request:@{@"x": @(x), @"y": @(y)}];
}

- (NSDictionary *)tapElement:(NSDictionary *)selector
{
    if (![selector isKindOfClass:[NSDictionary class]]) return @{@"ok": @NO, @"error": @"ui_selector_invalid"};
    return [self decodedUITreeTask:TASK_UI_TREE_TAP request:selector];
}

- (JSValue *)openFile:(NSString *)path mode:(NSString *)mode
{
    JSContext *context = [JSContext currentContext];
    if (!context) return nil;

    NSString *openMode = mode.length > 0 ? mode : @"r";
    const auto modePlan=TLinkJSFilePrepareMode(openMode);
    if (!modePlan.valid()) {
        return [JSValue valueWithObject:@{@"ok": @NO, @"error": @"invalid_file_mode", @"mode": openMode}
                              inContext:context];
    }
    BOOL writing = modePlan.writing();
    NSDictionary *resolved = [self resolvedOpenFilePath:path writing:writing];
    if (![resolved[@"ok"] boolValue]) return [JSValue valueWithObject:resolved inContext:context];
    NSString *resolvedPath = resolved[@"path"] ?: @"";

    __block NSUInteger handleId = 0;
    @synchronized (self) {
        if (self.openFileHandles.count >= kTLinkautoJSMaxOpenFiles) {
            return [JSValue valueWithObject:@{@"ok": @NO, @"error": @"too_many_open_files", @"limit": @(kTLinkautoJSMaxOpenFiles)}
                                      inContext:context];
        }
        handleId = self.nextOpenFileHandleId++;
    }

    NSString *openError = nil;
    TLinkJSFileHandle *handle = [TLinkJSFileHandle openPath:resolvedPath
                                                      preparedMode:modePlan
                                                  handleId:handleId
                                          maxTransferBytes:(NSUInteger)kTLinkautoJSMaxStorageFileBytes
                                                     error:&openError];
    if (!handle) {
        return [JSValue valueWithObject:@{@"ok": @NO,
                                          @"error": openError ?: @"file_open_failed",
                                          @"path": resolvedPath,
                                          @"mode": openMode}
                              inContext:context];
    }
    @synchronized (self) {
        self.openFileHandles[@(handleId)] = handle;
    }
    __weak TLinkautoDeviceBridge *weakSelf = self;
    return TLinkJSFileHandleCreateJSObject(context, handle, ^(NSUInteger closedId) {
        TLinkautoDeviceBridge *strongSelf = weakSelf;
        if (!strongSelf) return;
        @synchronized (strongSelf) {
            [strongSelf.openFileHandles removeObjectForKey:@(closedId)];
        }
    });
}

- (NSDictionary *)readJSON:(NSString *)path
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodReadJSON arguments:@[path ?: @""]];
}

- (NSDictionary *)writeJSON:(NSString *)path value:(JSValue *)value
{
    id object = [value isKindOfClass:[JSValue class]] ? [value toObject] : value;
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodWriteJSON arguments:@[path ?: @"", object ?: [NSNull null]]];
}

- (NSDictionary *)fileExists:(NSString *)path
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodFileExists arguments:@[path ?: @""]];
}

- (NSDictionary *)deleteFile:(NSString *)path
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodDeleteFile arguments:@[path ?: @""]];
}

- (NSDictionary *)getScreenSize
{
    return [self.runtime executeNativeRequest:TLinkJSNativeMethodGetScreenSize arguments:@[]];
}

- (NSDictionary *)runtimeInfo
{
    BOOL watchdog = [self.runtime watchdogAvailable];
    NSDictionary *manifest = [self.runtime currentManifest];
    NSDictionary *helperConfig = TLinkautoJSHelperConfigSnapshot();
    NSString *manifestRuntimeLocation = [manifest[@"runtimeLocation"] isKindOfClass:[NSString class]] ? [manifest[@"runtimeLocation"] lowercaseString] : @"";
    id helperFlag = manifest[@"helperRuntimeEnabled"] ?: manifest[@"helper_runtime_enabled"];
    BOOL explicitInProcess = [manifestRuntimeLocation isEqualToString:@"in-process"] || [manifestRuntimeLocation isEqualToString:@"inprocess"];
    BOOL explicitHelper = [manifestRuntimeLocation isEqualToString:@"helper"];
    BOOL legacyHelperFlag = [helperFlag respondsToSelector:@selector(boolValue)] && [helperFlag boolValue];
    BOOL helperAllowed = [helperConfig[@"enabled"] boolValue];
    BOOL helperRuntimeDefault = [helperConfig[@"runtimeDefault"] boolValue];
    BOOL explicitHelperRequest = explicitInProcess ? NO : (explicitHelper || legacyHelperFlag);
    BOOL defaultHelperRequest = (!explicitInProcess && !explicitHelperRequest && helperRuntimeDefault);
    BOOL requestedHelper = explicitHelperRequest || (defaultHelperRequest && helperAllowed);
    NSString *effectiveLocation = requestedHelper ? @"helper" : @"in-process";
    if ([self.runtime helperDefaultFallbackForDebug]) effectiveLocation = @"in-process";
    NSMutableDictionary *info = [@{
        @"engine": @"JavaScriptCore",
        @"apiVersion": @1,
        @"manifestApiVersion": [manifest[@"apiVersion"] respondsToSelector:@selector(intValue)] ? manifest[@"apiVersion"] : @1,
        @"manifestRuntime": [manifest[@"runtime"] isKindOfClass:[NSString class]] ? manifest[@"runtime"] : @"javascriptcore",
        @"manifestEntry": [manifest[@"entry"] isKindOfClass:[NSString class]] ? manifest[@"entry"] : @"",
        @"manifestCoordinateSpace": [manifest[@"coordinateSpace"] isKindOfClass:[NSString class]] ? manifest[@"coordinateSpace"] : @"native-pixels",
        @"jit": @"unknown",
        @"watchdog": watchdog ? @"private-api" : @"unavailable",
        @"watchdogIntervalMs": @(watchdog ? (int)(kTLinkautoJSWatchdogInterval * 1000.0) : 0),
        @"hardJsCancellation": @(watchdog),
        @"cooperativeCancellation": @YES,
        @"autoReleaseHandles": @YES,
        @"storageLocal": @YES,
        @"fileHandleAPI": @YES,
        @"fileHandleModes": @[@"r", @"rb", @"r+", @"rb+", @"w", @"wb", @"w+", @"wb+", @"a", @"ab", @"a+", @"ab+"],
        @"maxOpenFiles": @(kTLinkautoJSMaxOpenFiles),
        @"maxFileTransferBytes": @(kTLinkautoJSMaxStorageFileBytes),
        @"systemStatusAPI": @([effectiveLocation isEqualToString:@"in-process"]),
        @"systemStatusSchema": @"system_status_v1",
        @"settingsAPI": @([effectiveLocation isEqualToString:@"in-process"]),
        @"settingsSchema": @"device_settings_v1",
        @"settingsWriteSupported": @NO,
        @"appQueries": TLinkAppQueryCapabilities([effectiveLocation isEqualToString:@"in-process"]), // A2b2 API presence, not provider qualification.
        @"clipboardInfo": TLinkClipboardInfoCapabilities([effectiveLocation isEqualToString:@"in-process"]), // C1b API exists, access stays closed.
        @"describeScreenSchema": @"screen_describe_v1",
        @"describeScreenAPI": @([effectiveLocation isEqualToString:@"in-process"]),
        @"screenGeometryAPI": @([effectiveLocation isEqualToString:@"in-process"]),
        @"screenGeometrySchema": @"screen_geometry_v2",
        @"screenGeometryUIMapping": @"unsupported",
        @"frameHandleRPC": @YES,
        @"imageHandleRPC": @YES,
        @"ocrRPC": @YES,
        @"uiTreeAPI": @YES,
        @"uiTreeSchema": @"ui_snapshot_v1",
        @"uiTreeBackend": @"axruntime_numeric_v1",
        @"runtimeLocation": effectiveLocation ?: @"in-process",
        @"effectiveRuntimeLocation": effectiveLocation ?: @"in-process",
        @"helperRequested": @(requestedHelper),
        @"helperExplicitRequested": @(explicitHelperRequest),
        @"helperDefaultRequested": @(defaultHelperRequest),
        @"helperDefaultFallback": @([self.runtime helperDefaultFallbackForDebug]),
        @"helperDefaultFallbackReason": [self.runtime helperDefaultFallbackReasonForDebug] ?: @"",
        @"helperAllowed": @(helperAllowed),
        @"helperConfigPath": kTLinkautoJSHelperConfigPath ?: @"",
        @"helperConfigError": helperConfig[@"error"] ?: @"",
        @"helperConfigValid": helperConfig[@"configValid"] ?: @NO,
        @"helperRuntimeEnabled": helperConfig[@"enabled"] ?: @NO,
        @"helperRuntimeDefault": helperConfig[@"runtimeDefault"] ?: @NO,
        @"helperAllowAdminRPC": helperConfig[@"allowAdminRPC"] ?: @NO,
        @"runId": [self.runtime runId] ?: @"",
        @"consoleLogPath": [self.runtime currentConsoleLogPath] ?: @"",
        @"consoleLatestLogPath": [self.runtime currentConsoleLatestLogPath] ?: @"",
    } mutableCopy];

    info[@"helperRpcCount"] = @([self.runtime helperRPCCount]);
    info[@"helperDuplicateRpcCount"] = @([self.runtime helperDuplicateRPCCount]);
    info[@"helperBlockedRpcCount"] = @([self.runtime helperBlockedRPCCount]);
    info[@"helperAutoReleasedFrameCount"] = @([self.runtime helperAutoReleasedFrameCount]);
    info[@"helperAutoReleasedImageCount"] = @([self.runtime helperAutoReleasedImageCount]);

    info[@"ownedFrameCount"] = @([self.runtime ownedFrameCount]);
    info[@"ownedImageCount"] = @([self.runtime ownedImageCount]);
    info[@"acceptingHandles"] = @([self.runtime acceptingHandlesForDebug]);
    info[@"helperRunning"] = @([self.runtime helperRunningForDebug]);

    TLinkJSHelperClient *helper = [[TLinkJSHelperClient alloc] init];
    NSDictionary *handshake = [helper handshakeWithTimeoutMs:250];
    BOOL helperReachable = [handshake[@"ok"] boolValue];
    info[@"helperReachable"] = @(helperReachable);
    if (helperReachable) {
        NSDictionary *response = handshake[@"response"];
        NSDictionary *payload = [response[@"payload"] isKindOfClass:[NSDictionary class]] ? response[@"payload"] : @{};
        info[@"helperProtocolVersion"] = response[@"protocolVersion"] ?: @"";
        info[@"helperInstanceId"] = response[@"helperInstanceId"] ?: @"";
        info[@"helperVersion"] = payload[@"helperVersion"] ?: @"";
        info[@"helperPid"] = payload[@"pid"] ?: @0;
        info[@"helperState"] = payload[@"state"] ?: @"unknown";
        info[@"helperCapabilities"] = [payload[@"capabilities"] isKindOfClass:[NSDictionary class]] ? payload[@"capabilities"] : @{};
    } else {
        info[@"helperError"] = handshake[@"error"] ?: @"unreachable";
    }
    return info;
}

@end
