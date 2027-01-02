#import "TLinkJSSDKBootstrap.h"
#import "TLinkJSSources.h"
#include "TLinkJSContract.h"
#include "TLinkJSDeferredReadinessBindings.h"
#if defined(TLINK_SDK_AX_EXISTING_READ_LANE) && TLINK_SDK_AX_EXISTING_READ_LANE == 1
#include "TLinkJSAXProbeBindings.h"
#include "TLinkJSUIBatchBindings.h"
#endif
#import "../TLinkJSConsolePrelude.h"
#include "TLinkJSTouchBindings.h"
#include "TLinkJSTouchNative.h"
#include "TLinkJSSystemInfoBindings.h"
#include "TLinkJSAppBindings.h"
#include "TLinkJSAppProfileLog.h"
#include "TLinkJSDeviceBindings.h"
#include "TLinkJSStatusBindings.h"
#include "TLinkJSSettingsBindings.h"
#include "TLinkJSScreenBindings.h"
#include "TLinkJSCoordinateBasisDarwin.h"
#include "TLinkJSStorageBindings.h"
#include "TLinkJSStorageListBindings.h"
#include "TLinkJSStorageFileBindings.h"
#include "TLinkJSStorageWriteBindings.h"
#include "TLinkJSStorageCreatePOSIX.h"
#include "TLinkJSFrameBindings.h"
#include "TLinkJSFrameGeometryBindings.h"
#include "TLinkJSScreenshotBindings.h"
#include "TLinkJSDescribeBindings.h"
#include "TLinkJSZoomBindings.h"
#include "TLinkJSAppOpenBindings.h"
#include "TLinkJSAppURLBindings.h"
#include "TLinkJSFeedbackBindings.h"
#include "TLinkJSModalBindings.h"
#include "TLinkJSImageBindings.h"
#include <atomic>
#include <chrono>
#include <cmath>
#include <algorithm>

static BOOL SDKReject(NSError **error, NSString *code, NSString *message) {
    if(error)*error=[NSError errorWithDomain:@"com.tlinkauto.js-sdk-v2" code:2
        userInfo:@{NSLocalizedDescriptionKey:message,@"code":code}];
    return NO;
}
static TLinkJSSDK::Touch::DriverPtr SDKNativeTouch(NSString *platform,NSString *execution,NSString *(^stopCode)(void)){
    using namespace TLinkJSSDK::Touch;
    NSString *(^stop)(void)=[stopCode copy];
    return nativeDriver(platform.UTF8String?:"",execution.UTF8String?:"",[stop]{
        if(!stop)return Code::OK; // Read-only capability/admission snapshot has no run yet.
        NSString *code=stop();if(!code)return Code::OK;
        for(Code candidate:{Code::Cancelled,Code::Timeout,Code::OutputLimit,Code::LicenseRequired,Code::PermissionDenied,
            Code::OwnerMismatch,Code::ContextChanged,Code::BackendUnavailable})
            if([code isEqualToString:[NSString stringWithUTF8String:name(candidate)]])return candidate;
        return Code::Cancelled;
    });
}
BOOL TLinkJSSDKRequested(NSDictionary *manifest){
    id version=manifest[@"apiVersion"];
    return (version && ![version isEqual:@1]) || manifest[@"profile"] ||
        manifest[@"requiredCapabilities"] || manifest[@"optionalCapabilities"];
}
NSDictionary *TLinkJSSDKCapabilities(NSString *platform, NSString *execution) {
    return TLinkJSSDKCapabilitiesWithTouch(platform,execution,SDKNativeTouch(platform,execution,nil));
}
static NSDictionary *SDKWaitAppFeature(NSDictionary *running,NSDictionary *foreground,BOOL foregroundIntent){
    const BOOL runningBackend=[running[@"backendAvailable"] boolValue],foregroundBackend=[foreground[@"backendAvailable"] boolValue];
    const BOOL runningAuthorized=runningBackend&&[running[@"authorized"] boolValue];
    const BOOL foregroundAuthorized=foregroundIntent&&foregroundBackend&&[foreground[@"authorized"] boolValue];
    const BOOL backend=runningBackend||(foregroundIntent&&foregroundBackend),authorized=runningAuthorized||foregroundAuthorized;
    NSString *runningCode=running[@"authorizationCode"]?:@"unsupported";
    NSString *foregroundCode=foregroundIntent?(foreground[@"authorizationCode"]?:@"unsupported"):@"permission_denied";
    NSString *code=authorized?@"ok":runningBackend?runningCode:(foregroundIntent&&foregroundBackend)?foregroundCode:@"unsupported";
    NSString *reason=authorized?(runningAuthorized?(foregroundAuthorized?@"bounded_running_and_foreground_observation_wait":@"bounded_running_observation_wait"):
        @"bounded_foreground_observation_wait"):code;
    NSMutableArray *supported=[NSMutableArray array],*allowed=[NSMutableArray array];
    if(runningBackend)[supported addObject:@"running"];
    if(foregroundBackend)[supported addObject:@"foreground"];
    if(runningAuthorized)[allowed addObject:@"running"];
    if(foregroundAuthorized)[allowed addObject:@"foreground"];
    return @{@"apiAvailable":@YES,@"backendAvailable":@(backend),@"authorized":@(authorized),@"authorizationCode":code,
        @"qualification":@"not_run",@"reason":reason,@"supportedModes":supported,@"authorizedModes":allowed,
        @"modes":@{@"running":@{@"backendAvailable":@(runningBackend),@"authorized":@(runningAuthorized),@"authorizationCode":runningCode,
                                  @"capability":@"app.state"},
                   @"foreground":@{@"backendAvailable":@(foregroundBackend),@"authorized":@(foregroundAuthorized),@"authorizationCode":foregroundCode,
                                     @"capability":@"app.frontmost",@"requiresManifestDeclaration":@YES}}};
}
static void SDKRefreshDescribeForeground(NSMutableDictionary *features){
    NSDictionary *capture=features[@"screen.capture"],*foreground=features[@"app.frontmost"];
    NSMutableDictionary *describe=[features[@"screen.describe"] mutableCopy];
    if(!describe)return;
    const BOOL backend=[describe[@"backendAvailable"] boolValue]&&[capture[@"backendAvailable"] boolValue]&&[foreground[@"backendAvailable"] boolValue];
    const BOOL authorized=backend&&[describe[@"authorized"] boolValue]&&[capture[@"authorized"] boolValue]&&[foreground[@"authorized"] boolValue];
    describe[@"foregroundContextOption"]=@YES;describe[@"foregroundContextAvailable"]=@(backend);
    describe[@"foregroundContext"]=@(authorized);describe[@"optionalForegroundCapability"]=@"app.frontmost";
    describe[@"foregroundPixelOwnershipVerified"]=@NO;describe[@"foregroundContextRequiresManifestDeclaration"]=@YES;
    features[@"screen.describe"]=[describe copy];
}
NSDictionary *TLinkJSSDKCapabilitiesWithTouch(NSString *platform,NSString *execution,const TLinkJSSDK::Touch::DriverPtr &driver){
    NSSet *supported=[NSSet setWithArray:@[@"runtime.info",@"runtime.capabilities",@"runtime.require",@"runtime.shouldStop",@"sleep",@"module.require",@"system.info",@"wait.until",
        @"storage.readText",@"storage.readJSON",@"storage.exists"]];
    NSMutableDictionary *features=[NSMutableDictionary dictionary];
    size_t count=0;const auto contracts=TLinkJSSDK::Contracts(count);
    using namespace TLinkJSSDK::Touch;
    Code authorization=Code::Unsupported;
    if(driver){try{SafeDriver safe(*driver);authorization=safe.availability();if(authorization==Code::OK&&!safe.owner().valid())authorization=Code::OwnerMismatch;}catch(...){authorization=Code::BackendUnavailable;}}
    const auto appProvider=TLinkJSSDK::App::nativeProvider(platform.UTF8String?:"",execution.UTF8String?:"");
    const auto deviceProvider=TLinkJSSDK::Device::nativeProvider(platform.UTF8String?:"",execution.UTF8String?:"");
    const auto frameCaptureAuth=TLinkJSSDK::Frame::availability(platform.UTF8String?:"",execution.UTF8String?:"");
    const auto framePickAuth=TLinkJSSDK::Frame::availability(platform.UTF8String?:"",execution.UTF8String?:"",TLinkJSSDK::Operation::FramePickColor);
    const auto frameScanAuth=TLinkJSSDK::Frame::availability(platform.UTF8String?:"",execution.UTF8String?:"",TLinkJSSDK::Operation::FrameFindColor);
    const auto imageAuth=TLinkJSSDK::Frame::availability(platform.UTF8String?:"",execution.UTF8String?:"",TLinkJSSDK::Operation::ImageOpen);
    const auto matchAuth=TLinkJSSDK::Frame::availability(platform.UTF8String?:"",execution.UTF8String?:"",TLinkJSSDK::Operation::FrameMatchImage);
    const auto cropAuth=TLinkJSSDK::Frame::availability(platform.UTF8String?:"",execution.UTF8String?:"",TLinkJSSDK::Operation::FrameCrop);
    const auto ocrAuth=TLinkJSSDK::Frame::availability(platform.UTF8String?:"",execution.UTF8String?:"",TLinkJSSDK::Operation::FrameOCR);
    const auto screenshotAuth=TLinkJSStorageCreatePOSIX::supported()?TLinkJSSDK::Frame::availability(platform.UTF8String?:"",execution.UTF8String?:"",TLinkJSSDK::Operation::ScreenScreenshot):TLinkJSSDK::Frame::Code::Unsupported;
    const auto describeAuth=TLinkJSSDK::Frame::availability(platform.UTF8String?:"",execution.UTF8String?:"",TLinkJSSDK::Operation::ScreenDescribe);
    const auto frameGeometryAuth=TLinkJSSDK::Frame::availability(platform.UTF8String?:"",execution.UTF8String?:"",TLinkJSSDK::Operation::FrameGeometry);
    const auto basisAuth=TLinkJSSDK::CoordinateBasis::coordinateBasisSupported()?
        TLinkJSSDK::Device::availability(deviceProvider,TLinkJSSDK::Operation::ScreenGeometry):TLinkJSSDK::App::Code::Unsupported;
    const BOOL zoomRuntime=[execution isEqual:@"native"]&&([platform isEqual:@"rootfull"]||[platform isEqual:@"trollstore"]);
    const auto zoomAuth=zoomRuntime?TLinkJSSDK::Zoom::nativeAvailability(driver):TLinkJSSDK::Touch::Code::Unsupported;
    const auto appOpenAuth=TLinkJSSDK::AppOpen::availability(platform,execution);
    const auto appURLAuth=TLinkJSSDK::AppURL::availability(platform.UTF8String?:"",execution.UTF8String?:"");
    const auto toastAuth=TLinkJSSDK::Feedback::availability(platform,execution);
    const auto alertAuth=TLinkJSSDK::Modal::availability(TLinkJSSDK::Modal::Kind::Alert,platform,execution);
    const auto dialogAuth=TLinkJSSDK::Modal::availability(TLinkJSSDK::Modal::Kind::Dialog,platform,execution);
    for(size_t i=0;i<count;++i){
        NSString *name=[NSString stringWithUTF8String:contracts[i].capability];
        if(NSDictionary *closed=TLinkJSSDK::DeferredReadiness::closedFeature(contracts[i].operation)){
#if defined(TLINK_SDK_AX_EXISTING_READ_LANE) && TLINK_SDK_AX_EXISTING_READ_LANE == 1
            if(TLinkJSSDK::UIBatch::operation(contracts[i].operation)){
                const auto provider=TLinkJSSDK::UIBatch::registered(platform,execution);
                if(TLinkJSSDK::UIBatch::availability(provider,contracts[i].operation)==TLinkJSSDK::UIReady::Code::OK){
                    features[name]=@{@"apiAvailable":@YES,@"backendAvailable":@YES,@"authorized":@YES,
                        @"authorizationCode":@"ok",@"qualification":@"not_run",@"reason":@"registered_native_ui_scope",
                        @"readiness":@{@"productionGateOpen":@YES,@"deviceQualified":@NO,
                            @"requiresTargetBoundProof":@YES,@"noFallback":@YES}};
                    continue;
                }
            }
#endif
            features[name]=closed;continue;
        }
        BOOL touch=operation(contracts[i].operation);
        BOOL available=touch||[supported containsObject:name];
        BOOL backend=touch?(driver&&authorization!=Code::Unsupported&&authorization!=Code::BackendUnavailable):available;
        BOOL authorized=touch?(driver&&authorization==Code::OK):available;
        NSString *denial=[NSString stringWithUTF8String:TLinkJSSDK::Touch::name(authorization)];
        NSString *reason=touch?(!driver?@"exclusive_input_owner_unavailable":authorization==Code::OK?@"owned_touch_driver":denial):
            [name isEqual:@"system.info"]?@"process_local_foundation_metadata":available?@"shared_runtime_component":@"provider_not_migrated";
        features[name]=@{@"apiAvailable":@(available),@"backendAvailable":@(backend),@"authorized":@(authorized),
            @"qualification":@"not_run",@"reason":reason,@"authorizationCode":touch?denial:@"permission_denied"};
        if(touch){
            NSMutableDictionary *typed=[features[name] mutableCopy];
            typed[@"coordinateContract"]=@"explicit_touch_coordinates_v2";
            typed[@"explicitCoordinateSpaceRequired"]=@YES;
            typed[@"supportedCoordinateSpaces"]=@[@"touch-pixels",@"normalized"];
            typed[@"crossSpaceMappingVerified"]=@NO;
            features[name]=[typed copy];
        }
        if(contracts[i].operation==TLinkJSSDK::Operation::ScreenCapture||contracts[i].operation==TLinkJSSDK::Operation::FrameClose||TLinkJSSDK::Frame::pickOperation(contracts[i].operation)||TLinkJSSDK::Frame::scanOperation(contracts[i].operation)){
            using FrameCode=TLinkJSSDK::Frame::Code;
            const BOOL color=TLinkJSSDK::Frame::pickOperation(contracts[i].operation);
            const BOOL scan=TLinkJSSDK::Frame::scanOperation(contracts[i].operation);
            const auto status=scan?frameScanAuth:color?framePickAuth:frameCaptureAuth;
            const BOOL available=status!=FrameCode::Unsupported&&status!=FrameCode::BackendUnavailable;
            const BOOL cleanup=contracts[i].operation==TLinkJSSDK::Operation::FrameClose;
            NSString *code=[NSString stringWithUTF8String:TLinkJSSDK::App::name(status)];
            const BOOL pickAvailable=framePickAuth!=FrameCode::Unsupported&&framePickAuth!=FrameCode::BackendUnavailable;
            const BOOL scanAvailable=frameScanAuth!=FrameCode::Unsupported&&frameScanAuth!=FrameCode::BackendUnavailable;
            NSArray *methods=scanAvailable?@[@"pickColor",@"pickColors",@"findColor",@"isColors",@"findMultiColor",@"close"]:pickAvailable?@[@"pickColor",@"pickColors",@"close"]:@[@"close"];
            if(matchAuth!=FrameCode::Unsupported&&matchAuth!=FrameCode::BackendUnavailable)methods=[methods arrayByAddingObject:@"matchImage"];
            if(cropAuth!=FrameCode::Unsupported&&cropAuth!=FrameCode::BackendUnavailable)methods=[methods arrayByAddingObject:@"crop"];
            if(ocrAuth!=FrameCode::Unsupported&&ocrAuth!=FrameCode::BackendUnavailable)methods=[methods arrayByAddingObject:@"ocr"];
            if(frameGeometryAuth!=FrameCode::Unsupported&&frameGeometryAuth!=FrameCode::BackendUnavailable)methods=[methods arrayByAddingObject:@"geometry"];
            features[name]=@{@"apiAvailable":@(available),@"backendAvailable":@(available),@"authorized":@(available&&(cleanup||status==FrameCode::OK)),
                @"authorizationCode":code,@"qualification":@"not_run",@"reason":available?@"owned_native_frame":code,
                @"formats":@[@"native"],@"maxFramesPerRun":@(TLinkJSSDK::Frame::MaxFrames),@"defaultTTLms":@(TLinkJSSDK::Frame::DefaultTTL),
                @"maxTTLms":@(TLinkJSSDK::Frame::MaxTTL),@"handleMethods":methods,
                @"requiresManifestDeclaration":@(!cleanup),@"maxPoints":@(contracts[i].operation==TLinkJSSDK::Operation::FramePickColor?1:(color||contracts[i].operation==TLinkJSSDK::Operation::FrameIsColors)?TLinkJSSDK::Frame::MaxPickPoints:0),
                @"maxFindSamples":@(contracts[i].operation==TLinkJSSDK::Operation::FrameFindColor?TLinkJSSDK::Frame::MaxFindSamples:0),
                @"maxFindStep":@(contracts[i].operation==TLinkJSSDK::Operation::FrameFindColor||contracts[i].operation==TLinkJSSDK::Operation::FrameFindMultiColor?TLinkJSSDK::Frame::MaxFindStep:0),@"maxTolerance":@(scan?255:0),
                @"maxPatternPoints":@(contracts[i].operation==TLinkJSSDK::Operation::FrameFindMultiColor?TLinkJSSDK::Frame::MaxPickPoints:0),
                @"maxPatternComparisons":@(contracts[i].operation==TLinkJSSDK::Operation::FrameFindMultiColor?TLinkJSSDK::Frame::MaxFindSamples:0)};
        }
        if(contracts[i].operation==TLinkJSSDK::Operation::FrameGeometry){
            using FrameCode=TLinkJSSDK::Frame::Code;
            const BOOL available=frameGeometryAuth!=FrameCode::Unsupported&&frameGeometryAuth!=FrameCode::BackendUnavailable;
            NSString *code=[NSString stringWithUTF8String:TLinkJSSDK::App::name(frameGeometryAuth)];
            features[name]=@{@"apiAvailable":@YES,@"backendAvailable":@(available),@"authorized":@(frameGeometryAuth==FrameCode::OK),
                @"authorizationCode":code,@"qualification":@"not_run",@"reason":available?@"owned_immutable_capture_geometry":code,
                @"requiresManifestDeclaration":@YES,@"requiresCapabilities":@[@"screen.capture"],@"coordinateSpace":@"frame-pixels",
                @"captureMappingVerified":@NO,@"touchMappingVerified":@NO,@"deviceQualified":@NO,@"recapture":@NO};
        }
        if(contracts[i].operation==TLinkJSSDK::Operation::ScreenDescribe){
            using FrameCode=TLinkJSSDK::Frame::Code;
            const BOOL available=describeAuth!=FrameCode::Unsupported&&describeAuth!=FrameCode::BackendUnavailable;
            NSString *code=[NSString stringWithUTF8String:TLinkJSSDK::App::name(describeAuth)];
            features[name]=@{@"apiAvailable":@(available),@"backendAvailable":@(available),@"authorized":@(describeAuth==FrameCode::OK),
                @"authorizationCode":code,@"qualification":@"not_run",@"reason":available?@"partial_owned_native_screen_description":code,
                @"requiresManifestDeclaration":@YES,@"requiresCapabilities":@[@"screen.capture"],@"optionalOCRCapability":@"ocr.tesseract",
                @"maxOutputBytes":@(TLinkJSSDK::Frame::MaxDescribeBytes),@"ax":@NO,@"foregroundContext":@NO,@"retainsFrame":@NO,@"atomic":@NO};
        }
        if(contracts[i].operation==TLinkJSSDK::Operation::ScreenScreenshot){
            using FrameCode=TLinkJSSDK::Frame::Code;
            const BOOL available=screenshotAuth!=FrameCode::Unsupported&&screenshotAuth!=FrameCode::BackendUnavailable;
            NSString *code=[NSString stringWithUTF8String:TLinkJSSDK::App::name(screenshotAuth)];
            features[name]=@{@"apiAvailable":@(available),@"backendAvailable":@(available),@"authorized":@(screenshotAuth==FrameCode::OK),
                @"authorizationCode":code,@"qualification":@"not_run",@"reason":available?@"owned_native_screenshot_create_only":code,
                @"formats":@[@"png",@"jpeg"],@"coordinateSpace":@"frame-pixels",@"maxEncodedBytes":@(TLinkJSSDK::Frame::MaxScreenshotBytes),
                @"maxPixels":@(TLinkJSSDK::Frame::MaxScreenshotPixels),@"requiresManifestDeclaration":@YES,@"requiresCapabilities":@[@"screen.capture"],
                @"requiresManagedStorageDirectory":@YES,@"mode":@"createExclusive",@"overwrite":@NO,@"photoAlbum":@NO};
        }
        if(contracts[i].operation==TLinkJSSDK::Operation::FrameMatchImage){
            using FrameCode=TLinkJSSDK::Frame::Code;
            const BOOL available=matchAuth!=FrameCode::Unsupported&&matchAuth!=FrameCode::BackendUnavailable;
            NSString *code=[NSString stringWithUTF8String:TLinkJSSDK::App::name(matchAuth)];
            features[name]=@{@"apiAvailable":@(available),@"backendAvailable":@(available),@"authorized":@(matchAuth==FrameCode::OK),
                @"authorizationCode":code,@"qualification":@"not_run",@"reason":available?@"owned_frame_image_rgb_sad":code,
                @"maxComparisons":@(TLinkJSSDK::Frame::MaxMatchComparisons),@"maxStep":@(TLinkJSSDK::Frame::MaxFindStep),
                @"scoreUnits":@"permille",@"scale":@1,@"requiresManifestDeclaration":@YES,
                @"requiresCapabilities":@[@"screen.capture"],@"requiresAnyImageSource":@[@"image.open",@"frame.crop"]};
        }
        if(contracts[i].operation==TLinkJSSDK::Operation::FrameOCR){
            using FrameCode=TLinkJSSDK::Frame::Code;
            const BOOL available=ocrAuth!=FrameCode::Unsupported&&ocrAuth!=FrameCode::BackendUnavailable;
            NSString *code=[NSString stringWithUTF8String:TLinkJSSDK::App::name(ocrAuth)];
            features[name]=@{@"apiAvailable":@(available),@"backendAvailable":@(available),@"authorized":@(ocrAuth==FrameCode::OK),
                @"authorizationCode":code,@"qualification":@"not_run",@"reason":available?@"owned_native_tesseract":code,
                @"engine":@"tesseract",@"psm":@[@6,@7,@8],@"maxScaleUp":@4,@"maxScaledPixels":@(kTLinkOCRMaxScaledPixels),
                @"maxTextBytes":@(TLinkJSSDK::Frame::MaxOCRTextBytes),@"maxWhitelistBytes":@(TLinkJSSDK::Frame::MaxOCRWhitelistBytes),
                @"languageModels":@"installed_required",@"requiresManifestDeclaration":@YES,
                @"requiresCapabilities":@[@"screen.capture"],@"coordinateSpace":@"frame-pixels"};
        }
        if(contracts[i].operation==TLinkJSSDK::Operation::FrameCrop){
            using FrameCode=TLinkJSSDK::Frame::Code;
            const BOOL available=cropAuth!=FrameCode::Unsupported&&cropAuth!=FrameCode::BackendUnavailable;
            NSString *code=[NSString stringWithUTF8String:TLinkJSSDK::App::name(cropAuth)];
            features[name]=@{@"apiAvailable":@(available),@"backendAvailable":@(available),@"authorized":@(cropAuth==FrameCode::OK),
                @"authorizationCode":code,@"qualification":@"not_run",@"reason":available?@"owned_native_frame_crop":code,
                @"maxPixels":@(TLinkJSSDK::Image::MaxPixels),@"maxHandlesPerRun":@(TLinkJSSDK::Image::MaxHandles),
                @"requiresManifestDeclaration":@YES,@"requiresCapabilities":@[@"screen.capture"],
                @"coordinateSpace":@"frame-pixels",@"independentLifetime":@YES};
        }
        if(contracts[i].operation==TLinkJSSDK::Operation::ImageOpen||contracts[i].operation==TLinkJSSDK::Operation::ImageClose){
            using ImageCode=TLinkJSSDK::Image::Code;
            const BOOL available=imageAuth!=ImageCode::Unsupported&&imageAuth!=ImageCode::BackendUnavailable;
            const BOOL cleanup=contracts[i].operation==TLinkJSSDK::Operation::ImageClose;
            NSString *code=[NSString stringWithUTF8String:TLinkJSSDK::App::name(imageAuth)];
            features[name]=@{@"apiAvailable":@(available),@"backendAvailable":@(available),@"authorized":@(available&&(cleanup||imageAuth==ImageCode::OK)),
                @"authorizationCode":code,@"qualification":@"not_run",@"reason":available?@"private_owned_native_asset":code,
                @"formats":@[@"png",@"jpeg"],@"maxEncodedBytes":@(TLinkJSSDK::Image::MaxEncodedBytes),
                @"maxPixels":@(TLinkJSSDK::Image::MaxPixels),@"maxHandlesPerRun":@(TLinkJSSDK::Image::MaxHandles),
                @"handleMethods":@[@"close"],@"requiresManifestDeclaration":@(!cleanup)};
        }
        if(contracts[i].operation==TLinkJSSDK::Operation::WaitImage){
            using FrameCode=TLinkJSSDK::Frame::Code;const auto status=matchAuth;
            NSString *code=[NSString stringWithUTF8String:TLinkJSSDK::App::name(status)];
            features[name]=@{@"apiAvailable":@YES,@"backendAvailable":@(status!=FrameCode::Unsupported&&status!=FrameCode::BackendUnavailable),
                @"authorized":@(status==FrameCode::OK),@"authorizationCode":code,@"qualification":@"not_run",
                @"reason":status==FrameCode::OK?@"owned_image_wait_probe":code,@"requiresManifestDeclaration":@YES,
                @"requiresCapabilities":@[@"screen.capture",@"frame.matchImage"],@"requiresAnyImageSource":@[@"image.open",@"frame.crop"]};
        }
        if(contracts[i].operation==TLinkJSSDK::Operation::WaitText){
            using FrameCode=TLinkJSSDK::Frame::Code;const auto status=ocrAuth;
            NSString *code=[NSString stringWithUTF8String:TLinkJSSDK::App::name(status)];
            features[name]=@{@"apiAvailable":@YES,@"backendAvailable":@(status!=FrameCode::Unsupported&&status!=FrameCode::BackendUnavailable),
                @"authorized":@(status==FrameCode::OK),@"authorizationCode":code,@"qualification":@"not_run",
                @"reason":status==FrameCode::OK?@"owned_tesseract_text_wait_probe":code,@"requiresManifestDeclaration":@YES,
                @"requiresCapabilities":@[@"screen.capture",@"ocr.tesseract"],@"engine":@"tesseract",
                @"maxExpectedTextBytes":@(TLinkJSSDK::Frame::MaxWaitTextBytes),@"matchModes":@[@"contains",@"equals"],
                @"caseModes":@[@"exact",@"ascii-insensitive"]};
        }
        if(contracts[i].operation==TLinkJSSDK::Operation::WaitColor){
            using FrameCode=TLinkJSSDK::Frame::Code;const auto status=frameScanAuth;
            NSString *code=[NSString stringWithUTF8String:TLinkJSSDK::App::name(status)];
            features[name]=@{@"apiAvailable":@YES,@"backendAvailable":@(status!=FrameCode::Unsupported&&status!=FrameCode::BackendUnavailable),
                @"authorized":@(status==FrameCode::OK),@"authorizationCode":code,@"qualification":@"not_run",
                @"reason":status==FrameCode::OK?@"owned_frame_color_wait":code,@"requiresManifestDeclaration":@YES,
                @"requiresCapabilities":@[@"screen.capture",@"frame.findColor"]};
        }
        if(TLinkJSSDK::Storage::readOperation(contracts[i].operation))features[name]=@{@"apiAvailable":@YES,@"backendAvailable":@YES,@"authorized":@YES,
            @"qualification":@"not_run",@"reason":@"pinned_bundle_storage_read"};
        if(TLinkJSSDK::Storage::createOperation(contracts[i].operation)){
            const BOOL available=TLinkJSStorageCreatePOSIX::supported();
            features[name]=@{@"apiAvailable":@YES,@"backendAvailable":@(available),@"authorized":@(available),@"qualification":@"not_run",
                @"reason":available?@"managed_storage_create_only":@"exclusive_publication_unavailable",@"mode":@"createExclusive",
                @"overwrite":@NO,@"remove":@NO,@"requiresManifestDeclaration":@YES,@"requiresManagedStorageDirectory":@YES,
                @"maxFileBytes":@(TLinkJSSDK::MaxTransferBytes),@"maxCreateAttemptsPerRun":@(TLinkJSSDK::Storage::MaxCreateAttempts)};
        }
        if(contracts[i].operation==TLinkJSSDK::Operation::StorageOpen)
            features[name]=@{@"apiAvailable":@YES,@"backendAvailable":@YES,@"authorized":@YES,@"qualification":@"not_run",
                @"reason":@"owned_pinned_bundle_read_only_file",@"supportedModes":@[@"r",@"rb"],@"writable":@NO,
                @"handleMethods":@[@"readText",@"readBase64",@"readAtBase64",@"readLine",@"seek",@"tell",@"stat",@"close"]};
        if(contracts[i].operation==TLinkJSSDK::Operation::StorageStat||contracts[i].operation==TLinkJSSDK::Operation::FileStat){
            const BOOL handle=contracts[i].operation==TLinkJSSDK::Operation::FileStat;
            features[name]=@{@"apiAvailable":@YES,@"backendAvailable":@YES,@"authorized":@YES,@"qualification":@"not_run",
                @"reason":handle?@"owned_read_only_descriptor_metadata":@"pinned_bundle_storage_metadata",
                @"requiresManifestDeclaration":@YES,@"sizeEncoding":@"decimal_string",@"atomic":@NO,@"deviceQualified":@NO};
        }
        if(contracts[i].operation==TLinkJSSDK::Operation::StorageSha256){
            features[name]=@{@"apiAvailable":@YES,@"backendAvailable":@YES,@"authorized":@YES,@"qualification":@"not_run",
                @"reason":@"pinned_bundle_storage_sha256",@"requiresManifestDeclaration":@YES,@"maxFileBytes":@(TLinkJSSDK::MaxTransferBytes),
                @"algorithm":@"sha256",@"sizeEncoding":@"decimal_string",@"contentsReturned":@NO,@"atomic":@NO,@"deviceQualified":@NO};
        }
        if(contracts[i].operation==TLinkJSSDK::Operation::StorageList){
            features[name]=@{@"apiAvailable":@YES,@"backendAvailable":@YES,@"authorized":@YES,@"qualification":@"not_run",
                @"reason":@"pinned_managed_storage_directory_listing",@"requiresManifestDeclaration":@YES,
                @"maxEntries":@128,@"maxScannedEntries":@512,@"recursive":@NO,@"contentsReturned":@NO,@"atomic":@NO,@"deviceQualified":@NO};
        }
        if(contracts[i].operation==TLinkJSSDK::Operation::FileReadAtBase64){
            features[name]=@{@"apiAvailable":@YES,@"backendAvailable":@YES,@"authorized":@YES,@"qualification":@"not_run",
                @"reason":@"owned_read_only_descriptor_positional_read",@"requiresManifestDeclaration":@YES,@"requiresCapabilities":@[@"storage.open"],
                @"maxBytes":@(TLinkJSSDK::MaxTransferBytes),@"offsetEncoding":@"decimal_string",@"cursorPreserved":@YES,@"deviceQualified":@NO};
        }
        if(contracts[i].operation==TLinkJSSDK::Operation::FileClose)
            features[name]=@{@"apiAvailable":@YES,@"backendAvailable":@YES,@"authorized":@YES,
                @"qualification":@"not_run",@"reason":@"owned_pinned_bundle_read_only_file"};
        if(contracts[i].operation==TLinkJSSDK::Operation::AppRunning||contracts[i].operation==TLinkJSSDK::Operation::AppInfo||
            contracts[i].operation==TLinkJSSDK::Operation::AppState||contracts[i].operation==TLinkJSSDK::Operation::AppList||contracts[i].operation==TLinkJSSDK::Operation::AppFrontmost){
            using AppCode=TLinkJSSDK::App::Code;
            const auto appAuthorization=TLinkJSSDK::App::availability(appProvider,contracts[i].operation);
            NSString *appCode=[NSString stringWithUTF8String:TLinkJSSDK::App::name(appAuthorization)];
            NSString *appReason=appCode;
            if(appAuthorization==AppCode::OK){
                if(contracts[i].operation==TLinkJSSDK::Operation::AppInfo)appReason=@"dynamic_registration_metadata";
                else if(contracts[i].operation==TLinkJSSDK::Operation::AppState)appReason=@"dynamic_registered_process_observation";
                else if(contracts[i].operation==TLinkJSSDK::Operation::AppList)appReason=@"dynamic_primary_registration_inventory";
                else if(contracts[i].operation==TLinkJSSDK::Operation::AppFrontmost)appReason=@"direct_foreground_bundle_observation";
                else appReason=@"dynamic_partial_app_observation";
            }
            features[name]=@{@"apiAvailable":@YES,@"backendAvailable":@(appProvider&&appAuthorization!=AppCode::Unsupported&&appAuthorization!=AppCode::BackendUnavailable),
                @"authorized":@(appAuthorization==AppCode::OK),@"authorizationCode":appCode,@"qualification":@"not_run",
                @"reason":appReason};
            if(contracts[i].operation==TLinkJSSDK::Operation::AppFrontmost){
                NSMutableDictionary *feature=[features[name] mutableCopy];feature[@"requiresManifestDeclaration"]=@YES;
                feature[@"bundleOnly"]=@YES;feature[@"pid"]=@NO;feature[@"cache"]=@"none";feature[@"sourceResolution"]=@"runtime_unqualified";features[name]=feature;
            }
        }
        if(contracts[i].operation==TLinkJSSDK::Operation::SystemBattery||contracts[i].operation==TLinkJSSDK::Operation::ScreenSize||contracts[i].operation==TLinkJSSDK::Operation::ScreenGeometry||contracts[i].operation==TLinkJSSDK::Operation::SystemStatus||contracts[i].operation==TLinkJSSDK::Operation::SettingsRead){
            using DeviceCode=TLinkJSSDK::Device::Code;const auto status=TLinkJSSDK::Device::availability(deviceProvider,contracts[i].operation);
            NSString *code=[NSString stringWithUTF8String:TLinkJSSDK::App::name(status)];
            features[name]=@{@"apiAvailable":@YES,@"backendAvailable":@(deviceProvider&&status!=DeviceCode::Unsupported&&status!=DeviceCode::BackendUnavailable),
                @"authorized":@(status==DeviceCode::OK),@"authorizationCode":code,@"qualification":@"not_run",
                @"reason":status==DeviceCode::OK?(contracts[i].operation==TLinkJSSDK::Operation::ScreenSize?@"native_display_size_observer":
                    contracts[i].operation==TLinkJSSDK::Operation::SystemStatus?@"partial_s1_status_observer":
                    contracts[i].operation==TLinkJSSDK::Operation::SettingsRead?@"partial_read_only_settings_observer":
                    contracts[i].operation==TLinkJSSDK::Operation::ScreenGeometry?@"partial_live_display_geometry":@"read_only_battery_observer"):code};
            if(contracts[i].operation==TLinkJSSDK::Operation::ScreenGeometry){
                NSMutableDictionary *feature=[features[name] mutableCopy];feature[@"supportedQueries"]=@[@"liveDisplay"];
                feature[@"frameQueries"]=@NO;feature[@"conversion"]=@NO;feature[@"requiresCapture"]=@NO;features[name]=feature;
            }
        }
        if(contracts[i].operation==TLinkJSSDK::Operation::ScreenCoordinateBasis){
            using DeviceCode=TLinkJSSDK::Device::Code;
            const BOOL available=deviceProvider&&basisAuth!=DeviceCode::Unsupported&&basisAuth!=DeviceCode::BackendUnavailable;
            NSString *code=[NSString stringWithUTF8String:TLinkJSSDK::App::name(basisAuth)];
            features[name]=@{@"apiAvailable":@YES,@"backendAvailable":@(available),@"authorized":@(basisAuth==DeviceCode::OK),
                @"authorizationCode":code,@"qualification":@"not_run",@"reason":available?@"public_uikit_coordinate_space_observation":code,
                @"requiresManifestDeclaration":@YES,@"spaces":@[@"ui-points",@"fixed-points"],@"requiresCapture":@NO,
                @"touchMappingVerified":@NO,@"captureMappingVerified":@NO,@"deviceQualified":@NO};
        }
        if(contracts[i].operation==TLinkJSSDK::Operation::WaitApp){
            features[name]=SDKWaitAppFeature(features[@"app.state"],features[@"app.frontmost"],YES);
        }
        if(contracts[i].operation==TLinkJSSDK::Operation::TouchZoom){
            using ZoomCode=TLinkJSSDK::Touch::Code;
            const BOOL backend=zoomAuth!=ZoomCode::Unsupported&&zoomAuth!=ZoomCode::BackendUnavailable&&
                zoomAuth!=ZoomCode::ContextChanged&&zoomAuth!=ZoomCode::OwnerMismatch;
            NSString *code=[NSString stringWithUTF8String:TLinkJSSDK::Touch::name(zoomAuth)];
            features[name]=@{@"apiAvailable":@YES,@"backendAvailable":@(backend),@"authorized":@(zoomAuth==ZoomCode::OK),
                @"authorizationCode":code,@"qualification":@"not_run",
                @"reason":zoomAuth==ZoomCode::OK?@"owned_native_atomic_pair":zoomAuth==ZoomCode::Unsupported?@"native_atomic_pair_unavailable":code,
                @"requiresManifestDeclaration":@YES,@"supportedCoordinateSpaces":@[@"touch-pixels",@"normalized"],
                @"explicitCoordinateSpaceRequired":@YES,@"crossSpaceMappingVerified":@NO,@"fingers":@2,
                @"minDurationMs":@50,@"maxDurationMs":@5000,@"physicalCompletionVerified":@NO};
        }
        if(contracts[i].operation==TLinkJSSDK::Operation::AppOpen){
            namespace Launch=TLinkJSSDK::AppOpen;
            const BOOL backend=appOpenAuth!=Launch::Code::Unsupported&&appOpenAuth!=Launch::Code::BackendUnavailable&&
                appOpenAuth!=Launch::Code::ContextChanged&&appOpenAuth!=Launch::Code::OwnerMismatch;
            NSString *code=[NSString stringWithUTF8String:TLinkJSSDK::Touch::name(appOpenAuth)];
            NSString *reason=appOpenAuth==Launch::Code::OK?@"native_one_attempt_bundle_launcher":code;
            if(appOpenAuth==Launch::Code::Unsupported)
                reason=[execution isEqual:@"helper"]?@"native_app_owner_unavailable":
                    [platform isEqual:@"trollstore"]?@"owner_bound_app_launcher_unavailable":@"native_app_launcher_unavailable";
            features[name]=@{@"apiAvailable":@YES,@"backendAvailable":@(backend),@"authorized":@(appOpenAuth==Launch::Code::OK),
                @"authorizationCode":code,@"qualification":@"not_run",@"reason":reason,
                @"foregroundVerified":@NO,@"deviceQualified":@NO,@"requiresManifestDeclaration":@YES,
                @"maxAttemptsPerRun":@(Launch::MaxAttempts),@"deadlineMs":@(Launch::DispatchCeilingMs),@"bundleOnly":@YES};
        }
        if(contracts[i].operation==TLinkJSSDK::Operation::AppCanHandleURL){
            namespace URL=TLinkJSSDK::AppURL;
            const BOOL backend=appURLAuth!=URL::Code::Unsupported&&appURLAuth!=URL::Code::BackendUnavailable&&
                appURLAuth!=URL::Code::ContextChanged&&appURLAuth!=URL::Code::OwnerMismatch;
            NSString *code=[NSString stringWithUTF8String:TLinkJSSDK::App::name(appURLAuth)];
            NSString *reason=appURLAuth==URL::Code::OK?@"native_standard_scheme_observation":code;
            if(appURLAuth==URL::Code::Unsupported)
                reason=[execution isEqual:@"helper"]?@"native_app_owner_unavailable":
                    [platform isEqual:@"trollstore"]?@"owner_bound_scheme_observer_unavailable":@"native_scheme_observer_unavailable";
            features[name]=@{@"apiAvailable":@YES,@"backendAvailable":@(backend),@"authorized":@(appURLAuth==URL::Code::OK),
                @"authorizationCode":code,@"qualification":@"not_run",@"reason":reason,@"requiresManifestDeclaration":@YES,
                @"schemeOnly":@YES,@"allowedReferences":@[@"http:",@"https:",@"mailto:",@"tel:",@"sms:"],
                @"negativeIsUnknown":@YES,@"launches":@NO,@"deviceQualified":@NO};
        }
        if(contracts[i].operation==TLinkJSSDK::Operation::FeedbackToast){
            using FeedbackCode=TLinkJSSDK::Feedback::Code;
            const BOOL backend=toastAuth!=FeedbackCode::Unsupported&&toastAuth!=FeedbackCode::BackendUnavailable&&
                toastAuth!=FeedbackCode::ContextChanged&&toastAuth!=FeedbackCode::OwnerMismatch;
            NSString *code=[NSString stringWithUTF8String:TLinkJSSDK::Touch::name(toastAuth)];
            NSString *reason=toastAuth==FeedbackCode::OK?@"native_owned_ui_presenter":code;
            if(toastAuth==FeedbackCode::Unsupported)
                reason=[execution isEqual:@"helper"]?@"native_ui_owner_unavailable":
                    [platform isEqual:@"trollstore"]?@"owner_bound_ui_service_unavailable":@"native_ui_presenter_unavailable";
            features[name]=@{@"apiAvailable":@YES,@"backendAvailable":@(backend),@"authorized":@(toastAuth==FeedbackCode::OK),
                @"authorizationCode":code,@"qualification":@"not_run",@"reason":reason,
                @"renderedVerified":@NO,@"deviceQualified":@NO,@"maxTextBytes":@(TLinkJSSDK::Feedback::MaxTextBytes),
                @"maxTextScalars":@(TLinkJSSDK::Feedback::MaxTextScalars),@"maxAttemptsPerRun":@(TLinkJSSDK::Feedback::MaxAttempts),
                @"supportedStyles":@[@"message",@"success",@"warning",@"error"],@"supportedPlacements":@[@"top",@"bottom"]};
        }
        if(contracts[i].operation==TLinkJSSDK::Operation::FeedbackAlert||contracts[i].operation==TLinkJSSDK::Operation::FeedbackDialog){
            namespace M=TLinkJSSDK::Modal;
            const BOOL dialog=contracts[i].operation==TLinkJSSDK::Operation::FeedbackDialog;
            const auto auth=dialog?dialogAuth:alertAuth;
            const BOOL backend=auth!=M::Code::Unsupported&&auth!=M::Code::BackendUnavailable&&
                auth!=M::Code::ContextChanged&&auth!=M::Code::OwnerMismatch;
            NSString *code=[NSString stringWithUTF8String:TLinkJSSDK::Touch::name(auth)];
            NSString *reason=auth==M::Code::OK?@"native_owned_cf_notification":code;
            if(auth==M::Code::Unsupported)
                reason=[execution isEqual:@"helper"]?@"native_ui_owner_unavailable":
                    [platform isEqual:@"trollstore"]?@"owner_bound_ui_service_unavailable":@"native_ui_presenter_unavailable";
            features[name]=@{@"apiAvailable":@YES,@"backendAvailable":@(backend),@"authorized":@(auth==M::Code::OK),
                @"authorizationCode":code,@"qualification":@"not_run",@"reason":reason,
                @"renderedVerified":@NO,@"deviceQualified":@NO,@"maxTextBytes":@(TLinkJSSDK::Feedback::MaxTextBytes),
                @"maxTextScalars":@(TLinkJSSDK::Feedback::MaxTextScalars),@"maxAttemptsPerRun":@(M::MaxAttempts),
                @"maxTimeoutMs":@(M::MaxTimeoutMs),@"minTimeoutMs":@(M::MinTimeoutMs),
                @"defaultTimeoutMs":@(M::DefaultTimeoutMs),@"maxChoices":@(dialog?M::MaxChoices:0u),
                @"presentationContractVersion":@(M::PresentationContractVersion)};
        }
    }
    SDKRefreshDescribeForeground(features);
    features[@"module.require"]=@{@"apiAvailable":@YES,@"backendAvailable":@YES,@"authorized":@YES,
        @"qualification":@"not_run",@"reason":@"descriptor_bundle_loader"};
    features[@"runtime.stop.hard"]=@{@"apiAvailable":@NO,@"backendAvailable":@NO,@"authorized":@NO,
        @"qualification":@"not_run",@"reason":@"actual_runner_watchdog_not_qualified"};
    return @{@"contractVersion":@2,@"runtime":platform,@"execution":execution,@"features":[features copy]};
}
static NSDictionary *SDKCapabilitiesForManifest(NSString *platform,NSString *execution,
    const TLinkJSSDK::Touch::DriverPtr &driver,NSDictionary *manifest){
    NSMutableDictionary *snapshot=[TLinkJSSDKCapabilitiesWithTouch(platform,execution,driver) mutableCopy];
    NSMutableDictionary *features=[snapshot[@"features"] mutableCopy];
    const BOOL captureDeclared=[manifest[@"requiredCapabilities"] containsObject:@"screen.capture"]||[manifest[@"optionalCapabilities"] containsObject:@"screen.capture"];
    const BOOL storageOpenDeclared=[manifest[@"requiredCapabilities"] containsObject:@"storage.open"]||[manifest[@"optionalCapabilities"] containsObject:@"storage.open"];
    for(NSString *name in @[@"touch.zoom",@"storage.stat",@"file.stat",@"storage.sha256",@"screen.coordinateBasis",@"storage.list",@"file.readAtBase64",@"app.canHandleURL"]){
        const BOOL declared=([manifest[@"requiredCapabilities"] containsObject:name]||[manifest[@"optionalCapabilities"] containsObject:name])&&
            (![name isEqual:@"file.readAtBase64"]||storageOpenDeclared);
        if(!declared&&[features[name][@"backendAvailable"] boolValue]){
            NSMutableDictionary *feature=[features[name] mutableCopy];feature[@"authorized"]=@NO;
            feature[@"authorizationCode"]=@"permission_denied";feature[@"reason"]=@"manifest_declaration_required";
            features[name]=[feature copy];
        }
    }
    const BOOL appOpenDeclared=[manifest[@"requiredCapabilities"] containsObject:@"app.open"]||[manifest[@"optionalCapabilities"] containsObject:@"app.open"];
    if(!appOpenDeclared&&[features[@"app.open"][@"backendAvailable"] boolValue]){
        NSMutableDictionary *feature=[features[@"app.open"] mutableCopy];feature[@"authorized"]=@NO;
        feature[@"authorizationCode"]=@"permission_denied";feature[@"reason"]=@"manifest_declaration_required";
        features[@"app.open"]=[feature copy];
    }
    const BOOL toastDeclared=[manifest[@"requiredCapabilities"] containsObject:@"feedback.toast"]||[manifest[@"optionalCapabilities"] containsObject:@"feedback.toast"];
    if(!toastDeclared&&[features[@"feedback.toast"][@"backendAvailable"] boolValue]){
        NSMutableDictionary *feature=[features[@"feedback.toast"] mutableCopy];feature[@"authorized"]=@NO;
        feature[@"authorizationCode"]=@"permission_denied";feature[@"reason"]=@"manifest_declaration_required";
        features[@"feedback.toast"]=[feature copy];
    }
    for(NSString *name in @[@"feedback.alert",@"feedback.dialog"]){
        const BOOL declared=[manifest[@"requiredCapabilities"] containsObject:name]||[manifest[@"optionalCapabilities"] containsObject:name];
        if(!declared&&[features[name][@"backendAvailable"] boolValue]){
            NSMutableDictionary *feature=[features[name] mutableCopy];feature[@"authorized"]=@NO;
            feature[@"authorizationCode"]=@"permission_denied";feature[@"reason"]=@"manifest_declaration_required";
            features[name]=[feature copy];
        }
    }
    const BOOL imageDeclared=[manifest[@"requiredCapabilities"] containsObject:@"image.open"]||[manifest[@"optionalCapabilities"] containsObject:@"image.open"];
    const BOOL cropDeclared=[manifest[@"requiredCapabilities"] containsObject:@"frame.crop"]||[manifest[@"optionalCapabilities"] containsObject:@"frame.crop"];
    for(NSString *name in @[@"storage.writeText",@"storage.writeJSON",@"screen.capture",@"frame.pickColor",@"frame.pickColors",@"frame.findColor",@"frame.isColors",@"frame.findMultiColor",@"image.open",@"frame.crop",@"frame.matchImage",@"frame.geometry"]){
        const BOOL pick=[name hasPrefix:@"frame."];
        if((!pick||captureDeclared)&&(![name isEqual:@"frame.matchImage"]||imageDeclared||cropDeclared)&&
            ([manifest[@"requiredCapabilities"] containsObject:name]||[manifest[@"optionalCapabilities"] containsObject:name]))continue;
        NSMutableDictionary *feature=[features[name] mutableCopy];feature[@"authorized"]=@NO;feature[@"authorizationCode"]=@"permission_denied";
        feature[@"reason"]=@"manifest_declaration_required";features[name]=[feature copy];
    }
    const BOOL describeDeclared=[manifest[@"requiredCapabilities"] containsObject:@"screen.describe"]||[manifest[@"optionalCapabilities"] containsObject:@"screen.describe"];
    if(!captureDeclared||!describeDeclared){
        NSMutableDictionary *feature=[features[@"screen.describe"] mutableCopy];feature[@"authorized"]=@NO;
        feature[@"authorizationCode"]=@"permission_denied";feature[@"reason"]=@"manifest_declaration_required";features[@"screen.describe"]=[feature copy];
    }
    const BOOL screenshotDeclared=[manifest[@"requiredCapabilities"] containsObject:@"screen.screenshot"]||[manifest[@"optionalCapabilities"] containsObject:@"screen.screenshot"];
    if(!captureDeclared||!screenshotDeclared){
        NSMutableDictionary *feature=[features[@"screen.screenshot"] mutableCopy];feature[@"authorized"]=@NO;
        feature[@"authorizationCode"]=@"permission_denied";feature[@"reason"]=@"manifest_declaration_required";features[@"screen.screenshot"]=[feature copy];
    }
    const BOOL ocrDeclared=[manifest[@"requiredCapabilities"] containsObject:@"ocr.tesseract"]||[manifest[@"optionalCapabilities"] containsObject:@"ocr.tesseract"];
    if(!captureDeclared||!ocrDeclared){
        NSMutableDictionary *feature=[features[@"ocr.tesseract"] mutableCopy];feature[@"authorized"]=@NO;
        feature[@"authorizationCode"]=@"permission_denied";feature[@"reason"]=@"manifest_declaration_required";features[@"ocr.tesseract"]=[feature copy];
    }
    const BOOL waitTextDeclared=[manifest[@"requiredCapabilities"] containsObject:@"wait.text"]||[manifest[@"optionalCapabilities"] containsObject:@"wait.text"];
    if(!waitTextDeclared||!captureDeclared||!ocrDeclared){
        NSMutableDictionary *feature=[features[@"wait.text"] mutableCopy];feature[@"authorized"]=@NO;
        feature[@"authorizationCode"]=@"permission_denied";feature[@"reason"]=@"manifest_declaration_required";features[@"wait.text"]=[feature copy];
    }else if(![features[@"ocr.tesseract"][@"authorized"] boolValue]){
        NSMutableDictionary *feature=[features[@"wait.text"] mutableCopy];feature[@"authorized"]=@NO;
        feature[@"backendAvailable"]=features[@"ocr.tesseract"][@"backendAvailable"]?:@NO;
        feature[@"authorizationCode"]=features[@"ocr.tesseract"][@"authorizationCode"]?:@"unsupported";
        feature[@"reason"]=@"ocr_source_unavailable";features[@"wait.text"]=[feature copy];
    }
    if(!imageDeclared&&cropDeclared&&[features[@"frame.matchImage"][@"authorized"] boolValue]&&
        ![features[@"frame.crop"][@"authorized"] boolValue]){
        NSMutableDictionary *feature=[features[@"frame.matchImage"] mutableCopy];feature[@"authorized"]=@NO;
        feature[@"backendAvailable"]=features[@"frame.crop"][@"backendAvailable"]?:@NO;
        feature[@"authorizationCode"]=features[@"frame.crop"][@"authorizationCode"]?:@"unsupported";
        feature[@"reason"]=@"crop_source_unavailable";features[@"frame.matchImage"]=[feature copy];
    }
    const BOOL waitColorDeclared=[manifest[@"requiredCapabilities"] containsObject:@"wait.color"]||[manifest[@"optionalCapabilities"] containsObject:@"wait.color"];
    const BOOL findDeclared=[manifest[@"requiredCapabilities"] containsObject:@"frame.findColor"]||[manifest[@"optionalCapabilities"] containsObject:@"frame.findColor"];
    if(!waitColorDeclared||!captureDeclared||!findDeclared){
        NSMutableDictionary *feature=[features[@"wait.color"] mutableCopy];feature[@"authorized"]=@NO;
        feature[@"authorizationCode"]=@"permission_denied";feature[@"reason"]=@"manifest_declaration_required";features[@"wait.color"]=[feature copy];
    }
    const BOOL waitImageDeclared=[manifest[@"requiredCapabilities"] containsObject:@"wait.image"]||[manifest[@"optionalCapabilities"] containsObject:@"wait.image"];
    const BOOL matchDeclared=[manifest[@"requiredCapabilities"] containsObject:@"frame.matchImage"]||[manifest[@"optionalCapabilities"] containsObject:@"frame.matchImage"];
    if(!waitImageDeclared||!captureDeclared||!matchDeclared||(!imageDeclared&&!cropDeclared)){
        NSMutableDictionary *feature=[features[@"wait.image"] mutableCopy];feature[@"authorized"]=@NO;
        feature[@"authorizationCode"]=@"permission_denied";feature[@"reason"]=@"manifest_declaration_required";features[@"wait.image"]=[feature copy];
    }else if(![features[@"frame.matchImage"][@"authorized"] boolValue]){
        NSMutableDictionary *feature=[features[@"wait.image"] mutableCopy];feature[@"authorized"]=@NO;
        feature[@"backendAvailable"]=features[@"frame.matchImage"][@"backendAvailable"]?:@NO;
        feature[@"authorizationCode"]=features[@"frame.matchImage"][@"authorizationCode"]?:@"unsupported";
        feature[@"reason"]=@"image_match_source_unavailable";features[@"wait.image"]=[feature copy];
    }
    const BOOL frontmostDeclared=[manifest[@"requiredCapabilities"] containsObject:@"app.frontmost"]||[manifest[@"optionalCapabilities"] containsObject:@"app.frontmost"];
    const BOOL waitAppDeclared=[manifest[@"requiredCapabilities"] containsObject:@"wait.app"]||[manifest[@"optionalCapabilities"] containsObject:@"wait.app"];
    if(!frontmostDeclared){
        NSMutableDictionary *feature=[features[@"app.frontmost"] mutableCopy];feature[@"authorized"]=@NO;
        feature[@"authorizationCode"]=@"permission_denied";feature[@"reason"]=@"manifest_declaration_required";features[@"app.frontmost"]=[feature copy];
    }
    features[@"wait.app"]=SDKWaitAppFeature(features[@"app.state"],features[@"app.frontmost"],waitAppDeclared&&frontmostDeclared);
    SDKRefreshDescribeForeground(features);
#if defined(TLINK_SDK_AX_EXISTING_READ_LANE) && TLINK_SDK_AX_EXISTING_READ_LANE == 1
    for(NSString *name in @[@"ui.snapshot",@"ui.find",@"ui.at",@"ui.tap",@"wait.element",@"wait.elementGone"]){
        if(![features[name][@"readiness"][@"productionGateOpen"] boolValue])continue;
        NSMutableArray *required=[@[@"runtime.capabilities",@"app.frontmost",@"app.state",name] mutableCopy];
        if([name hasPrefix:@"wait."]||[name isEqual:@"ui.tap"])[required addObject:@"ui.find"];
        if([name isEqual:@"ui.tap"])[required addObject:@"touch.tap"];
        BOOL allowed=[manifest[@"uiTargets"] isKindOfClass:NSArray.class]&&[manifest[@"uiTargets"] count]>0;
        for(NSString *cap in required)if(![manifest[@"requiredCapabilities"] containsObject:cap]&&
            ![manifest[@"optionalCapabilities"] containsObject:cap]){allowed=NO;break;}
        if(!allowed){
            NSMutableDictionary *feature=[features[name] mutableCopy];feature[@"authorized"]=@NO;
            feature[@"authorizationCode"]=@"permission_denied";feature[@"reason"]=@"manifest_declaration_required";
            features[name]=[feature copy];
        }
    }
#endif
    snapshot[@"features"]=[features copy];return [snapshot copy];
}
BOOL TLinkJSSDKPreflight(NSDictionary *manifest,NSString *platform,NSString *execution,NSError **error){
    auto driver=SDKNativeTouch(platform,execution,nil);
    // Owner-side startup admission; helper still negotiates before evaluating user modules.
    if(!driver&&[platform isEqual:@"rootfull"]&&[execution isEqual:@"helper"])driver=SDKNativeTouch(platform,@"native",nil);
    return TLinkJSSDKPreflightWithTouch(manifest,platform,execution,driver,error);
}
BOOL TLinkJSSDKPreflightWithTouch(NSDictionary *manifest,NSString *platform,NSString *execution,
    const TLinkJSSDK::Touch::DriverPtr &driver,NSError **error){
    if(!TLinkJSValidateManifestV2(manifest,error))return NO;
    NSString *requested=manifest[@"execution"];
    if((![requested isEqual:@"auto"] && ![requested isEqual:execution]) ||
        ([platform isEqual:@"trollstore"] && [requested isEqual:@"helper"]))
        return SDKReject(error,@"unsupported",@"Requested execution is unavailable in this runner");
    NSDictionary *features=SDKCapabilitiesForManifest(platform,execution,driver,manifest)[@"features"];
    for(NSString *name in manifest[@"requiredCapabilities"]){
        NSDictionary *feature=features[name];
        if(![feature[@"apiAvailable"] boolValue] || ![feature[@"backendAvailable"] boolValue])
            return SDKReject(error,@"unsupported",[NSString stringWithFormat:@"Required capability unavailable: %@",name]);
        if(![feature[@"authorized"] boolValue])return SDKReject(error,feature[@"authorizationCode"]?:@"permission_denied",@"Required capability is not authorized");
    }
    return YES;
}
BOOL TLinkJSSDKMatchesEntry(TLinkJSManifest *bundle,NSString *scriptPath,NSDictionary *manifest,NSError **error){
    if(!bundle)return SDKReject(error,@"context_changed",@"Bundle admission is missing");
    NSString *expected=[bundle.bundlePath stringByAppendingPathComponent:bundle.manifest[@"entry"]];
    if(![bundle.manifest isEqual:manifest] || ![expected isEqual:scriptPath])
        return SDKReject(error,@"context_changed",@"Bundle manifest or entry disagrees with admission");
    return YES;
}
TLinkJSManifest *TLinkJSSDKAdmitBundle(NSString *bundlePath,NSString *scriptPath,NSDictionary *manifest,
    NSString *platform,NSString *execution,NSError **error){
    TLinkJSManifest *bundle=TLinkJSSDKOpenBundle(bundlePath,scriptPath,manifest,platform,error);
    return bundle&&TLinkJSSDKPreflight(bundle.manifest,platform,execution,error)?bundle:nil;
}
TLinkJSManifest *TLinkJSSDKOpenBundle(NSString *bundlePath,NSString *scriptPath,NSDictionary *manifest,
    NSString *platform,NSError **error){
    NSString *root=@"/var/mobile/Library/TLinkauto/scripts";
    NSArray *roots=[platform isEqual:@"rootfull"]?@[@"/var/mobile/Library/TLinkauto/scripts",
        @"/private/var/mobile/Library/TLinkauto/scripts",@"/rootfs/var/mobile/Library/TLinkauto/scripts",
        @"/rootfs/private/var/mobile/Library/TLinkauto/scripts"]:
        @[@"/var/mobile/Library/TLinkauto/scripts",@"/private/var/mobile/Library/TLinkauto/scripts"];
    for(NSString *candidate in roots)if([bundlePath hasPrefix:[candidate stringByAppendingString:@"/"]]){root=candidate;break;}
    TLinkJSManifest *bundle=[TLinkJSManifest openBundle:bundlePath underRoot:root error:error];
    if(!bundle || !TLinkJSSDKMatchesEntry(bundle,scriptPath,manifest,error))return nil;
    return bundle;
}
static uint64_t SDKNowMs(){return (uint64_t)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();}
static NSDictionary *SDKFailure(NSString *code){return @{@"ok":@NO,@"code":code,@"error":@"Run is stopped",@"retryable":@NO};}
BOOL TLinkJSSDKRun(JSContext *context,TLinkJSManifest *bundle,NSString *platform,NSString *execution,NSString *runId,
    NSString *(^stopCode)(void),void (^log)(NSString *,NSString *),BOOL (^mayLog)(void)){
    return TLinkJSSDKRunWithTouch(context,bundle,platform,execution,runId,stopCode,log,mayLog,SDKNativeTouch(platform,execution,stopCode));
}
BOOL TLinkJSSDKRunWithTouch(JSContext *context,TLinkJSManifest *bundle,NSString *platform,NSString *execution,NSString *runId,
    NSString *(^stopCode)(void),void (^log)(NSString *,NSString *),BOOL (^mayLog)(void),TLinkJSSDK::Touch::DriverPtr driver){
    if(context.exception)return NO;
    if(!context || !bundle || !stopCode || !log || !mayLog){
        if(context)context.exception=[JSValue valueWithNewErrorFromMessage:@"SDK v2 host callbacks and admission are required" inContext:context];
        return NO;
    }
    NSError *error=nil;
    if(!TLinkJSSDKPreflightWithTouch(bundle.manifest,platform,execution,driver,&error)){
        context.exception=[JSValue valueWithNewErrorFromMessage:error.localizedDescription inContext:context];return NO;
    }
    const auto imageEndpoint=TLinkJSSDK::Frame::endpointSnapshot();
    auto frameDriver=TLinkJSSDK::Frame::nativeDriver(platform.UTF8String?:"",execution.UTF8String?:"",runId.UTF8String?:"");
    TLinkJSSDK::Image::DriverPtr imageDriver;
    const auto rawImageDriver=frameDriver?frameDriver->image:TLinkJSSDK::Image::DriverPtr{};
    if(imageEndpoint&&rawImageDriver&&rawImageDriver->authorize&&rawImageDriver->decode&&
        TLinkJSSDK::Frame::endpointSnapshot()==imageEndpoint){
        auto bound=std::make_shared<TLinkJSSDK::Image::Driver>(*rawImageDriver);
        bound->authorize=[imageEndpoint,rawImageDriver]{
            using ImageCode=TLinkJSSDK::Image::Code;
            if(TLinkJSSDK::Frame::endpointSnapshot()!=imageEndpoint)return ImageCode::ContextChanged;
            const auto code=rawImageDriver->authorize();
            return TLinkJSSDK::Frame::endpointSnapshot()==imageEndpoint?code:ImageCode::ContextChanged;
        };
        imageDriver=std::move(bound);
    }
    const BOOL hasImage=imageDriver&&imageDriver->authorize&&imageDriver->decode;
    const BOOL hasCrop=hasImage&&frameDriver&&frameDriver->authorizeCrop&&frameDriver->cropImage&&frameDriver->validateCrop;
    const BOOL hasDescribe=imageEndpoint&&frameDriver&&frameDriver->authorize&&frameDriver->capture&&frameDriver->release&&
        frameDriver->authorizeDescribe&&frameDriver->describeGeometry&&TLinkJSSDK::Frame::endpointSnapshot()==imageEndpoint;
    if(!hasDescribe&&[bundle.manifest[@"requiredCapabilities"] containsObject:@"screen.describe"]){
        context.exception=[JSValue valueWithNewErrorFromMessage:@"owner_mismatch: Native screen description run is missing" inContext:context];return NO;
    }
    if(!hasDescribe&&[bundle.manifest[@"requiredCapabilities"] containsObject:@"frame.geometry"]){
        context.exception=[JSValue valueWithNewErrorFromMessage:@"owner_mismatch: Native frame geometry run is missing" inContext:context];return NO;
    }
    if(hasDescribe){
        auto bound=std::make_shared<TLinkJSSDK::Frame::Driver>(*frameDriver);
        const auto rawDescribeAuthority=frameDriver->authorizeDescribe;
        bound->authorizeDescribe=[imageEndpoint,rawDescribeAuthority]{
            using FrameCode=TLinkJSSDK::Frame::Code;
            if(TLinkJSSDK::Frame::endpointSnapshot()!=imageEndpoint)return FrameCode::ContextChanged;
            const auto code=rawDescribeAuthority();
            return TLinkJSSDK::Frame::endpointSnapshot()==imageEndpoint?code:FrameCode::ContextChanged;
        };
        frameDriver=std::move(bound);
    }
    const BOOL hasScreenshot=frameDriver&&frameDriver->authorizeScreenshot&&frameDriver->encodeScreenshot&&frameDriver->validateScreenshot;
    if(!hasScreenshot&&[bundle.manifest[@"requiredCapabilities"] containsObject:@"screen.screenshot"]){
        context.exception=[JSValue valueWithNewErrorFromMessage:@"owner_mismatch: Native screenshot run is missing" inContext:context];return NO;
    }
    const BOOL hasOCR=frameDriver&&frameDriver->authorizeOCR&&frameDriver->ocr&&frameDriver->validateOCR;
    if(!hasOCR&&([bundle.manifest[@"requiredCapabilities"] containsObject:@"ocr.tesseract"]||[bundle.manifest[@"requiredCapabilities"] containsObject:@"wait.text"])){
        context.exception=[JSValue valueWithNewErrorFromMessage:@"owner_mismatch: Native frame OCR run is missing" inContext:context];return NO;
    }
    const BOOL assetIntent=[bundle.manifest[@"requiredCapabilities"] containsObject:@"image.open"]||[bundle.manifest[@"optionalCapabilities"] containsObject:@"image.open"];
    const BOOL cropIntent=[bundle.manifest[@"requiredCapabilities"] containsObject:@"frame.crop"]||[bundle.manifest[@"optionalCapabilities"] containsObject:@"frame.crop"];
    const BOOL hasMatch=hasImage&&frameDriver&&frameDriver->authorizeMatch&&frameDriver->matchImage&&frameDriver->validateMatch&&(!cropIntent||assetIntent||hasCrop);
    if(!hasCrop&&[bundle.manifest[@"requiredCapabilities"] containsObject:@"frame.crop"]){
        context.exception=[JSValue valueWithNewErrorFromMessage:@"owner_mismatch: Native image crop run is missing" inContext:context];return NO;
    }
    if(!hasMatch&&([bundle.manifest[@"requiredCapabilities"] containsObject:@"frame.matchImage"]||[bundle.manifest[@"requiredCapabilities"] containsObject:@"wait.image"])){
        context.exception=[JSValue valueWithNewErrorFromMessage:@"owner_mismatch: Native image match run is missing" inContext:context];return NO;
    }
    if(!hasImage&&([bundle.manifest[@"requiredCapabilities"] containsObject:@"image.open"]||
        [bundle.manifest[@"requiredCapabilities"] containsObject:@"image.close"])){
        context.exception=[JSValue valueWithNewErrorFromMessage:@"owner_mismatch: Native image run is missing" inContext:context];return NO;
    }
    const BOOL requiresPick=[bundle.manifest[@"requiredCapabilities"] containsObject:@"frame.pickColor"]||[bundle.manifest[@"requiredCapabilities"] containsObject:@"frame.pickColors"];
    const BOOL requiresVisual=[bundle.manifest[@"requiredCapabilities"] containsObject:@"wait.color"];
    const BOOL requiresFind=requiresVisual||[bundle.manifest[@"requiredCapabilities"] containsObject:@"frame.findColor"];
    const BOOL requiresTest=[bundle.manifest[@"requiredCapabilities"] containsObject:@"frame.isColors"];
    const BOOL requiresMulti=[bundle.manifest[@"requiredCapabilities"] containsObject:@"frame.findMultiColor"];
    if((!frameDriver&&(requiresVisual||[bundle.manifest[@"requiredCapabilities"] containsObject:@"screen.capture"]||[bundle.manifest[@"requiredCapabilities"] containsObject:@"frame.close"]))||
        ((requiresPick||requiresFind||requiresTest||requiresMulti)&&(!frameDriver||!frameDriver->authorizePick||!frameDriver->pick||!frameDriver->validatePick))||
        ((requiresFind||requiresTest||requiresMulti)&&(!frameDriver||!frameDriver->authorizeScan||(requiresFind&&!frameDriver->find)||(requiresTest&&!frameDriver->testColors)||(requiresMulti&&!frameDriver->findMulti)))){
        context.exception=[JSValue valueWithNewErrorFromMessage:@"owner_mismatch: Native frame run is missing" inContext:context];return NO;
    }
    NSString *(^stop)(void)=[stopCode copy];
    NSDictionary *info=@{@"engine":@"JavaScriptCore",@"apiVersion":@2,@"runtime":platform,
        @"execution":execution,@"runId":runId?:@"",@"manifest":bundle.manifest};
    JSValue *host=[JSValue valueWithNewObjectInContext:context];
    host[@"info"]=info;
    NSDictionary *snapshot=SDKCapabilitiesForManifest(platform,execution,driver,bundle.manifest);
    NSMutableArray *unbound=[NSMutableArray array];
    if(!frameDriver)[unbound addObjectsFromArray:@[@"screen.capture",@"frame.close"]];
    const bool hasPick=frameDriver&&frameDriver->authorizePick&&frameDriver->pick&&frameDriver->validatePick;
    if(!hasPick)[unbound addObjectsFromArray:@[@"frame.pickColor",@"frame.pickColors"]];
    if(!hasPick||!frameDriver->authorizeScan||!frameDriver->find)[unbound addObject:@"frame.findColor"];
    if(!hasPick||!frameDriver->authorizeScan||!frameDriver->find)[unbound addObject:@"wait.color"];
    if(!hasPick||!frameDriver->authorizeScan||!frameDriver->testColors)[unbound addObject:@"frame.isColors"];
    if(!hasPick||!frameDriver->authorizeScan||!frameDriver->findMulti)[unbound addObject:@"frame.findMultiColor"];
    if(!hasImage)[unbound addObjectsFromArray:@[@"image.open",@"image.close"]];
    if(!hasMatch)[unbound addObjectsFromArray:@[@"frame.matchImage",@"wait.image"]];
    if(!hasCrop)[unbound addObject:@"frame.crop"];
    if(!hasOCR)[unbound addObjectsFromArray:@[@"ocr.tesseract",@"wait.text"]];
    if(!hasScreenshot)[unbound addObject:@"screen.screenshot"];
    if(!hasDescribe)[unbound addObject:@"screen.describe"];
    if(!hasDescribe)[unbound addObject:@"frame.geometry"];
    if(unbound.count){
        NSMutableDictionary *adjusted=[snapshot mutableCopy],*features=[snapshot[@"features"] mutableCopy];
        for(NSString *name in unbound){
            if(![features[name][@"backendAvailable"] boolValue])continue;
            NSMutableDictionary *feature=[features[name] mutableCopy];feature[@"authorized"]=@NO;feature[@"backendAvailable"]=@NO;
            feature[@"authorizationCode"]=@"owner_mismatch";feature[@"reason"]=@"native_frame_run_missing";features[name]=[feature copy];
        }
        adjusted[@"features"]=[features copy];snapshot=[adjusted copy];
    }
    // Bind the actual native run without lossy string/NUL truncation.
    std::string appRun;
    if([runId isKindOfClass:NSString.class]&&runId.length<=128){
        NSData *runBytes=[runId dataUsingEncoding:NSUTF8StringEncoding allowLossyConversion:NO];
        if(runBytes.length&&runBytes.length<=128)appRun.assign(static_cast<const char *>(runBytes.bytes),runBytes.length);
    }
    auto appProvider=TLinkJSSDK::App::nativeProvider(platform.UTF8String?:"",execution.UTF8String?:"",appRun);
    namespace Launch=TLinkJSSDK::AppOpen;
    auto appOpenProvider=Launch::nativeProvider(platform.UTF8String?:"",execution.UTF8String?:"",appRun);
    const BOOL appOpenDeclared=[bundle.manifest[@"requiredCapabilities"] containsObject:@"app.open"]||
        [bundle.manifest[@"optionalCapabilities"] containsObject:@"app.open"];
    if(appOpenDeclared){
        const auto actual=Launch::availability(appOpenProvider);
        if(actual!=Launch::Code::OK){
            NSString *code=[NSString stringWithUTF8String:TLinkJSSDK::Touch::name(actual)];
            if([bundle.manifest[@"requiredCapabilities"] containsObject:@"app.open"]){
                context.exception=[JSValue valueWithNewErrorFromMessage:[code stringByAppendingString:@": Native app launch run unavailable"] inContext:context];return NO;
            }
            if([snapshot[@"features"][@"app.open"][@"backendAvailable"] boolValue]){
                NSMutableDictionary *adjusted=[snapshot mutableCopy],*features=[snapshot[@"features"] mutableCopy];
                NSMutableDictionary *feature=[features[@"app.open"] mutableCopy];feature[@"authorized"]=@NO;
                if(actual==Launch::Code::Unsupported||actual==Launch::Code::BackendUnavailable||
                    actual==Launch::Code::OwnerMismatch||actual==Launch::Code::ContextChanged)feature[@"backendAvailable"]=@NO;
                feature[@"authorizationCode"]=code;feature[@"reason"]=code;features[@"app.open"]=[feature copy];
                adjusted[@"features"]=[features copy];snapshot=[adjusted copy];
            }
        }
    }
    namespace URL=TLinkJSSDK::AppURL;
    auto appURLProvider=URL::nativeProvider(platform.UTF8String?:"",execution.UTF8String?:"",appRun);
    const BOOL appURLDeclared=[bundle.manifest[@"requiredCapabilities"] containsObject:@"app.canHandleURL"]||
        [bundle.manifest[@"optionalCapabilities"] containsObject:@"app.canHandleURL"];
    if(appURLDeclared){
        const auto actual=URL::availability(appURLProvider);
        if(actual!=URL::Code::OK){
            NSString *code=[NSString stringWithUTF8String:TLinkJSSDK::App::name(actual)];
            if([bundle.manifest[@"requiredCapabilities"] containsObject:@"app.canHandleURL"]){
                context.exception=[JSValue valueWithNewErrorFromMessage:[code stringByAppendingString:@": Native scheme observation unavailable"] inContext:context];return NO;
            }
            if([snapshot[@"features"][@"app.canHandleURL"][@"backendAvailable"] boolValue]){
                NSMutableDictionary *adjusted=[snapshot mutableCopy],*features=[snapshot[@"features"] mutableCopy];
                NSMutableDictionary *feature=[features[@"app.canHandleURL"] mutableCopy];feature[@"authorized"]=@NO;
                if(actual==URL::Code::Unsupported||actual==URL::Code::BackendUnavailable||actual==URL::Code::OwnerMismatch||
                    actual==URL::Code::ContextChanged)feature[@"backendAvailable"]=@NO;
                feature[@"authorizationCode"]=code;feature[@"reason"]=code;features[@"app.canHandleURL"]=[feature copy];
                adjusted[@"features"]=[features copy];snapshot=[adjusted copy];
            }
        }
    }
    auto feedbackProvider=TLinkJSSDK::Feedback::nativeProvider(platform.UTF8String?:"",execution.UTF8String?:"",runId.UTF8String?:"");
    const BOOL toastDeclared=[bundle.manifest[@"requiredCapabilities"] containsObject:@"feedback.toast"]||
        [bundle.manifest[@"optionalCapabilities"] containsObject:@"feedback.toast"];
    if(toastDeclared){
        using FeedbackCode=TLinkJSSDK::Feedback::Code;
        const auto actual=!feedbackProvider?FeedbackCode::Unsupported:feedbackProvider->ownerValid()?
            TLinkJSSDK::Feedback::availability(feedbackProvider):FeedbackCode::OwnerMismatch;
        if(actual!=FeedbackCode::OK){
            NSString *code=[NSString stringWithUTF8String:TLinkJSSDK::Touch::name(actual)];
            if([bundle.manifest[@"requiredCapabilities"] containsObject:@"feedback.toast"]){
                context.exception=[JSValue valueWithNewErrorFromMessage:[code stringByAppendingString:@": Native toast run unavailable"] inContext:context];return NO;
            }
            // Preserve exact platform unavailable reason when no endpoint is
            // installed; only adjust a previously available run snapshot.
            if([snapshot[@"features"][@"feedback.toast"][@"backendAvailable"] boolValue]){
                NSMutableDictionary *adjusted=[snapshot mutableCopy],*features=[snapshot[@"features"] mutableCopy];
                NSMutableDictionary *feature=[features[@"feedback.toast"] mutableCopy];feature[@"authorized"]=@NO;
                if(actual==FeedbackCode::Unsupported||actual==FeedbackCode::BackendUnavailable||actual==FeedbackCode::OwnerMismatch||actual==FeedbackCode::ContextChanged)
                    feature[@"backendAvailable"]=@NO;
                feature[@"authorizationCode"]=code;feature[@"reason"]=code;features[@"feedback.toast"]=[feature copy];
                adjusted[@"features"]=[features copy];snapshot=[adjusted copy];
            }
        }
    }
    namespace M=TLinkJSSDK::Modal;
    auto modalProvider=M::nativeProvider(platform.UTF8String?:"",execution.UTF8String?:"",runId.UTF8String?:"");
    const BOOL alertDeclared=[bundle.manifest[@"requiredCapabilities"] containsObject:@"feedback.alert"]||
        [bundle.manifest[@"optionalCapabilities"] containsObject:@"feedback.alert"];
    const BOOL dialogDeclared=[bundle.manifest[@"requiredCapabilities"] containsObject:@"feedback.dialog"]||
        [bundle.manifest[@"optionalCapabilities"] containsObject:@"feedback.dialog"];
    for(const auto kind:{M::Kind::Alert,M::Kind::Dialog}){
        const BOOL dialog=kind==M::Kind::Dialog;
        if(!(dialog?dialogDeclared:alertDeclared))continue;
        NSString *name=dialog?@"feedback.dialog":@"feedback.alert";
        const auto actual=!modalProvider?M::Code::Unsupported:modalProvider->ownerValid()?M::availability(kind,modalProvider):M::Code::OwnerMismatch;
        if(actual==M::Code::OK)continue;
        NSString *code=[NSString stringWithUTF8String:TLinkJSSDK::Touch::name(actual)];
        if([bundle.manifest[@"requiredCapabilities"] containsObject:name]){
            context.exception=[JSValue valueWithNewErrorFromMessage:[code stringByAppendingString:@": Native modal run unavailable"] inContext:context];return NO;
        }
        if([snapshot[@"features"][name][@"backendAvailable"] boolValue]){
            NSMutableDictionary *adjusted=[snapshot mutableCopy],*features=[snapshot[@"features"] mutableCopy];
            NSMutableDictionary *feature=[features[name] mutableCopy];feature[@"authorized"]=@NO;
            if(actual==M::Code::Unsupported||actual==M::Code::BackendUnavailable||actual==M::Code::OwnerMismatch||actual==M::Code::ContextChanged)
                feature[@"backendAvailable"]=@NO;
            feature[@"authorizationCode"]=code;feature[@"reason"]=code;features[name]=[feature copy];
            adjusted[@"features"]=[features copy];snapshot=[adjusted copy];
        }
    }
    const BOOL frontmostDeclared=[bundle.manifest[@"requiredCapabilities"] containsObject:@"app.frontmost"]||
        [bundle.manifest[@"optionalCapabilities"] containsObject:@"app.frontmost"];
    const BOOL frontmostRunBound=[runId isKindOfClass:NSString.class]&&runId.length>0&&runId.length<=128;
    if(frontmostDeclared){
        using AppCode=TLinkJSSDK::App::Code;
        const auto actual=frontmostRunBound?TLinkJSSDK::App::availability(appProvider,TLinkJSSDK::Operation::AppFrontmost):AppCode::OwnerMismatch;
        if(actual!=AppCode::OK){
            NSString *code=[NSString stringWithUTF8String:TLinkJSSDK::App::name(actual)];
            if([bundle.manifest[@"requiredCapabilities"] containsObject:@"app.frontmost"]){
                context.exception=[JSValue valueWithNewErrorFromMessage:[code stringByAppendingString:@": Native foreground observation unavailable"] inContext:context];return NO;
            }
            NSMutableDictionary *adjusted=[snapshot mutableCopy],*features=[snapshot[@"features"] mutableCopy];
            NSMutableDictionary *feature=[features[@"app.frontmost"] mutableCopy];feature[@"authorized"]=@NO;
            if(actual==AppCode::Unsupported||actual==AppCode::BackendUnavailable||actual==AppCode::OwnerMismatch||actual==AppCode::ContextChanged)
                feature[@"backendAvailable"]=@NO;
            feature[@"authorizationCode"]=code;feature[@"reason"]=code;features[@"app.frontmost"]=[feature copy];
            adjusted[@"features"]=[features copy];snapshot=[adjusted copy];
        }
    }
    const BOOL waitAppDeclared=[bundle.manifest[@"requiredCapabilities"] containsObject:@"wait.app"]||
        [bundle.manifest[@"optionalCapabilities"] containsObject:@"wait.app"];
    if(waitAppDeclared){
        using AppCode=TLinkJSSDK::App::Code;
        NSMutableDictionary *adjusted=[snapshot mutableCopy],*features=[snapshot[@"features"] mutableCopy];
        NSMutableDictionary *running=[features[@"app.state"] mutableCopy];
        const auto runningActual=TLinkJSSDK::App::availability(appProvider,TLinkJSSDK::Operation::AppState);
        if(runningActual!=AppCode::OK){
            NSString *code=[NSString stringWithUTF8String:TLinkJSSDK::App::name(runningActual)];
            running[@"authorized"]=@NO;running[@"authorizationCode"]=code;running[@"reason"]=code;
            if(runningActual==AppCode::Unsupported||runningActual==AppCode::BackendUnavailable||runningActual==AppCode::ContextChanged||runningActual==AppCode::OwnerMismatch)
                running[@"backendAvailable"]=@NO;
        }
        // Keep existing app.state capability unchanged; this rejoin is for the
        // actual run-bound app-wait modes, after the foreground admission above.
        NSDictionary *waitFeature=SDKWaitAppFeature(running,features[@"app.frontmost"],frontmostDeclared);
        features[@"wait.app"]=waitFeature;adjusted[@"features"]=[features copy];snapshot=[adjusted copy];
        if([bundle.manifest[@"requiredCapabilities"] containsObject:@"wait.app"]&&![waitFeature[@"authorized"] boolValue]){
            NSString *code=[waitFeature[@"backendAvailable"] boolValue]?waitFeature[@"authorizationCode"]:@"unsupported";
            context.exception=[JSValue valueWithNewErrorFromMessage:[code stringByAppendingString:@": Native app wait unavailable"] inContext:context];return NO;
        }
    }
    {NSMutableDictionary *adjusted=[snapshot mutableCopy],*features=[snapshot[@"features"] mutableCopy];
        SDKRefreshDescribeForeground(features);adjusted[@"features"]=[features copy];snapshot=[adjusted copy];}
    auto deviceProvider=TLinkJSSDK::Device::nativeProvider(platform.UTF8String?:"",execution.UTF8String?:"");
    if([snapshot[@"features"][@"screen.coordinateBasis"][@"authorized"] boolValue]){
        using DeviceCode=TLinkJSSDK::Device::Code;
        const auto actual=TLinkJSSDK::CoordinateBasis::coordinateBasisSupported()?
            TLinkJSSDK::Device::availability(deviceProvider,TLinkJSSDK::Operation::ScreenGeometry):DeviceCode::Unsupported;
        if(actual!=DeviceCode::OK){
            NSString *code=[NSString stringWithUTF8String:TLinkJSSDK::App::name(actual)];
            if([bundle.manifest[@"requiredCapabilities"] containsObject:@"screen.coordinateBasis"]){
                context.exception=[JSValue valueWithNewErrorFromMessage:[code stringByAppendingString:@": Native coordinate basis unavailable"] inContext:context];return NO;
            }
            NSMutableDictionary *adjusted=[snapshot mutableCopy],*features=[snapshot[@"features"] mutableCopy];
            NSMutableDictionary *feature=[features[@"screen.coordinateBasis"] mutableCopy];feature[@"authorized"]=@NO;
            feature[@"backendAvailable"]=@NO;feature[@"authorizationCode"]=code;feature[@"reason"]=code;
            features[@"screen.coordinateBasis"]=[feature copy];adjusted[@"features"]=[features copy];snapshot=[adjusted copy];
        }
    }
    host[@"capabilities"]=snapshot;
    auto active=std::make_shared<std::atomic<bool>>(true);
    auto appProfileQuota=std::make_shared<TLinkAppQueryProfile::LogQuota>();
    auto files=std::make_shared<TLinkJSSDK::Storage::FileRun>(bundle);
    auto createQuota=std::make_shared<TLinkJSSDK::Storage::CreateRunQuota>();
    auto images=std::make_shared<TLinkJSSDK::Image::Run>(imageDriver);
    auto frames=std::make_shared<TLinkJSSDK::Frame::Run>(frameDriver,images);
    struct ActiveScope {
        std::shared_ptr<std::atomic<bool>> value;TLinkJSSDK::Touch::DriverPtr driver;TLinkJSSDK::App::ProviderPtr app;TLinkJSSDK::Device::ProviderPtr device;
        std::shared_ptr<TLinkJSSDK::Storage::FileRun> files;std::shared_ptr<TLinkJSSDK::Frame::Run> frames;
        std::shared_ptr<TLinkJSSDK::Image::Run> images;TLinkJSSDK::Feedback::ProviderPtr feedback;M::ProviderPtr modal;Launch::ProviderPtr appOpen;URL::ProviderPtr appURL;
        ~ActiveScope(){value->store(false,std::memory_order_release);files->closeAll();frames->closeAll();images->closeAll();if(feedback)feedback->close();if(modal)modal->close();if(appOpen)appOpen->close();if(appURL)appURL->close();if(device)device->close();if(app)app->close();if(driver){try{TLinkJSSDK::Touch::SafeDriver safe(*driver);safe.close();}catch(...){}}}
    } activeScope{active,driver,appProvider,deviceProvider,files,frames,images,feedbackProvider,modalProvider,appOpenProvider,appURLProvider};
    NSString *(^pollStop)(void)=^NSString *{
        if(!active->load(std::memory_order_acquire))return @"cancelled";
        NSString *code=stop();if(code)return code;
        const auto budget=TLinkCurrentNativeBudget();
        switch(budget?budget->reason():TLinkNativeStop::None){
            case TLinkNativeStop::Cancelled:return @"cancelled";case TLinkNativeStop::Deadline:return @"timeout";
            case TLinkNativeStop::OutputLimit:return @"output_limit";case TLinkNativeStop::None:return nil;
        }return @"cancelled";
    };
    host[@"appOpen"]=^NSDictionary *(JSValue *options){
        if(!active->load(std::memory_order_acquire))return Launch::failure(Launch::Code::Cancelled);
        if(!appOpenDeclared)return Launch::failure(Launch::Code::PermissionDenied);
        return Launch::invoke([options toObject],appOpenProvider,[active,stop]{
            return active->load(std::memory_order_acquire)?Launch::stopped(stop()):Launch::Code::Cancelled;
        });
    };
    host[@"appCanHandleURL"]=^NSDictionary *(JSValue *options){
        if(NSString *code=pollStop())return SDKFailure(code);
        if(!appURLDeclared)return URL::failure(URL::Code::PermissionDenied);
        if(![options isObject])return URL::failure(URL::Code::InvalidArgument);
        return URL::invoke([options toObject],appURLProvider,[pollStop]{return TLinkJSSDK::App::stopped(pollStop());});
    };
    host[@"feedbackToast"]=^NSDictionary *(JSValue *options){
        using FeedbackCode=TLinkJSSDK::Feedback::Code;
        if(!active->load(std::memory_order_acquire))return TLinkJSSDK::Feedback::failure(FeedbackCode::Cancelled);
        if(!toastDeclared)return TLinkJSSDK::Feedback::failure(FeedbackCode::PermissionDenied);
        return TLinkJSSDK::Feedback::invoke([options toObject],feedbackProvider,[active,stop]{
            return active->load(std::memory_order_acquire)?TLinkJSSDK::Feedback::stopped(stop()):FeedbackCode::Cancelled;
        });
    };
    host[@"feedbackAlert"]=^NSDictionary *(JSValue *options){
        if(!active->load(std::memory_order_acquire))return M::failure(M::Code::Cancelled);
        if(!alertDeclared)return M::failure(M::Code::PermissionDenied);
        return M::invoke(M::Kind::Alert,[options toObject],modalProvider,[active,stop]{
            return active->load(std::memory_order_acquire)?TLinkJSSDK::Feedback::stopped(stop()):M::Code::Cancelled;
        },mayLog,log);
    };
    host[@"feedbackDialog"]=^NSDictionary *(JSValue *options){
        if(!active->load(std::memory_order_acquire))return M::failure(M::Code::Cancelled);
        if(!dialogDeclared)return M::failure(M::Code::PermissionDenied);
        return M::invoke(M::Kind::Dialog,[options toObject],modalProvider,[active,stop]{
            return active->load(std::memory_order_acquire)?TLinkJSSDK::Feedback::stopped(stop()):M::Code::Cancelled;
        },mayLog,log);
    };
    NSMutableArray *touchOperations=[NSMutableArray array];
    size_t operationCount=0;const auto contracts=TLinkJSSDK::Contracts(operationCount);
    for(size_t i=0;i<operationCount;++i)if(TLinkJSSDK::Touch::operation(contracts[i].operation)){
        NSString *name=[NSString stringWithUTF8String:contracts[i].name];
        [touchOperations addObject:@{@"id":@(static_cast<unsigned>(contracts[i].operation)),@"name":[name substringFromIndex:6],
            @"capability":[NSString stringWithUTF8String:contracts[i].capability]}];
    }
    host[@"touchOperations"]=touchOperations;
    host[@"touch"]=^NSDictionary *(JSValue *operation,JSValue *value){
        if(!active->load(std::memory_order_acquire))return SDKFailure(@"cancelled");
        NSString *code=stop();if(code)return SDKFailure(code);
        double idValue=[operation isNumber]?[operation toDouble]:-1;
        if(!std::isfinite(idValue)||idValue<0||idValue>65535||std::floor(idValue)!=idValue)
            return @{@"ok":@NO,@"code":@"invalid_argument",@"error":@"Invalid touch operation",@"retryable":@NO};
        auto op=static_cast<TLinkJSSDK::Operation>(static_cast<uint16_t>(idValue));
        if(!TLinkJSSDK::Touch::operation(op))return @{@"ok":@NO,@"code":@"invalid_argument",@"error":@"Invalid touch operation",@"retryable":@NO};
        return TLinkJSSDK::Touch::invoke(op,[value toObject],driver);
    };
    host[@"touchZoom"]=^NSDictionary *(JSValue *options){
        using ZoomCode=TLinkJSSDK::Touch::Code;
        if(!active->load(std::memory_order_acquire))return TLinkJSSDK::Zoom::failure(ZoomCode::Cancelled);
        if(![bundle.manifest[@"requiredCapabilities"] containsObject:@"touch.zoom"]&&
            ![bundle.manifest[@"optionalCapabilities"] containsObject:@"touch.zoom"])return TLinkJSSDK::Zoom::failure(ZoomCode::PermissionDenied);
        if(![execution isEqual:@"native"]||(![platform isEqual:@"rootfull"]&&![platform isEqual:@"trollstore"]))
            return TLinkJSSDK::Zoom::failure(ZoomCode::Unsupported);
        if(NSString *code=pollStop())return TLinkJSSDK::Zoom::failure(TLinkJSSDK::Zoom::stopped(code));
        return TLinkJSSDK::Zoom::invoke([options toObject],driver);
    };
    host[@"systemInfo"]=^NSDictionary *(JSValue *arguments){
        if(!active->load(std::memory_order_acquire))return SDKFailure(@"cancelled");
        return TLinkJSSDK::SystemInfo::invoke([arguments toObject],[stop]{return stop();});
    };
    host[@"screenSize"]=^NSDictionary *(JSValue *arguments){
        if(!active->load(std::memory_order_acquire))return SDKFailure(@"cancelled");
        return TLinkJSSDK::Device::invokeScreen([arguments toObject],deviceProvider,[active,stop]{
            return active->load(std::memory_order_acquire)?TLinkJSSDK::App::stopped(stop()):TLinkJSSDK::Device::Code::Cancelled;
        });
    };
    host[@"screenGeometry"]=^NSDictionary *(JSValue *arguments){
        if(!active->load(std::memory_order_acquire))return SDKFailure(@"cancelled");
        return TLinkJSSDK::Device::invokeGeometry([arguments toObject],deviceProvider,[active,stop]{
            return active->load(std::memory_order_acquire)?TLinkJSSDK::App::stopped(stop()):TLinkJSSDK::Device::Code::Cancelled;
        });
    };
    host[@"screenCoordinateBasis"]=^NSDictionary *(JSValue *arguments){
        if(NSString *code=pollStop())return SDKFailure(code);
        if(![arguments isArray])return TLinkJSSDK::Device::failure(TLinkJSSDK::Device::Code::InvalidArgument);
        if(![bundle.manifest[@"requiredCapabilities"] containsObject:@"screen.coordinateBasis"]&&
            ![bundle.manifest[@"optionalCapabilities"] containsObject:@"screen.coordinateBasis"])return TLinkJSSDK::Device::failure(TLinkJSSDK::Device::Code::PermissionDenied);
        if(![execution isEqual:@"native"]||(![platform isEqual:@"rootfull"]&&![platform isEqual:@"trollstore"]))
            return TLinkJSSDK::Device::failure(TLinkJSSDK::Device::Code::Unsupported);
        return TLinkJSSDK::CoordinateBasis::invokeCoordinateBasis([arguments toObject],[deviceProvider,pollStop]()->NSString *{
            if(NSString *code=pollStop())return code;
            const auto code=TLinkJSSDK::Device::availability(deviceProvider,TLinkJSSDK::Operation::ScreenGeometry);
            if(code!=TLinkJSSDK::Device::Code::OK)return [NSString stringWithUTF8String:TLinkJSSDK::App::name(code)];
            return pollStop();
        });
    };
    host[@"systemBattery"]=^NSDictionary *(JSValue *arguments){
        if(!active->load(std::memory_order_acquire))return SDKFailure(@"cancelled");
        return TLinkJSSDK::Device::invokeBattery([arguments toObject],deviceProvider,[active,stop]{
            return active->load(std::memory_order_acquire)?TLinkJSSDK::App::stopped(stop()):TLinkJSSDK::Device::Code::Cancelled;
        });
    };
    host[@"systemStatus"]=^NSDictionary *(JSValue *arguments){
        if(!active->load(std::memory_order_acquire))return SDKFailure(@"cancelled");
        return TLinkJSSDK::Device::invokeStatus([arguments toObject],deviceProvider,[active,stop]{
            return active->load(std::memory_order_acquire)?TLinkJSSDK::App::stopped(stop()):TLinkJSSDK::Device::Code::Cancelled;
        });
    };
    host[@"settingsRead"]=^NSDictionary *(JSValue *arguments){
        if(!active->load(std::memory_order_acquire))return SDKFailure(@"cancelled");
        return TLinkJSSDK::Device::invokeSettings([arguments toObject],deviceProvider,[active,stop]{
            return active->load(std::memory_order_acquire)?TLinkJSSDK::App::stopped(stop()):TLinkJSSDK::Device::Code::Cancelled;
        });
    };
    host[@"appRunning"]=^NSDictionary *(JSValue *options){
        if(!active->load(std::memory_order_acquire))return SDKFailure(@"cancelled");
        return TLinkJSSDK::App::profiledBulk(TLinkJSSDK::Operation::AppRunning,*appProfileQuota,^BOOL{
            return active->load(std::memory_order_acquire)&&!stop()&&mayLog();
        },log,[options,appProvider,active,stop]{return TLinkJSSDK::App::invoke([options toObject],appProvider,[active,stop]{
            return active->load(std::memory_order_acquire)?TLinkJSSDK::App::stopped(stop()):TLinkJSSDK::App::Code::Cancelled;
        });});
    };
    host[@"appFrontmost"]=^NSDictionary *(JSValue *arguments){
        if(!active->load(std::memory_order_acquire))return SDKFailure(@"cancelled");
        if(![bundle.manifest[@"requiredCapabilities"] containsObject:@"app.frontmost"]&&![bundle.manifest[@"optionalCapabilities"] containsObject:@"app.frontmost"])
            return TLinkJSSDK::App::failure(TLinkJSSDK::App::Code::PermissionDenied);
        if(!frontmostRunBound)return TLinkJSSDK::App::failure(TLinkJSSDK::App::Code::OwnerMismatch);
        return TLinkJSSDK::App::invokeFrontmost([arguments toObject],appProvider,[active,stop]{
            return active->load(std::memory_order_acquire)?TLinkJSSDK::App::stopped(stop()):TLinkJSSDK::App::Code::Cancelled;
        });
    };
    host[@"appInfo"]=^NSDictionary *(JSValue *bundleId){
        if(!active->load(std::memory_order_acquire))return SDKFailure(@"cancelled");
        return TLinkJSSDK::App::invokeInfo([bundleId toObject],appProvider,[active,stop]{
            return active->load(std::memory_order_acquire)?TLinkJSSDK::App::stopped(stop()):TLinkJSSDK::App::Code::Cancelled;
        });
    };
    host[@"appState"]=^NSDictionary *(JSValue *bundleId){
        if(!active->load(std::memory_order_acquire))return SDKFailure(@"cancelled");
        return TLinkJSSDK::App::invokeState([bundleId toObject],appProvider,[active,stop]{
            return active->load(std::memory_order_acquire)?TLinkJSSDK::App::stopped(stop()):TLinkJSSDK::App::Code::Cancelled;
        });
    };
    host[@"appList"]=^NSDictionary *(JSValue *options){
        if(!active->load(std::memory_order_acquire))return SDKFailure(@"cancelled");
        return TLinkJSSDK::App::profiledBulk(TLinkJSSDK::Operation::AppList,*appProfileQuota,^BOOL{
            return active->load(std::memory_order_acquire)&&!stop()&&mayLog();
        },log,[options,appProvider,active,stop]{return TLinkJSSDK::App::invokeList([options toObject],appProvider,[active,stop]{
            return active->load(std::memory_order_acquire)?TLinkJSSDK::App::stopped(stop()):TLinkJSSDK::App::Code::Cancelled;
        });});
    };
    host[@"stopCode"]=pollStop;
#if defined(TLINK_SDK_AX_EXISTING_READ_LANE) && TLINK_SDK_AX_EXISTING_READ_LANE == 1
    if([execution isEqual:@"native"]){
        const auto registeredUI=TLinkJSSDK::UIBatch::registered(platform,execution);
        if(registeredUI&&frontmostRunBound){
            namespace UI=TLinkJSSDK::UIBatch;
            namespace U=TLinkJSSDK::UIReady;
            std::string session=platform.UTF8String?:"",run=appRun;
            const auto separator=run.find(':');
            if(separator!=std::string::npos){session=run.substr(0,separator);run=run.substr(separator+1);}
            const U::Owner uiOwner{session,run,1};
            if(U::validOwner(uiOwner))host[@"uiBatch"]=^NSDictionary *(JSValue *kindValue,JSValue *targetValue,JSValue *options,JSValue *deadlineValue){
                if(NSString *code=pollStop())return SDKFailure(code);
                if(![kindValue isString]||![targetValue isString]||![deadlineValue isNumber])return U::failure(U::Code::InvalidArgument);
                NSString *target=[targetValue toString];
                if(![bundle.manifest[@"uiTargets"] isKindOfClass:NSArray.class]||
                    ![bundle.manifest[@"uiTargets"] containsObject:target])return U::failure(U::Code::PermissionDenied);
                NSString *kind=[kindValue toString];const auto op=UI::operationForKind(kind);
                if(!UI::operation(op))return U::failure(U::Code::InvalidArgument);
                const char *capName=nullptr;size_t count=0;const auto contracts=TLinkJSSDK::Contracts(count);
                for(size_t i=0;i<count;++i)if(contracts[i].operation==op){capName=contracts[i].capability;break;}
                if(!capName)return U::failure(U::Code::Unsupported);
                NSString *name=[NSString stringWithUTF8String:capName];
                NSMutableArray *required=[@[@"runtime.capabilities",@"app.frontmost",@"app.state",name] mutableCopy];
                if([name hasPrefix:@"wait."]||[name isEqual:@"ui.tap"])[required addObject:@"ui.find"];
                if([name isEqual:@"ui.tap"])[required addObject:@"touch.tap"];
                for(NSString *cap in required)if(![bundle.manifest[@"requiredCapabilities"] containsObject:cap]&&
                    ![bundle.manifest[@"optionalCapabilities"] containsObject:cap])return U::failure(U::Code::PermissionDenied);
                const double ms=[deadlineValue toDouble];
                if(!std::isfinite(ms)||ms<0||ms>double(INT64_MAX/1000000)||std::floor(ms)!=ms)return U::failure(U::Code::InvalidArgument);
                const uint64_t deadline=uint64_t(ms)*1000000;
                const bool keypadAllowed=[bundle.manifest[@"uiPublicKeypadTargets"] isKindOfClass:NSArray.class]&&
                    [bundle.manifest[@"uiPublicKeypadTargets"] containsObject:target];
                return UI::invoke(kind,target,[options toObject],uiOwner,UI::registeredFactory(registeredUI,op,keypadAllowed),
                    [pollStop]{return UI::stopName(pollStop());},deadline);
            };
        }
        host[@"axRootProbe"]=^NSDictionary *(JSValue *bundleId){
            if(NSString *code=pollStop())return SDKFailure(code);
            if(![bundleId isString])return TLinkJSSDK::App::failure(TLinkJSSDK::App::Code::InvalidArgument);
            for(NSString *name in @[@"runtime.capabilities",@"app.frontmost",@"app.state"])
                if(![bundle.manifest[@"requiredCapabilities"] containsObject:name]&&![bundle.manifest[@"optionalCapabilities"] containsObject:name])
                    return TLinkJSSDK::App::failure(TLinkJSSDK::App::Code::PermissionDenied);
            if(!frontmostRunBound)return TLinkJSSDK::App::failure(TLinkJSSDK::App::Code::OwnerMismatch);
            return TLinkJSSDK::AXProbe::invoke([bundleId toString],appProvider,[pollStop]{
                return TLinkJSSDK::App::stopped(pollStop());
            },[appProvider]{
                using namespace TLinkJSSDK;
                const auto state=App::observationAvailability(appProvider,Operation::AppState);
                if(state!=App::Code::OK)return state;
                return App::observationAvailability(appProvider,Operation::AppFrontmost);
            });
        };
        host[@"legacyAXButton"]=^NSDictionary *(JSValue *digit){
            if(NSString *code=pollStop())return SDKFailure(code);
            if(![digit isString])return TLinkJSSDK::App::failure(TLinkJSSDK::App::Code::InvalidArgument);
            for(NSString *name in @[@"runtime.capabilities",@"app.frontmost",@"app.state"])
                if(![bundle.manifest[@"requiredCapabilities"] containsObject:name]&&![bundle.manifest[@"optionalCapabilities"] containsObject:name])
                    return TLinkJSSDK::App::failure(TLinkJSSDK::App::Code::PermissionDenied);
            if(!frontmostRunBound)return TLinkJSSDK::App::failure(TLinkJSSDK::App::Code::OwnerMismatch);
            return TLinkJSSDK::AXProbe::invoke(@"com.apple.calculator",appProvider,[pollStop]{
                return TLinkJSSDK::App::stopped(pollStop());
            },[appProvider]{
                using namespace TLinkJSSDK;
                const auto state=App::observationAvailability(appProvider,Operation::AppState);
                if(state!=App::Code::OK)return state;
                return App::observationAvailability(appProvider,Operation::AppFrontmost);
            },[digit toString]);
        };
    }
#endif
    host[@"waitAppProbe"]=^NSDictionary *(JSValue *bundleId,JSValue *mode,JSValue *deadline){
        if(NSString *code=pollStop())return SDKFailure(code);
        if(![bundleId isString]||![mode isString]||![deadline isNumber])return TLinkJSSDK::App::failure(TLinkJSSDK::App::Code::InvalidArgument);
        NSString *state=[mode toString];
        if([state isEqual:@"foreground"]){
            for(NSString *name in @[@"wait.app",@"app.frontmost"])
                if(![bundle.manifest[@"requiredCapabilities"] containsObject:name]&&![bundle.manifest[@"optionalCapabilities"] containsObject:name])
                    return TLinkJSSDK::App::failure(TLinkJSSDK::App::Code::PermissionDenied);
            if(!frontmostRunBound)return TLinkJSSDK::App::failure(TLinkJSSDK::App::Code::OwnerMismatch);
        }else if(![state isEqual:@"running"])return TLinkJSSDK::App::failure(TLinkJSSDK::App::Code::InvalidArgument);
        return TLinkJSSDK::App::invokeWaitAppProbe([bundleId toObject],[mode toObject],[deadline toObject],appProvider,
            [pollStop]{return TLinkJSSDK::App::stopped(pollStop());});
    };
    host[@"screenDescribe"]=^NSDictionary *(JSValue *options){
        if(NSString *code=pollStop())return SDKFailure(code);
        if(![options isObject])return TLinkJSSDK::Frame::failure(TLinkJSSDK::Frame::Code::InvalidArgument);
        return TLinkJSSDK::Frame::invokeDescribe(frames,[options toObject],bundle,
            [pollStop]{return TLinkJSSDK::App::stopped(pollStop());},appProvider,frontmostRunBound);
    };
    host[@"screenScreenshot"]=^NSDictionary *(JSValue *options){
        if(NSString *code=pollStop())return SDKFailure(code);
        if(![options isObject])return TLinkJSSDK::Frame::failure(TLinkJSSDK::Frame::Code::InvalidArgument);
        return TLinkJSSDK::Frame::invokeScreenshot(frames,[options toObject],bundle,createQuota,
            [pollStop]{return TLinkJSSDK::App::stopped(pollStop());});
    };
    host[@"screenCapture"]=^NSDictionary *(JSValue *input){
        if(NSString *code=pollStop())return SDKFailure(code);
        if(![bundle.manifest[@"requiredCapabilities"] containsObject:@"screen.capture"]&&![bundle.manifest[@"optionalCapabilities"] containsObject:@"screen.capture"])
            return TLinkJSSDK::Frame::failure(TLinkJSSDK::Frame::Code::PermissionDenied);
        return TLinkJSSDK::Frame::invokeCapture(frames,[input toObject],[pollStop]{return TLinkJSSDK::App::stopped(pollStop());});
    };
    host[@"framePick"]=^NSDictionary *(JSValue *token,JSValue *operation,JSValue *points){
        if(NSString *code=pollStop())return SDKFailure(code);
        if(![token isNumber]||![operation isNumber]||![points isArray])return TLinkJSSDK::Frame::failure(TLinkJSSDK::Frame::Code::InvalidArgument);
        const double value=[operation toDouble];if(value!=31&&value!=32)return TLinkJSSDK::Frame::failure(TLinkJSSDK::Frame::Code::InvalidArgument);
        NSString *name=value==31?@"frame.pickColor":@"frame.pickColors";
        NSDictionary *manifest=bundle.manifest;
        if((![manifest[@"requiredCapabilities"] containsObject:@"screen.capture"]&&![manifest[@"optionalCapabilities"] containsObject:@"screen.capture"])||
            (![manifest[@"requiredCapabilities"] containsObject:name]&&![manifest[@"optionalCapabilities"] containsObject:name]))
            return TLinkJSSDK::Frame::failure(TLinkJSSDK::Frame::Code::PermissionDenied);
        const auto op=static_cast<TLinkJSSDK::Operation>(static_cast<uint16_t>(value));
        return TLinkJSSDK::Frame::invokePick(frames,op,[token toObject],[points toObject],[pollStop]{return TLinkJSSDK::App::stopped(pollStop());});
    };
    host[@"frameScan"]=^NSDictionary *(JSValue *token,JSValue *operation,JSValue *options){
        if(NSString *code=pollStop())return SDKFailure(code);
        if(![token isNumber]||![operation isNumber]||![options isObject])return TLinkJSSDK::Frame::failure(TLinkJSSDK::Frame::Code::InvalidArgument);
        const double value=[operation toDouble];if(value!=33&&value!=34&&value!=35)return TLinkJSSDK::Frame::failure(TLinkJSSDK::Frame::Code::InvalidArgument);
        NSString *name=value==33?@"frame.findColor":value==35?@"frame.findMultiColor":@"frame.isColors";NSDictionary *manifest=bundle.manifest;
        if((![manifest[@"requiredCapabilities"] containsObject:@"screen.capture"]&&![manifest[@"optionalCapabilities"] containsObject:@"screen.capture"])||
            (![manifest[@"requiredCapabilities"] containsObject:name]&&![manifest[@"optionalCapabilities"] containsObject:name]))
            return TLinkJSSDK::Frame::failure(TLinkJSSDK::Frame::Code::PermissionDenied);
        const auto op=static_cast<TLinkJSSDK::Operation>(static_cast<uint16_t>(value));
        if(value==35)return TLinkJSSDK::Frame::invokeMulti(frames,[token toObject],[options toObject],[pollStop]{return TLinkJSSDK::App::stopped(pollStop());});
        return TLinkJSSDK::Frame::invokeScan(frames,op,[token toObject],[options toObject],[pollStop]{return TLinkJSSDK::App::stopped(pollStop());});
    };
    host[@"frameGeometry"]=^NSDictionary *(JSValue *token){
        if(NSString *code=pollStop())return SDKFailure(code);
        if(![token isNumber])return TLinkJSSDK::Frame::failure(TLinkJSSDK::Frame::Code::InvalidArgument);
        for(NSString *name in @[@"screen.capture",@"frame.geometry"])
            if(![bundle.manifest[@"requiredCapabilities"] containsObject:name]&&![bundle.manifest[@"optionalCapabilities"] containsObject:name])
                return TLinkJSSDK::Frame::failure(TLinkJSSDK::Frame::Code::PermissionDenied);
        return TLinkJSSDK::Frame::invokeFrameGeometry(frames,[token toObject],[pollStop]{return TLinkJSSDK::App::stopped(pollStop());});
    };
    host[@"frameClose"]=^NSDictionary *(JSValue *token){
        if(![token isNumber])return TLinkJSSDK::Frame::failure(TLinkJSSDK::Frame::Code::InvalidArgument);
        return TLinkJSSDK::Frame::invokeClose(frames,[token toObject]);
    };
    host[@"imageOpen"]=^NSDictionary *(JSValue *path){
        if(NSString *code=pollStop())return SDKFailure(code);
        if(![path isString])return TLinkJSSDK::Image::failure(TLinkJSSDK::Image::Code::InvalidArgument);
        if(![bundle.manifest[@"requiredCapabilities"] containsObject:@"image.open"]&&![bundle.manifest[@"optionalCapabilities"] containsObject:@"image.open"])
            return TLinkJSSDK::Image::failure(TLinkJSSDK::Image::Code::PermissionDenied);
        return TLinkJSSDK::Image::invokeOpen(images,bundle,[path toObject],[pollStop]{return TLinkJSSDK::App::stopped(pollStop());});
    };
    host[@"frameOCR"]=^NSDictionary *(JSValue *frameToken,JSValue *options){
        if(NSString *code=pollStop())return SDKFailure(code);
        if(![frameToken isNumber]||![options isObject])return TLinkJSSDK::Frame::failure(TLinkJSSDK::Frame::Code::InvalidArgument);
        for(NSString *name in @[@"screen.capture",@"ocr.tesseract"])
            if(![bundle.manifest[@"requiredCapabilities"] containsObject:name]&&![bundle.manifest[@"optionalCapabilities"] containsObject:name])
                return TLinkJSSDK::Frame::failure(TLinkJSSDK::Frame::Code::PermissionDenied);
        return TLinkJSSDK::Frame::invokeOCR(frames,[frameToken toObject],[options toObject],
            [pollStop]{return TLinkJSSDK::App::stopped(pollStop());});
    };
    host[@"frameMatch"]=^NSDictionary *(JSValue *frameToken,JSValue *imageToken,JSValue *options){
        if(NSString *code=pollStop())return SDKFailure(code);
        if(![frameToken isNumber]||![imageToken isNumber]||![options isObject])
            return TLinkJSSDK::Frame::failure(TLinkJSSDK::Frame::Code::InvalidArgument);
        for(NSString *name in @[@"screen.capture",@"frame.matchImage"])
            if(![bundle.manifest[@"requiredCapabilities"] containsObject:name]&&![bundle.manifest[@"optionalCapabilities"] containsObject:name])
                return TLinkJSSDK::Frame::failure(TLinkJSSDK::Frame::Code::PermissionDenied);
        const BOOL assetDeclared=[bundle.manifest[@"requiredCapabilities"] containsObject:@"image.open"]||[bundle.manifest[@"optionalCapabilities"] containsObject:@"image.open"];
        const BOOL cropDeclared=[bundle.manifest[@"requiredCapabilities"] containsObject:@"frame.crop"]||[bundle.manifest[@"optionalCapabilities"] containsObject:@"frame.crop"];
        if(!assetDeclared&&!cropDeclared)return TLinkJSSDK::Frame::failure(TLinkJSSDK::Frame::Code::PermissionDenied);
        return TLinkJSSDK::Frame::invokeMatch(frames,images,[frameToken toObject],[imageToken toObject],[options toObject],assetDeclared,cropDeclared,
            [pollStop]{return TLinkJSSDK::App::stopped(pollStop());});
    };
    host[@"waitImageProbe"]=^NSDictionary *(JSValue *imageToken,JSValue *options,JSValue *deadline){
        if(NSString *code=pollStop())return SDKFailure(code);
        if(![imageToken isNumber]||![options isObject]||![deadline isNumber])
            return TLinkJSSDK::Frame::failure(TLinkJSSDK::Frame::Code::InvalidArgument);
        for(NSString *name in @[@"wait.image",@"screen.capture",@"frame.matchImage"])
            if(![bundle.manifest[@"requiredCapabilities"] containsObject:name]&&![bundle.manifest[@"optionalCapabilities"] containsObject:name])
                return TLinkJSSDK::Frame::failure(TLinkJSSDK::Frame::Code::PermissionDenied);
        const BOOL assetDeclared=[bundle.manifest[@"requiredCapabilities"] containsObject:@"image.open"]||[bundle.manifest[@"optionalCapabilities"] containsObject:@"image.open"];
        const BOOL cropDeclared=[bundle.manifest[@"requiredCapabilities"] containsObject:@"frame.crop"]||[bundle.manifest[@"optionalCapabilities"] containsObject:@"frame.crop"];
        if(!assetDeclared&&!cropDeclared)return TLinkJSSDK::Frame::failure(TLinkJSSDK::Frame::Code::PermissionDenied);
        return TLinkJSSDK::Frame::invokeWaitImageProbe(frames,images,[imageToken toObject],[options toObject],[deadline toObject],assetDeclared,cropDeclared,
            [pollStop]{return TLinkJSSDK::App::stopped(pollStop());});
    };
    host[@"waitTextProbe"]=^NSDictionary *(JSValue *ocrOptions,JSValue *textOptions,JSValue *deadline){
        if(NSString *code=pollStop())return SDKFailure(code);
        if(![ocrOptions isObject]||![textOptions isObject]||![deadline isNumber])
            return TLinkJSSDK::Frame::failure(TLinkJSSDK::Frame::Code::InvalidArgument);
        for(NSString *name in @[@"wait.text",@"screen.capture",@"ocr.tesseract"])
            if(![bundle.manifest[@"requiredCapabilities"] containsObject:name]&&![bundle.manifest[@"optionalCapabilities"] containsObject:name])
                return TLinkJSSDK::Frame::failure(TLinkJSSDK::Frame::Code::PermissionDenied);
        return TLinkJSSDK::Frame::invokeWaitTextProbe(frames,[ocrOptions toObject],[textOptions toObject],[deadline toObject],
            [pollStop]{return TLinkJSSDK::App::stopped(pollStop());});
    };
    host[@"frameCrop"]=^NSDictionary *(JSValue *frameToken,JSValue *region){
        if(NSString *code=pollStop())return SDKFailure(code);
        if(![frameToken isNumber]||![region isObject])return TLinkJSSDK::Frame::failure(TLinkJSSDK::Frame::Code::InvalidArgument);
        for(NSString *name in @[@"screen.capture",@"frame.crop"])
            if(![bundle.manifest[@"requiredCapabilities"] containsObject:name]&&![bundle.manifest[@"optionalCapabilities"] containsObject:name])
                return TLinkJSSDK::Frame::failure(TLinkJSSDK::Frame::Code::PermissionDenied);
        return TLinkJSSDK::Frame::invokeCrop(frames,images,[frameToken toObject],[region toObject],
            [pollStop]{return TLinkJSSDK::App::stopped(pollStop());});
    };
    host[@"imageClose"]=^NSDictionary *(JSValue *token){
        if(![token isNumber])return TLinkJSSDK::Image::failure(TLinkJSSDK::Image::Code::InvalidArgument);
        return TLinkJSSDK::Image::invokeClose(images,[token toObject]);
    };
    host[@"storageRead"]=^NSDictionary *(JSValue *operation,JSValue *path){
        if(NSString *code=pollStop())return SDKFailure(code);
        const double value=[operation isNumber]?[operation toDouble]:-1;
        if(!std::isfinite(value)||value<0||value>65535||std::floor(value)!=value)return TLinkJSSDK::Storage::failure(@"invalid_argument");
        const auto op=static_cast<TLinkJSSDK::Operation>(static_cast<uint16_t>(value));
        if(op==TLinkJSSDK::Operation::StorageStat&&![bundle.manifest[@"requiredCapabilities"] containsObject:@"storage.stat"]&&
            ![bundle.manifest[@"optionalCapabilities"] containsObject:@"storage.stat"])return TLinkJSSDK::Storage::failure(@"permission_denied");
        if(op==TLinkJSSDK::Operation::StorageSha256&&![bundle.manifest[@"requiredCapabilities"] containsObject:@"storage.sha256"]&&
            ![bundle.manifest[@"optionalCapabilities"] containsObject:@"storage.sha256"])return TLinkJSSDK::Storage::failure(@"permission_denied");
        return TLinkJSSDK::Storage::invoke(op,[path toObject],bundle,[pollStop]{return pollStop();});
    };
    host[@"storageList"]=^NSDictionary *(JSValue *options){
        if(NSString *code=pollStop())return SDKFailure(code);
        if(![options isObject])return TLinkJSSDK::Storage::failure(@"invalid_argument");
        if(![bundle.manifest[@"requiredCapabilities"] containsObject:@"storage.list"]&&
            ![bundle.manifest[@"optionalCapabilities"] containsObject:@"storage.list"])return TLinkJSSDK::Storage::failure(@"permission_denied");
        return TLinkJSSDK::Storage::invokeList([options toObject],bundle,[pollStop]{return pollStop();});
    };
    host[@"storageCreate"]=^NSDictionary *(JSValue *operation,JSValue *path,JSValue *text){
        if(NSString *code=pollStop())return SDKFailure(code);
        const double value=[operation isNumber]?[operation toDouble]:-1;
        if(!std::isfinite(value)||value<0||value>65535||std::floor(value)!=value||![path isString]||![text isString])
            return TLinkJSSDK::Storage::failure(@"invalid_argument");
        const auto op=static_cast<TLinkJSSDK::Operation>(static_cast<uint16_t>(value));
        return TLinkJSSDK::Storage::invokeCreate(op,[path toObject],[text toObject],bundle,createQuota,[pollStop]{return pollStop();});
    };
    host[@"storageOpen"]=^NSDictionary *(JSValue *path,JSValue *mode){
        if(NSString *code=pollStop())return SDKFailure(code);
        if(![path isString]||![mode isString])return TLinkJSSDK::Storage::failure(@"invalid_argument");
        return files->open([path toObject],[mode toObject],[pollStop]{return pollStop();});
    };
    host[@"storageFileCall"]=^NSDictionary *(JSValue *token,JSValue *method,JSValue *arguments){
        if(![token isNumber]||![method isString]||![arguments isArray])return TLinkJSSDK::Storage::failure(@"invalid_argument");
        if([[method toString] isEqual:@"stat"]&&![bundle.manifest[@"requiredCapabilities"] containsObject:@"file.stat"]&&
            ![bundle.manifest[@"optionalCapabilities"] containsObject:@"file.stat"])return TLinkJSSDK::Storage::failure(@"permission_denied");
        if([[method toString] isEqual:@"readAtBase64"]){
            for(NSString *name in @[@"storage.open",@"file.readAtBase64"])
                if(![bundle.manifest[@"requiredCapabilities"] containsObject:name]&&![bundle.manifest[@"optionalCapabilities"] containsObject:name])
                    return TLinkJSSDK::Storage::failure(@"permission_denied");
        }
        return files->call([token toObject],[method toObject],[arguments toObject],[pollStop]{return pollStop();});
    };
    host[@"waitClock"]=^NSDictionary *{
        NSString *code=pollStop();if(code)return SDKFailure(code);
        return @{@"ok":@YES,@"code":@"ok",@"value":@(SDKNowMs())};
    };
    host[@"readModule"]=^NSDictionary *(NSString *path){
        if(!active->load(std::memory_order_acquire))return SDKFailure(@"cancelled");
        NSString *code=stop?stop():@"cancelled";
        return code?SDKFailure(code):[bundle moduleAtRelativePath:path];
    };
    host[@"sleep"]=^NSDictionary *(JSValue *value){
        if(!active->load(std::memory_order_acquire))return SDKFailure(@"cancelled");
        double ms=[value isNumber]?[value toDouble]:-1;
        if(!std::isfinite(ms)||ms<0||ms>TLinkJSSDK::MaxWaitDurationMs||std::floor(ms)!=ms)
            return @{@"ok":@NO,@"code":@"invalid_argument",@"error":@"Invalid milliseconds",@"retryable":@NO};
        uint64_t start=SDKNowMs();
        for(;;){
            NSString *code=pollStop();if(code)return SDKFailure(code);
            uint64_t elapsed=SDKNowMs()-start;
            if(elapsed>=(uint64_t)ms)return @{@"ok":@YES,@"code":@"ok",@"value":@{@"requestedMs":@(ms),@"elapsedMs":@(elapsed)}};
            [NSThread sleepForTimeInterval:(double)std::min<uint64_t>(50,(uint64_t)ms-elapsed)/1000.0];
        }
    };
    // Capture native sinks as lexical parameters; never publish legacy bridge
    // callbacks, manifest, include, global sleep or TLinkauto into the v2 context.
    JSValue *consoleFactory=[context evaluateScript:[NSString stringWithFormat:
        @"(function(_tlinkautoLog,_tlinkautoLogCanAccept){%@;return this.console;})",TLinkJSConsolePrelude()]];
    JSValue *consoleObject=[consoleFactory callWithArguments:@[[log copy],[mayLog copy]]];
    JSValue *arguments=[context evaluateScript:[NSString stringWithFormat:
        @"(function(){var module={exports:{}};%@;return module.exports;})()",TLinkJSArgumentsSource()]];
    JSValue *moduleFactory=[context evaluateScript:TLinkJSModuleLoaderSource()];
    JSValue *waitFactory=[context evaluateScript:TLinkJSWaitSource()];
    JSValue *bootstrap=[context evaluateScript:TLinkJSSDKBootstrapSource()];
    if(context.exception)return NO;
    JSValue *loader=[bootstrap callWithArguments:@[context.globalObject,host,arguments,moduleFactory,consoleObject,waitFactory]];
    if(context.exception)return NO;
    [loader invokeMethod:@"run" withArguments:@[]];
    return context.exception == nil && pollStop() == nil;
}
