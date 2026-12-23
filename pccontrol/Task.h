#ifndef TASK_H
#define TASK_H

#import <Foundation/Foundation.h>

#define TASK_PERFORM_TOUCH 10
#define TASK_PROCESS_BRING_FOREGROUND 11
#define TASK_SHOW_ALERT_BOX 12
#define TASK_RUN_SHELL 13
#define TASK_TOUCH_RECORDING_START 14
#define TASK_TOUCH_RECORDING_STOP 15
#define TASK_CRAZY_TAP 16
#define TASK_RAPID_FIRE_TAP 17
#define TASK_USLEEP 18
#define TASK_PLAY_SCRIPT 19
#define TASK_PLAY_SCRIPT_FORCE_STOP 20
#define TASK_TEMPLATE_MATCH 21
#define TASK_SHOW_TOAST 22
#define TASK_COLOR_PICKER 23
#define TASK_TEXT_INPUT 24
#define TASK_GET_DEVICE_INFO 25
#define TASK_TOUCH_INDICATOR 26
#define TASK_TEXT_RECOGNIZER 27
#define TASK_COLOR_SEARCHER 28
#define TASK_SCREENSHOT 29
#define TASK_HARDWARE_KEY 30
#define TASK_APP_KILL 31
#define TASK_APP_STATE 32
#define TASK_APP_INFO 33
#define TASK_FRONTMOST_APP_ID 34
#define TASK_FRONTMOST_APP_ORIENTATION 35
#define TASK_SET_AUTO_LAUNCH 36
#define TASK_LIST_AUTO_LAUNCH 37
#define TASK_SET_TIMER 38
#define TASK_REMOVE_TIMER 39
#define TASK_KEEP_AWAKE 40
#define TASK_STOP_SCRIPT 41
#define TASK_DIALOG 42
#define TASK_CLEAR_DIALOG 43
#define TASK_ROOT_DIR 44
#define TASK_CURRENT_DIR 45
#define TASK_BOT_PATH 46

// Cache current screenshot frame
#define TASK_SCREEN_KEEP 47

// Image object + find image
#define TASK_IMAGE_OBJECT 48
#define TASK_FIND_IMAGE 49

// App/process info extensions
#define TASK_APP_PID 50
#define TASK_FRONTMOST_PID 51
#define TASK_APP_PATHS 52
#define TASK_LIST_BUNDLES 53

// Open URL / URL scheme
#define TASK_OPEN_URL 54

// Connectivity & network
#define TASK_WIFI 55
#define TASK_BLUETOOTH 56
#define TASK_AIRPLANE 57
#define TASK_CELLULAR_DATA 58
#define TASK_VPN 59

// Hello/status probe
#define TASK_HELLO_STATUS 60

// Touch with delivery ACK: seq;;legacy_touch_payload
#define TASK_PERFORM_TOUCH_ACK 61

// Native high-level touch commands executed inside SpringBoard.
#define TASK_NATIVE_TAP 62
#define TASK_NATIVE_SWIPE 63
#define TASK_NATIVE_GESTURE 64
#define TASK_NATIVE_BATCH 65

// Manual frame lifecycle for cached image/color checks.
#define TASK_FRAME_CAPTURE 66
#define TASK_FRAME_RELEASE 67
#define TASK_FIND_IMAGE_IN_FRAME 68
#define TASK_COLOR_IN_FRAME 69
#define TASK_FRAME_BATCH 70
#define TASK_RUN_SHELL_V2 71
#define TASK_CLEAR_APP_DATA 72

// Accessibility UI snapshot protocol. Task 77 is read-only capability;
// task 78-81 are licensed automation operations.
#define TASK_UI_TREE_CAPABILITY 77
#define TASK_UI_TREE_SNAPSHOT 78
#define TASK_UI_TREE_FIND 79
#define TASK_UI_TREE_AT 80
#define TASK_UI_TREE_TAP 81

// License/service diagnostics. These remain license-exempt by contract.
#define TASK_LICENSE_STATUS 75
#define TASK_LICENSE_RELOAD 76

#define TASK_UPDATE_CACHE 90
#define TASK_OCR_TESSERACT_REGION 91

// Additive adaptive-stream feedback: base64(stream_feedback_v1 JSON)
#define TASK_STREAM_FEEDBACK 94

// Additive async event channel: cursor;;timeout_ms;;max_events;;topic_csv
#define TASK_EVENT_CHANNEL 95

#define TASK_SERVICE_RESTART 96
#define TASK_CAPABILITY_REPORT 97
#define TASK_TEST 99

#import "TLinkTaskContext.h"

#ifdef __cplusplus
// Read-only task 34/35 entry with the legacy JS compatibility fields.
NSDictionary *TLinkExecuteNativeFrontmost(int taskType,TLinkTaskExecutionContext *context);
NSDictionary *TLinkExecuteNativeFrontmostPid(TLinkTaskExecutionContext *context);
NSDictionary *TLinkExecuteNativeAppPid(NSString *bundleId,TLinkTaskExecutionContext *context);
NSDictionary *TLinkExecuteNativeAppState(NSString *bundleId,TLinkTaskExecutionContext *context);
NSDictionary *TLinkExecuteNativeAppInfo(NSString *bundleId,TLinkTaskExecutionContext *context);
NSDictionary *TLinkExecuteNativeAppPaths(NSString *bundleId,TLinkTaskExecutionContext *context);
NSDictionary *TLinkExecuteNativeKillApp(NSString *bundleId,TLinkTaskExecutionContext *context);
NSDictionary *TLinkExecuteNativeOpenApp(NSString *bundleId,TLinkTaskExecutionContext *context);
NSDictionary *TLinkExecuteNativeOpenUrl(NSString *url,TLinkTaskExecutionContext *context);
NSDictionary *TLinkExecuteNativeListBundles(BOOL withInfo,TLinkTaskExecutionContext *context);
NSDictionary *TLinkExecuteNativeDeviceInfo(int selector,TLinkTaskExecutionContext *context);
NSDictionary *TLinkExecuteNativeOCRLanguages(TLinkTaskExecutionContext *context);
NSDictionary *TLinkExecuteNativeClipboardText(int kind,id content,TLinkTaskExecutionContext *context);
NSDictionary *TLinkExecuteNativeKeyboardNotification(int kind,id content,TLinkTaskExecutionContext *context);
NSDictionary *TLinkExecuteNativeClipboardImage(id content,TLinkTaskExecutionContext *context);
NSDictionary *TLinkExecuteNativeAlert(id title,id message,int duration,TLinkTaskExecutionContext *context);
NSDictionary *TLinkExecuteNativeDialog(id title,id message,id ok,id cancel,TLinkTaskExecutionContext *context);
NSDictionary *TLinkExecuteNativeClearDialog(TLinkTaskExecutionContext *context);
NSDictionary *TLinkExecuteNativeSetAutoLaunch(NSString *name,NSString *script,BOOL enabled,TLinkTaskExecutionContext *context);
NSDictionary *TLinkExecuteNativeListAutoLaunch(TLinkTaskExecutionContext *context);
NSDictionary *TLinkExecuteNativeSetTimer(NSString *name,double interval,BOOL repeat,NSString *script,TLinkTaskExecutionContext *context);
NSDictionary *TLinkExecuteNativeRemoveTimer(NSString *name,TLinkTaskExecutionContext *context);
NSDictionary *TLinkExecuteNativeScreenshotAlbum(BOOL clear,NSString *path,TLinkTaskExecutionContext *context);
NSDictionary *TLinkExecuteNativeScreenshotFile(NSString *path,BOOL hasRegion,double x,double y,double width,double height,TLinkTaskExecutionContext *context);
NSDictionary *TLinkExecuteNativeRunShell(NSString *command,double timeoutSeconds,TLinkTaskExecutionContext *context);
NSDictionary *TLinkExecuteNativeTemplateMatch(NSString *path,int tries,double acceptable,double ratio,TLinkTaskExecutionContext *context);
NSDictionary *TLinkExecuteNativeToast(int type,NSString *message,int duration,int position,int fontSize,TLinkTaskExecutionContext *context);
NSDictionary *TLinkExecuteNativeRadioState(int taskType,BOOL setting,BOOL enabled,TLinkTaskExecutionContext *context);
NSDictionary *TLinkExecuteNativePath(int taskType,TLinkTaskExecutionContext *context);
NSDictionary *TLinkExecuteNativeHardwareKey(int action,int keyType,TLinkTaskExecutionContext *context);
NSDictionary *TLinkExecuteNativeKeepAwake(BOOL enabled,TLinkTaskExecutionContext *context);
NSDictionary *TLinkExecuteNativeIndicator(int action,TLinkTaskExecutionContext *context);
#include "../shared/TLinkNativeTouchRequest.h"
#include "../shared/TLinkNativeColorRequest.h"
#include "../shared/TLinkNativeColorRange.h"
#include "../shared/TLinkNativeColorPoints.h"
#include "../shared/TLinkNativeColorMulti.h"
NSDictionary *TLinkExecuteNativeColorMulti(const TLinkNativeColorMultiRequest &request,TLinkTaskExecutionContext *context);
NSDictionary *TLinkExecuteNativeColorPoints(const TLinkNativeColorPointsRequest &request,TLinkTaskExecutionContext *context);
NSDictionary *TLinkExecuteNativeColorRange(const TLinkNativeColorRangeRequest &request,TLinkTaskExecutionContext *context);
#import "TesseractOCRTask.h"
NSDictionary *TLinkExecuteNativeFrameOCR(const TLinkNativeFrameOCRRequest &request,TLinkTaskExecutionContext *context);
#include "../shared/TLinkNativeImageCapture.h"
NSDictionary *TLinkExecuteNativeImageCapture(const TLinkNativeImageCaptureRequest &request,TLinkTaskExecutionContext *context);
#include "../shared/TLinkNativeImageOpen.h"
NSDictionary *TLinkExecuteNativeImageOpen(const TLinkNativeImageOpenRequest &request,TLinkTaskExecutionContext *context);
#include "../shared/TLinkNativeImageRelease.h"
NSDictionary *TLinkExecuteNativeImageRelease(const TLinkNativeImageReleaseRequest &request,TLinkTaskExecutionContext *context);
#include "../shared/TLinkNativeFrameCapture.h"
NSDictionary *TLinkExecuteNativeFrameCapture(const TLinkNativeFrameCaptureRequest &request,TLinkTaskExecutionContext *context);
#include "../shared/TLinkNativeFrameRelease.h"
NSDictionary *TLinkExecuteNativeFrameRelease(const TLinkNativeFrameReleaseRequest &request,TLinkTaskExecutionContext *context);
#include "../shared/TLinkNativeFrameImage.h"
NSDictionary *TLinkExecuteNativeFrameImage(const TLinkNativeFrameImageRequest &request,TLinkTaskExecutionContext *context);
#include "../shared/TLinkNativeFramePick.h"
#include "../shared/TLinkNativeFrameSearch.h"
#include "../shared/TLinkNativeFrameMulti.h"
NSDictionary *TLinkExecuteNativeFrameMulti(const TLinkNativeFrameMultiRequest &request,TLinkTaskExecutionContext *context);
#include "../shared/TLinkNativeFrameColors.h"
NSDictionary *TLinkExecuteNativeFrameColors(const TLinkNativeFrameColorsRequest &request,TLinkTaskExecutionContext *context);
NSDictionary *TLinkExecuteNativeFrameSearch(const TLinkNativeFrameSearchRequest &request,TLinkTaskExecutionContext *context);
// Licensed numeric entry; preserves task context, deadlines and compatibility result fields.
NSDictionary *TLinkExecuteNativeTouch(const TLinkNativeTouchRequest &request, TLinkTaskExecutionContext *context);
NSDictionary *TLinkExecuteProfiledTouch(int task, NSDictionary *envelope, TLinkTaskExecutionContext *context);
NSDictionary *TLinkExecuteNativeTouchBatch(const std::vector<TLinkNativeTouchRequest> &requests, TLinkTaskExecutionContext *context);
NSDictionary *TLinkExecuteNativeCompatibilityBatch(NSArray<NSString *> *commands,TLinkTaskExecutionContext *context);
NSDictionary *TLinkExecuteNativeColorPick(const TLinkNativeColorPickRequest &request, TLinkTaskExecutionContext *context);
NSDictionary *TLinkExecuteNativeFramePick(const TLinkNativeFramePickRequest &request, TLinkTaskExecutionContext *context);
NSDictionary *TLinkExecuteNativeFramePickMany(const TLinkNativeFramePickManyRequest &request, TLinkTaskExecutionContext *context);
#endif

// Compatibility entry point: buff must be a complete NUL-terminated task string.
void processTaskLegacy(UInt8 *buff, CFWriteStreamRef writeStreamRef = NULL);
// actualLength excludes the terminator. Non-touch handlers also require a NUL-terminated body.
void processTaskWithContext(UInt8 *buffer, size_t actualLength, CFWriteStreamRef stream, TLinkTaskExecutionContext *context);
void processTask(UInt8 *buff, CFWriteStreamRef writeStreamRef = NULL); // routes to processTaskLegacy

static int getTaskType(UInt8* dataArray);

#endif
