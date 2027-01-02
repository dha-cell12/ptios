#import <Foundation/Foundation.h>
#import <UIKit/UIKit.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <CoreFoundation/CoreFoundation.h>

#include "TouchInjector.h"
#include "../../shared/TLinkTouchInputBroker.h"
#include "../../shared/jsruntime/TLinkJSTouchNative.h"
#import "../../shared/TLinkLicenseVerifier.h"

// ---------------------------------------------------------------------------
// POC touch injector
//
// This is a trimmed-down standalone version of the original pccontrol Touch.xm,
// adapted to run inside a normal TrollStore app process (NOT inside SpringBoard).
//
// Multiple dispatch variants are compiled in and selectable at runtime so we
// can determine which IOHID client type, if any, can inject touches on iOS 15-16:
//
//   Variant A: IOHIDEventSystemClientCreate
//   Variant B: IOHIDEventSystemClientCreateWithType(Passive=2) [was Admin=0]
//   Variant C: IOHIDEventSystemClientCreateWithType(Monitor=1)
//   Variant D: IOHIDEventSystemClientCreateWithType(Passive=2)
//
// Set the variant via the env var POC_DISPATCH_VARIANT (0..3) or the in-app
// toggle. Default is A.
// ---------------------------------------------------------------------------

#define MAX_FINGER_INDEX kTLinkTouchMaxFingerCount

#define NOT_VALID 0
#define VALID 1
#define VALID_AT_NEXT_APPEND 2

#define EVENT_VALID_INDEX 0
#define EVENT_TYPE_INDEX 1
#define EVENT_X_INDEX 2
#define EVENT_Y_INDEX 3

// Variant B needs IOHIDEventSystemClientCreateWithType, which isn't in the
// copied headers. Declare it here. The client type enum value 0 corresponds to
// kIOHIDEventSystemClientTypeAdmin on the platforms we care about; 1 = Monitor,
// 2 = Passive. We try Passive for variant B.
extern "C" {
    IOHIDEventSystemClientRef IOHIDEventSystemClientCreateWithType(CFAllocatorRef allocator,
                                                                   int clientType,
                                                                   CFDictionaryRef attributes);
}

#define POC_HID_CLIENT_TYPE_ADMIN   0
#define POC_HID_CLIENT_TYPE_MONITOR 1
#define POC_HID_CLIENT_TYPE_PASSIVE 2

static CGFloat sScreenWidth = 0;
static CGFloat sScreenHeight = 0;

static unsigned long long sSenderID = 0x0;
static int sDispatchVariant = 0; // 0=A Create, 1=B Admin, 2=C Monitor, 3=D Passive

static IOHIDEventSystemClientRef sSenderIDClient = NULL;

// valid type x y
static int sEventsToAppend[MAX_FINGER_INDEX][4];

// ---------------------------------------------------------------------------
// Logging: NSLog mirror + sandbox file log (Documents/poc_touch.log)
// ---------------------------------------------------------------------------
static NSString *POCLogFilePath(void)
{
    NSArray *paths = NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES);
    NSString *dir = paths.firstObject ?: NSTemporaryDirectory();
    return [dir stringByAppendingPathComponent:@"poc_touch.log"];
}

#include "TLinkProductionLog.inc"

// ---------------------------------------------------------------------------
// senderID persistence (sandbox Documents/senderid.plist)
// ---------------------------------------------------------------------------
static NSString *POCSenderIDPlistPath(void)
{
    NSArray *paths = NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES);
    NSString *dir = paths.firstObject ?: NSTemporaryDirectory();
    return [dir stringByAppendingPathComponent:@"senderid.plist"];
}

static NSString *POCSharedRuntimePath(void)
{
    NSURL *url = [[NSFileManager defaultManager]
        containerURLForSecurityApplicationGroupIdentifier:@"group.com.poc.trollstore.touch"];
    NSString *dir = url ? [url path] : @"/var/mobile/Library/TouchPOCShared";
    [[NSFileManager defaultManager] createDirectoryAtPath:dir
                              withIntermediateDirectories:YES
                                               attributes:nil
                                                    error:nil];
    return [dir stringByAppendingPathComponent:@"runtime.plist"];
}

static void POCWriteRuntimeState(void)
{
    NSDictionary *dict = @{
        @"width":    @((double)sScreenWidth),
        @"height":   @((double)sScreenHeight),
        @"senderID": @((unsigned long long)sSenderID),
        @"variant":  @((int)sDispatchVariant),
    };
    NSString *path = POCSharedRuntimePath();
    BOOL ok = [dict writeToFile:path atomically:YES];
    POCLogf("runtime state write ok=%d w=%.0f h=%.0f sid=0x%llx var=%d",
            ok ? 1 : 0,
            (double)sScreenWidth, (double)sScreenHeight,
            (unsigned long long)sSenderID, (int)sDispatchVariant);
}

static void POCStopSenderIDCallback(void)
{
    if (sSenderIDClient == NULL) return;
    IOHIDEventSystemClientUnregisterEventCallback(sSenderIDClient);
    IOHIDEventSystemClientUnscheduleWithRunLoop(sSenderIDClient, CFRunLoopGetMain(), kCFRunLoopDefaultMode);
    CFRelease(sSenderIDClient);
    sSenderIDClient = NULL;
    POCLogf("senderID callback unregistered");
}

static void POCSenderIDCallback(void *target, void *refcon, IOHIDServiceRef service, IOHIDEventRef event)
{
    (void)target; (void)refcon; (void)service;
    if (IOHIDEventGetType(event) != kIOHIDEventTypeDigitizer) return;
    if (sSenderID != 0x0) return;

    unsigned long long captured = IOHIDEventGetSenderID(event);
    if (captured == 0x0) return;
    {TLinkJSSDK::Touch::InputBroker::Configuration update(TLinkJSSDK::Touch::processInputBroker());
        if(!update)return;sSenderID = captured;}

    NSInteger currentTime = [[NSDate date] timeIntervalSince1970];
    NSInteger uptime = [NSProcessInfo processInfo].systemUptime;
    NSInteger rebootTime = currentTime - uptime;
    NSDictionary *dict = @{@"lastReboot": @(rebootTime), @"senderID": @(sSenderID)};
    [dict writeToFile:POCSenderIDPlistPath() atomically:YES];

    POCLogf("captured senderID=%llX", sSenderID);
    POCWriteRuntimeState();
    dispatch_async(dispatch_get_main_queue(), ^{ POCStopSenderIDCallback(); });
}

static void POCStartSenderIDCallback(void)
{
    dispatch_async(dispatch_get_main_queue(), ^{
        if (sSenderIDClient != NULL) return;
        sSenderIDClient = IOHIDEventSystemClientCreate(kCFAllocatorDefault);
        if (sSenderIDClient == NULL) {
            POCLogf("senderID: failed to create IOHIDEventSystemClient");
            return;
        }
        IOHIDEventSystemClientScheduleWithRunLoop(sSenderIDClient, CFRunLoopGetMain(), kCFRunLoopDefaultMode);
        IOHIDEventSystemClientRegisterEventCallback(sSenderIDClient,
                                                    (IOHIDEventSystemClientEventCallback)POCSenderIDCallback,
                                                    NULL, NULL);
        POCLogf("senderID: callback scheduled on main runloop");
    });
}

static void POCInitSenderID(void)
{
    NSString *plistPath = POCSenderIDPlistPath();
    if ([[NSFileManager defaultManager] fileExistsAtPath:plistPath]) {
        NSInteger currentTime = [[NSDate date] timeIntervalSince1970];
        NSInteger uptime = [NSProcessInfo processInfo].systemUptime;
        NSInteger thisReboot = currentTime - uptime;
        NSDictionary *data = [NSDictionary dictionaryWithContentsOfFile:plistPath];
        NSInteger lastReboot = [data[@"lastReboot"] longValue];
        if (labs(lastReboot - thisReboot) <= 3) {
            {TLinkJSSDK::Touch::InputBroker::Configuration update(TLinkJSSDK::Touch::processInputBroker());
                if(!update)return;sSenderID = [data[@"senderID"] longLongValue];}
            POCLogf("loaded senderID from file: %llX", sSenderID);
            return;
        }
    }
    POCLogf("senderID not cached; starting capture callback");
    POCStartSenderIDCallback();
}

// ---------------------------------------------------------------------------
// Event construction (identical geometry to the original Touch.xm)
// ---------------------------------------------------------------------------
static IOHIDEventRef POCChildDown(int index, float x, float y)
{
    IOHIDEventRef child = IOHIDEventCreateDigitizerFingerEvent(kCFAllocatorDefault, mach_absolute_time(), index, 3, 3,
                                                               x / sScreenWidth, y / sScreenHeight,
                                                               0.0f, 0.0f, 0.0f, 1, 1, 0);
    if (!child) return NULL;
    IOHIDEventSetFloatValue(child, 0xb0014, 0.04f);
    IOHIDEventSetFloatValue(child, 0xb0015, 0.04f);
    return child;
}

static IOHIDEventRef POCChildMove(int index, float x, float y)
{
    IOHIDEventRef child = IOHIDEventCreateDigitizerFingerEvent(kCFAllocatorDefault, mach_absolute_time(), index, 3, 4,
                                                               x / sScreenWidth, y / sScreenHeight,
                                                               0.0f, 0.0f, 0.0f, 1, 1, 0);
    if (!child) return NULL;
    IOHIDEventSetFloatValue(child, 0xb0014, 0.04f);
    IOHIDEventSetFloatValue(child, 0xb0015, 0.04f);
    return child;
}

static IOHIDEventRef POCChildUp(int index, float x, float y)
{
    IOHIDEventRef child = IOHIDEventCreateDigitizerFingerEvent(kCFAllocatorDefault, mach_absolute_time(), index, 3, 2,
                                                               x / sScreenWidth, y / sScreenHeight,
                                                               0.0f, 0.0f, 0.0f, 0, 0, 0);
    if (!child) return NULL;
    IOHIDEventSetFloatValue(child, 0xb0014, 0.04f);
    IOHIDEventSetFloatValue(child, 0xb0015, 0.04f);
    return child;
}

static bool POCAppendChild(IOHIDEventRef parent, int type, int index, float x, float y)
{
    IOHIDEventRef child = NULL;
    switch (type)
    {
        case POC_TOUCH_MOVE:
            child = POCChildMove(index, x, y);
            break;
        case POC_TOUCH_DOWN:
            child = POCChildDown(index, x, y);
            break;
        case POC_TOUCH_UP:
            child = POCChildUp(index, x, y);
            break;
        default:
            return false;
    }
    if (!child) return false;
    IOHIDEventAppendEvent(parent, child);
    CFRelease(child); // Append retains the child; balance our Create-rule ownership.
    return true;
}

// ---------------------------------------------------------------------------
// Dispatch (the go/no-go core)
// ---------------------------------------------------------------------------
static const char *POCDispatchVariantName(int variant)
{
    switch (variant) {
        case 0: return "A Create";
        case 1: return "B CreateWithType(Admin=0)";
        case 2: return "C CreateWithType(Monitor=1)";
        case 3: return "D CreateWithType(Passive=2)";
        default: return "Unknown";
    }
}

static IOHIDEventSystemClientRef POCDispatchClient(void)
{
    static IOHIDEventSystemClientRef clients[4] = { NULL, NULL, NULL, NULL };
    int variant = sDispatchVariant;
    if (variant < 0 || variant > 3) variant = 0;

    if (clients[variant]) return clients[variant];

    switch (variant) {
        case 0:
            clients[variant] = IOHIDEventSystemClientCreate(kCFAllocatorDefault);
            break;
        case 1:
            // Variant B = Passive HID client (type 2).
            // Background: user-land apps cannot dispatch events through an Admin
            // client (type 0). On iOS 15-16, creating an Admin client from a
            // TrollStore app installs a monitor that swallows touches before
            // UIKit can dispatch them, and CreateWithType(Admin) does not
            // actually inject events back into the system. Passive is the
            // correct type for user-land dispatch when the process holds the
            // com.apple.private.hid.client.event-dispatch entitlement.
            clients[variant] = IOHIDEventSystemClientCreateWithType(kCFAllocatorDefault,
                                                                     POC_HID_CLIENT_TYPE_PASSIVE,
                                                                     NULL);
            break;
        case 2:
            clients[variant] = IOHIDEventSystemClientCreateWithType(kCFAllocatorDefault,
                                                                     POC_HID_CLIENT_TYPE_MONITOR,
                                                                     NULL);
            break;
        case 3:
            clients[variant] = IOHIDEventSystemClientCreateWithType(kCFAllocatorDefault,
                                                                     POC_HID_CLIENT_TYPE_PASSIVE,
                                                                     NULL);
            break;
    }

    POCLogf("variant %d (%s): client -> %p", variant, POCDispatchVariantName(variant), (void *)clients[variant]);
    return clients[variant];
}

static TLinkJSSDK::Touch::Delivery POCPostSDKEvent(IOHIDEventRef event)
{
    if(!event)return TLinkJSSDK::Touch::Delivery::Rejected;
    IOHIDEventSystemClientRef client = POCDispatchClient();
    if (!client) {
        POCLogf("dispatch client is NULL; cannot post event");
        return TLinkJSSDK::Touch::Delivery::Rejected;
    }
    if (sSenderID != 0) {
        IOHIDEventSetSenderID(event, sSenderID);
    } else {
        static CFAbsoluteTime lastWarn = 0;
        CFAbsoluteTime now = CFAbsoluteTimeGetCurrent();
        if (now - lastWarn > 5.0) {
            lastWarn = now;
            POCLogf("dispatching without senderID (screen=%.0fx%.0f variant=%d)",
                    sScreenWidth, sScreenHeight, sDispatchVariant);
        }
    }
    if(!TLinkJSSDK::Touch::permitDispatch())return TLinkJSSDK::Touch::Delivery::Rejected;
    if(!TLinkJSSDK::Touch::permitDispatch())return TLinkJSSDK::Touch::Delivery::Rejected;
    IOHIDEventSystemClientDispatchEvent(client, event);
    return TLinkJSSDK::Touch::Delivery::Accepted;
}

static void POCPostEvent(IOHIDEventRef event){(void)POCPostSDKEvent(event);}

// ---------------------------------------------------------------------------
// Frame injection, shared by numeric calls and legacy task-10 wire parsing.
// ---------------------------------------------------------------------------
bool POCPerformTouchFrame(const TLinkTouchPoint *points, int touchCount)
{
    if (!TLinkValidateTouchFrame(points, touchCount)) return false;
    TLinkJSSDK::Touch::InputBroker::Frame input(TLinkJSSDK::Touch::processInputBroker(), points, touchCount);
    if (!input) return false;

    IOHIDEventRef parent = IOHIDEventCreateDigitizerEvent(kCFAllocatorDefault, mach_absolute_time(), 3, 99, 1, 0, 0, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 0, 0);
    if (!parent) return false;
    IOHIDEventSetIntegerValue(parent, 0xb0019, 1);
    IOHIDEventSetIntegerValue(parent, 0x4, 1);

    // Commit active-finger state only after the entire parent has been built successfully.
    int nextEventsToAppend[MAX_FINGER_INDEX][4];
    memcpy(nextEventsToAppend, sEventsToAppend, sizeof(nextEventsToAppend));
    for (int i = 0; i < touchCount; i++)
    {
        const TLinkTouchPoint &point = points[i];
        if (!POCAppendChild(parent, point.type, point.index, (float)point.x, (float)point.y)) {
            CFRelease(parent);
            return false;
        }
        int *next = nextEventsToAppend[point.index];
        if (point.type == POC_TOUCH_UP) {
            next[EVENT_VALID_INDEX] = NOT_VALID;
        } else {
            next[EVENT_VALID_INDEX] = VALID_AT_NEXT_APPEND;
            next[EVENT_TYPE_INDEX] = point.type;
            next[EVENT_X_INDEX] = point.x;
            next[EVENT_Y_INDEX] = point.y;
        }
    }

    for (int i = 0; i < MAX_FINGER_INDEX; i++)
    {
        int *next = nextEventsToAppend[i];
        if (next[EVENT_VALID_INDEX] == VALID) {
            if (!POCAppendChild(parent, next[EVENT_TYPE_INDEX], i, (float)next[EVENT_X_INDEX], (float)next[EVENT_Y_INDEX])) {
                CFRelease(parent);
                return false;
            }
        } else if (next[EVENT_VALID_INDEX] == VALID_AT_NEXT_APPEND) {
            next[EVENT_VALID_INDEX] = VALID;
        }
    }

    IOHIDEventSetIntegerValue(parent, 0xb0007, 0x23);
    IOHIDEventSetIntegerValue(parent, 0xb0008, 0x1);
    IOHIDEventSetIntegerValue(parent, 0xb0009, 0x1);
    const bool sdk=TLinkJSSDK::Touch::inputClaim().broker!=nullptr;
    if(!sdk)memcpy(sEventsToAppend, nextEventsToAppend, sizeof(sEventsToAppend));
    input.dispatching();
    auto parentRetirement=TLinkJSSDK::Touch::retireDispatch([parent]{CFRelease(parent);});
    if(sdk){
        const auto delivery=POCPostSDKEvent(parent);
        TLinkJSSDK::Touch::recordDispatch(delivery);
        if(delivery!=TLinkJSSDK::Touch::Delivery::Accepted){
            if(delivery==TLinkJSSDK::Touch::Delivery::Rejected)input.notDispatched();
            return false;
        }
        memcpy(sEventsToAppend, nextEventsToAppend, sizeof(sEventsToAppend));
    }else POCPostEvent(parent);
    parentRetirement.disarm();
    CFRelease(parent);
    input.commit();
    return true;
}

bool POCPerformTouchFromRawData(const unsigned char *eventData, size_t eventDataLength)
{
    TLinkTouchPoint points[kTLinkTouchMaxCount];
    int touchCount = 0;
    return TLinkParseTouchPayload(eventData, eventDataLength, points, &touchCount) &&
        POCPerformTouchFrame(points, touchCount);
}

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------
static void POCReadScreenSize(void)
{
    CGFloat scale = [[UIScreen mainScreen] scale];
    CGFloat w = [UIScreen mainScreen].bounds.size.width * scale;
    CGFloat h = [UIScreen mainScreen].bounds.size.height * scale;
    {TLinkJSSDK::Touch::InputBroker::Configuration update(TLinkJSSDK::Touch::processInputBroker());
        if(!update)return;sScreenWidth = (w < h ? w : h);sScreenHeight = (w > h ? w : h);}
    POCLogf("screen size = %.0f x %.0f (scale %.1f)", sScreenWidth, sScreenHeight, scale);
}

void POCTouchInit(void)
{
    const char *envVariant = getenv("POC_DISPATCH_VARIANT");
    if (envVariant && envVariant[0] >= '0' && envVariant[0] <= '3') {
        TLinkJSSDK::Touch::InputBroker::Configuration update(TLinkJSSDK::Touch::processInputBroker());
        if(update)sDispatchVariant = envVariant[0] - '0';
    }
    POCReadScreenSize();
    POCInitSenderID();
    using namespace TLinkJSSDK::Touch;
    installNativeEndpoint(numericEndpoint(NativePlatform::TrollStore,[]{
        NSString *error=nil;
        return TLinkLicenseFeatureAllowed(@"script",&error)&&TLinkLicenseFeatureAllowed(@"automation",&error)?Code::OK:Code::LicenseRequired;
    },[](double &w,double &h){
        InputBroker::Configuration snapshot(processInputBroker(),false);if(!snapshot)return false;
        w=sScreenWidth;h=sScreenHeight;return true;
    },POCPerformTouchFrame,RasterBasis::FixedUIKitRenderPixels));
    POCWriteRuntimeState();
    POCLogf("POCTouchInit done (variant=%d)", sDispatchVariant);
}

void POCSetDispatchVariant(int variant)
{
    if (variant < 0 || variant > 3) variant = 0;
    bool changed=false;
    {TLinkJSSDK::Touch::InputBroker::Configuration update(TLinkJSSDK::Touch::processInputBroker());
        if(update){sDispatchVariant=variant;changed=true;}}
    if(!changed){POCLogf("SDK input active; dispatch variant unchanged");return;}
    POCLogf("dispatch variant set to %d (%s)", sDispatchVariant, POCDispatchVariantName(sDispatchVariant));
    POCWriteRuntimeState();
}

void POCSelfTestTapAtPoint(double xPoint, double yPoint)
{
    CGFloat scale = [[UIScreen mainScreen] scale];
    int xPx = (int)lround(xPoint * scale);
    int yPx = (int)lround(yPoint * scale);

    // Build legacy task-10 payload body (without the "10" prefix):
    //   count(1) + [type(1) index(2) x(5) y(5)] per finger, x/y are *10 fixed.
    char down[64];
    char up[64];
    snprintf(down, sizeof(down), "1%d01%05d%05d", POC_TOUCH_DOWN, xPx * 10, yPx * 10);
    snprintf(up,   sizeof(up),   "1%d01%05d%05d", POC_TOUCH_UP,   xPx * 10, yPx * 10);

    POCLogf("self-test tap at (%.0f,%.0f)pt -> (%d,%d)px down=%s up=%s",
            xPoint, yPoint, xPx, yPx, down, up);

    POCPerformTouchFromRawData((const unsigned char *)down, strlen(down));
    usleep(60000);
    POCPerformTouchFromRawData((const unsigned char *)up, strlen(up));
}

unsigned long long POCTouchCurrentSenderID(void) { return sSenderID; }
int POCTouchDispatchVariant(void) { return sDispatchVariant; }
