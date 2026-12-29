#import <Foundation/Foundation.h>
#import <JavaScriptCore/JavaScriptCore.h>
#include "../shared/jsruntime/TLinkJSDeviceDarwin.h"
#include "../shared/jsruntime/TLinkJSDeviceBindings.h"
#include "../shared/jsruntime/TLinkJSStatusBindings.h"
#include "../shared/jsruntime/TLinkJSSettingsBindings.h"
#include "../shared/jsruntime/TLinkJSScreenBindings.h"
#include "../shared/jsruntime/TLinkJSAppDarwin.h"
#include "../shared/jsruntime/TLinkJSSDKBootstrap.h"
#include "../shared/TLinkRootfullLicensePolicy.h"
#include "../shared/TLinkLicenseVerifier.h"
#include "../shared/jsruntime/TLinkJSAppCachedAuthority.h"
#include <cassert>
#include <cstdio>
#include <limits>
namespace D=TLinkJSSDK::Device;
namespace S=TLinkSystemStatus;
namespace Q=TLinkDeviceSettings;
static bool licensed=true,monitoring=false,throwLevel=false,disableOnLevel=false,missingDevice=false;
static float level=-1;static NSInteger state=0;
static unsigned factoryCalls=0,monitorReads=0,levelReads=0,stateReads=0,writes=0,licenseCalls=0;
static D::Code stopped=D::Code::OK;
BOOL TLinkRootfullLicenseTaskAllowed(NSInteger task,NSString **error){(void)error;
    assert(task==25||task==32||task==33||task==53||task==34);++licenseCalls;return licensed;}
BOOL TLinkLicenseFeatureAllowed(NSString *feature,NSString **error){(void)error;assert([feature isEqual:@"automation"]);++licenseCalls;return licensed;}
// App registration is linked in this device fixture; the legacy counters
// above remain specific to the existing component license callbacks.
BOOL TLinkLicenseCachedAutomationAllowed(void){return licensed?YES:NO;}
BOOL TLinkRootfullLicenseCachedAutomationTaskAllowed(NSInteger task){assert(task==25||task==32||task==33||task==53);return licensed?YES:NO;}
TLinkLicenseAutomationAuthorization TLinkLicenseAutomationAuthorizationForOwner(NSString *owner){
    NSString *bound=[owner copy];
    return [^BOOL(NSString *candidate){return bound.length&&[bound isEqual:candidate]&&licensed?YES:NO;} copy];
}
@interface UIDevice:NSObject
+ (id)currentDevice;
- (BOOL)isBatteryMonitoringEnabled;
- (float)batteryLevel;
- (NSInteger)batteryState;
- (void)setBatteryMonitoringEnabled:(BOOL)value;
@end
@implementation UIDevice
+ (id)currentDevice{++factoryCalls;return missingDevice?nil:[UIDevice new];}
- (BOOL)isBatteryMonitoringEnabled{++monitorReads;return monitoring;}
- (float)batteryLevel{++levelReads;if(throwLevel)@throw [NSException exceptionWithName:@"fixture" reason:@"level" userInfo:nil];if(disableOnLevel)monitoring=false;return level;}
- (NSInteger)batteryState{++stateReads;return state;}
- (void)setBatteryMonitoringEnabled:(BOOL)value{++writes;monitoring=value;}
@end
static unsigned screenFactories=0,screenReads=0;
static bool nilScreen=false,badScreen=false,changingScreen=false,throwScreen=false,stopOnScreen=false;
static unsigned brightnessReads=0,brightnessWrites=0;
static CGFloat observedBrightness=0.25;
static bool changingBrightness=false,throwBrightness=false,stopOnBrightness=false;
@interface UIScreen:NSObject
+ (id)mainScreen;
- (CGRect)bounds;
- (CGRect)nativeBounds;
- (id)fixedCoordinateSpace;
- (CGFloat)scale;
- (CGFloat)nativeScale;
- (CGFloat)brightness;
- (void)setBrightness:(CGFloat)value;
@end
@implementation UIScreen
+ (id)mainScreen{++screenFactories;return nilScreen?nil:[UIScreen new];}
- (CGRect)bounds{return CGRectMake(0,0,360,640);}
- (id)fixedCoordinateSpace{return self;}
- (CGFloat)scale{return 3;}
- (CGFloat)nativeScale{return 3;}
- (CGFloat)brightness{++brightnessReads;if(stopOnBrightness)stopped=D::Code::Cancelled;
    if(throwBrightness)@throw [NSException exceptionWithName:@"fixture" reason:@"brightness" userInfo:nil];
    return changingBrightness?(brightnessReads%2?0.25:0.75):observedBrightness;}
- (void)setBrightness:(CGFloat)value{++brightnessWrites;observedBrightness=value;}
- (CGRect)nativeBounds{++screenReads;if(stopOnScreen)stopped=D::Code::Cancelled;
    if(throwScreen)@throw [NSException exceptionWithName:@"fixture" reason:@"screen" userInfo:nil];
    return CGRectMake(badScreen?1:0,0,changingScreen?1080+screenReads:1080,1920);}
@end
// Current production registration blocks; metadata/device callbacks are real.
#include "SDKAppRootRegistration.inc"
#include "SDKAppTrollRegistration.inc"
static NSDictionary *query(const D::ProviderPtr &provider){return D::invokeBattery(@[],provider,[]{return stopped;});}
static NSDictionary *screenQuery(const D::ProviderPtr &provider){return D::invokeScreen(@[],provider,[]{return stopped;});}
int main(){@autoreleasepool{
    assert(!factoryCalls&&!monitorReads&&!levelReads&&!stateReads&&!writes&&!licenseCalls);
    assert(!screenFactories&&!screenReads&&!brightnessReads&&!brightnessWrites);
    assert(D::Darwin::screenSupport()==D::Code::OK&&!screenFactories&&!screenReads);
    assert(D::Darwin::screenSupportWithClass(Nil)==D::Code::Unsupported);
    assert(D::Darwin::screenSupportWithClass(NSObject.class)==D::Code::Unsupported);
    assert(D::Darwin::supported(UIDevice.class)&&!factoryCalls); // Metadata discovery never samples.
    TLinkRegisterSDKAppRunningRoot();auto provider=D::nativeProvider("rootfull","native");assert(provider);
    NSDictionary *caps=TLinkJSSDKCapabilities(@"rootfull",@"native");
    assert([caps[@"features"][@"screen.size"][@"backendAvailable"] boolValue]&&!screenFactories&&!screenReads&&!factoryCalls);
    NSDictionary *geometryCaps=caps[@"features"][@"screen.geometry"];
    assert([geometryCaps[@"backendAvailable"] boolValue]&&[geometryCaps[@"supportedQueries"] isEqual:@[@"liveDisplay"]]);
    assert(![geometryCaps[@"frameQueries"] boolValue]&&![geometryCaps[@"conversion"] boolValue]&&![geometryCaps[@"requiresCapture"] boolValue]);
    assert(!screenFactories&&!screenReads&&!factoryCalls);
    NSDictionary *reply=query(provider);
    assert([reply[@"ok"] boolValue]&&![reply[@"value"][@"monitoringEnabled"] boolValue]);
    assert(reply[@"value"][@"levelPercent"]==NSNull.null&&reply[@"value"][@"charging"]==NSNull.null);
    assert(!levelReads&&!stateReads&&!writes&&factoryCalls==1);
    const unsigned before=factoryCalls;
    for(id args in @[@[@1],@{},NSNull.null])assert([D::invokeBattery(args,provider,[]{return stopped;})[@"code"] isEqual:@"invalid_argument"]);
    assert(factoryCalls==before);
    monitoring=true;level=0;state=1;reply=query(provider);
    assert([reply[@"value"][@"levelPercent"] doubleValue]==0&&![reply[@"value"][@"charging"] boolValue]);
    level=1;state=3;reply=query(provider);
    assert([reply[@"value"][@"levelPercent"] doubleValue]==100&&[reply[@"value"][@"batteryState"] isEqual:@"full"]);
    level=-1;state=0;reply=query(provider);
    assert(reply[@"value"][@"levelPercent"]==NSNull.null&&reply[@"value"][@"charging"]==NSNull.null);
    level=std::numeric_limits<float>::quiet_NaN();state=NSIntegerMax;reply=query(provider);
    assert([reply[@"ok"] boolValue]&&reply[@"value"][@"levelPercent"]==NSNull.null&&[reply[@"value"][@"chargingStatus"] isEqual:@"unavailable"]);
    level=0.5;state=2;disableOnLevel=true;reply=query(provider);disableOnLevel=false;
    assert(![reply[@"value"][@"monitoringEnabled"] boolValue]&&reply[@"value"][@"levelPercent"]==NSNull.null);
    monitoring=true;throwLevel=true;assert([query(provider)[@"code"] isEqual:@"backend_unavailable"]);throwLevel=false;
    assert(!S::pending()&&!TLinkCurrentNativeBudget()&&!writes);
    missingDevice=true;assert([query(provider)[@"code"] isEqual:@"backend_unavailable"]);missingDevice=false;
    licensed=false;const unsigned denied=factoryCalls;assert([query(provider)[@"code"] isEqual:@"license_required"]&&factoryCalls==denied);licensed=true;
    {auto parent=std::make_shared<TLinkNativeBudget>(nullptr,1,2048);TLinkNativeBudgetScope scope(parent);
        const unsigned old=factoryCalls;assert([query(provider)[@"code"] isEqual:@"timeout"]&&factoryCalls==old);}
    {auto parent=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(5),16);TLinkNativeBudgetScope scope(parent);
        assert([query(provider)[@"code"] isEqual:@"output_limit"]&&TLinkCurrentNativeBudget()==parent);}
    D::Battery sample;bool cancelled=false;const unsigned queued=factoryCalls;
    const D::Darwin::Deliver cancelBeforeDelivery=[&](dispatch_block_t read){cancelled=true;read();};
    assert(D::Darwin::readBatteryWithClass(UIDevice.class,sample,[&]{return cancelled;},cancelBeforeDelivery)==D::Code::Cancelled&&factoryCalls==queued);
    assert(D::Darwin::readBatteryWithClass(Nil,sample,[]{return false;})==D::Code::Unsupported);
    reply=screenQuery(provider);assert([reply[@"ok"] boolValue]&&[reply[@"value"][@"width"] doubleValue]==1080);
    assert([reply[@"value"][@"orientation"] isEqual:@"unknown"]&&reply[@"value"][@"capturePixels"]==NSNull.null);
    assert(screenFactories==2&&screenReads==2);
    const unsigned screenBefore=screenFactories;
    for(id args in @[@[@1],@{},NSNull.null])assert([D::invokeScreen(args,provider,[]{return stopped;})[@"code"] isEqual:@"invalid_argument"]);
    assert(screenFactories==screenBefore);
    {S::Admission a,b,c,d;assert(a&&b&&c&&d);
        assert([screenQuery(provider)[@"code"] isEqual:@"busy"]&&screenFactories==screenBefore);}
    nilScreen=true;assert([screenQuery(provider)[@"code"] isEqual:@"backend_unavailable"]);nilScreen=false;
    badScreen=true;assert([screenQuery(provider)[@"code"] isEqual:@"backend_unavailable"]);badScreen=false;
    changingScreen=true;assert([screenQuery(provider)[@"code"] isEqual:@"context_changed"]);changingScreen=false;
    throwScreen=true;assert([screenQuery(provider)[@"code"] isEqual:@"backend_unavailable"]);throwScreen=false;
    stopOnScreen=true;assert([screenQuery(provider)[@"code"] isEqual:@"cancelled"]);stopOnScreen=false;stopped=D::Code::OK;
    licensed=false;const unsigned screenDenied=screenFactories;
    assert([screenQuery(provider)[@"code"] isEqual:@"license_required"]&&screenFactories==screenDenied);licensed=true;
    {auto parent=std::make_shared<TLinkNativeBudget>(nullptr,1,2048);TLinkNativeBudgetScope scope(parent);
        assert([screenQuery(provider)[@"code"] isEqual:@"timeout"]&&screenFactories==screenDenied);}
    {auto parent=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(5),16);TLinkNativeBudgetScope scope(parent);
        assert([screenQuery(provider)[@"code"] isEqual:@"output_limit"]&&TLinkCurrentNativeBudget()==parent);}
    const unsigned beforeGeometry=screenFactories;
    reply=D::invokeGeometry(@[],provider,[]{return stopped;});
    assert([reply[@"ok"] boolValue]&&[reply[@"value"][@"schema"] isEqual:@"screen_geometry_v2"]&&screenFactories==beforeGeometry+2);
    assert([reply[@"value"][@"uiPoints"][@"width"] doubleValue]==360&&[reply[@"value"][@"referencePoints"][@"height"] doubleValue]==640);
    assert([reply[@"value"][@"nativeDisplayPixels"][@"width"] doubleValue]==1080&&[reply[@"value"][@"nativeScale"] doubleValue]==3);
    assert(reply[@"value"][@"capturePixels"]==NSNull.null&&reply[@"value"][@"capturePoints"]==NSNull.null);
    assert([reply[@"value"][@"renderPixels"][@"width"] doubleValue]==1080&&[reply[@"value"][@"renderPixels"][@"height"] doubleValue]==1920);
    assert([reply[@"value"][@"renderPixelsSource"] isEqual:@"UIScreen.bounds*UIScreen.scale"]&&![reply[@"value"][@"renderPixelsVerified"] boolValue]);
    assert(reply[@"value"][@"touchPixels"]==NSNull.null&&reply[@"value"][@"touchGeometryGeneration"]==NSNull.null);
    assert([reply[@"value"][@"touchPixelsSource"] isEqual:@"unavailable"]&&[reply[@"value"][@"touchMapping"] isEqual:@"unverified"]);
    assert([reply[@"value"][@"geometryGeneration"] unsignedLongLongValue]>0);
    // Independent configured input raster: read-only broker fixture, no touch permission/effect probe.
    unsigned touchReads=0,authorizations=0;
    TLinkJSSDK::Touch::NativeEndpoint touchEndpoint;
    touchEndpoint.platform=TLinkJSSDK::Touch::NativePlatform::Rootfull;
    touchEndpoint.authorize=[&]{++authorizations;return TLinkJSSDK::Touch::Code::PermissionDenied;};
    touchEndpoint.geometry=[&](double &w,double &h){++touchReads;w=1242;h=2208;return true;};
    TLinkJSSDK::Touch::installNativeEndpoint(std::move(touchEndpoint));
    const auto touchGeneration=TLinkJSSDK::Touch::nativeEndpointGeneration().load();
    reply=D::invokeGeometry(@[],provider,[]{return stopped;});
    assert([reply[@"ok"] boolValue]&&touchReads==2&&authorizations==0);
    assert([reply[@"value"][@"touchPixels"][@"width"] doubleValue]==1242&&[reply[@"value"][@"touchPixelsSource"] isEqual:@"numeric_touch_endpoint"]);
    assert([reply[@"value"][@"touchGeometryGeneration"] unsignedLongLongValue]==touchGeneration&&[reply[@"value"][@"touchMapping"] isEqual:@"unverified"]);
    TLinkJSSDK::Touch::installNativeEndpoint({});
    assert([reply[@"value"][@"orientation"] isEqual:@"unknown"]&&[reply[@"value"][@"uiMapping"] isEqual:@"unsupported"]);
    for(NSString *key in @[@"verified",@"deviceQualified",@"pixelsVerified",@"contextStable",@"rotationTracked",@"atomic"])
        assert(![reply[@"value"][key] boolValue]);
    const unsigned geometryDone=screenFactories;
    for(id args in @[@[@{}],@[@{@"frameId":@1}],@[@1],@{},NSNull.null])
        assert([D::invokeGeometry(args,provider,[]{return stopped;})[@"code"] isEqual:@"invalid_argument"]);
    assert([D::invokeScreen(@[],provider,[]{return stopped;},TLinkJSSDK::Operation::SettingsRead)[@"code"] isEqual:@"invalid_argument"]&&screenFactories==geometryDone);
    {S::Admission a,b,c,d;assert(a&&b&&c&&d);assert([D::invokeGeometry(@[],provider,[]{return stopped;})[@"code"] isEqual:@"busy"]&&screenFactories==geometryDone);}
    licensed=false;assert([D::invokeGeometry(@[],provider,[]{return stopped;})[@"code"] isEqual:@"license_required"]&&screenFactories==geometryDone);licensed=true;
    {auto parent=std::make_shared<TLinkNativeBudget>(nullptr,1,4096);TLinkNativeBudgetScope scope(parent);
        assert([D::invokeGeometry(@[],provider,[]{return stopped;})[@"code"] isEqual:@"timeout"]&&screenFactories==geometryDone);}
    {auto parent=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(5),16);TLinkNativeBudgetScope scope(parent);
        assert([D::invokeGeometry(@[],provider,[]{return stopped;})[@"code"] isEqual:@"output_limit"]&&TLinkCurrentNativeBudget()==parent);}
    nilScreen=true;assert([D::invokeGeometry(@[],provider,[]{return stopped;})[@"code"] isEqual:@"backend_unavailable"]);nilScreen=false;
    badScreen=true;assert([D::invokeGeometry(@[],provider,[]{return stopped;})[@"code"] isEqual:@"backend_unavailable"]);badScreen=false;
    changingScreen=true;assert([D::invokeGeometry(@[],provider,[]{return stopped;})[@"code"] isEqual:@"context_changed"]);changingScreen=false;
    throwScreen=true;assert([D::invokeGeometry(@[],provider,[]{return stopped;})[@"code"] isEqual:@"backend_unavailable"]);throwScreen=false;
    stopOnScreen=true;assert([D::invokeGeometry(@[],provider,[]{return stopped;})[@"code"] isEqual:@"cancelled"]);stopOnScreen=false;stopped=D::Code::OK;
    assert(!S::pending()&&!TLinkCurrentNativeBudget());
    monitoring=false;const unsigned statusBefore=factoryCalls;
    reply=D::invokeStatus(@[],provider,[]{return stopped;});
    assert([reply[@"ok"] boolValue]&&[reply[@"value"][@"schema"] isEqual:@"system_status_v2"]&&factoryCalls==statusBefore+2);
    assert(reply[@"value"][@"battery"][@"levelPercent"][@"value"]==NSNull.null&&![reply[@"value"][@"deviceQualified"] boolValue]&&!writes);
    for(NSDictionary *service in reply[@"value"][@"services"])assert([service[@"status"] isEqual:@"unknown"]&&![service[@"verified"] boolValue]);
    monitoring=true;level=1;state=3;reply=D::invokeStatus(@[],provider,[]{return stopped;});
    assert([reply[@"value"][@"battery"][@"levelPercent"][@"value"] doubleValue]==100&&[reply[@"value"][@"battery"][@"charging"][@"value"] boolValue]);
    state=NSIntegerMax;level=std::numeric_limits<float>::quiet_NaN();reply=D::invokeStatus(@[],provider,[]{return stopped;});
    assert([reply[@"value"][@"battery"][@"levelPercent"][@"status"] isEqual:@"unavailable"]&&reply[@"value"][@"battery"][@"charging"][@"value"]==NSNull.null);
    monitoring=false;state=2;level=0.5;
    const unsigned statusDone=factoryCalls;
    for(id args in @[@[@1],@{},NSNull.null])assert([D::invokeStatus(args,provider,[]{return stopped;})[@"code"] isEqual:@"invalid_argument"]);
    licensed=false;assert([D::invokeStatus(@[],provider,[]{return stopped;})[@"code"] isEqual:@"license_required"]&&factoryCalls==statusDone);licensed=true;
    {S::Admission a,b,c,d;assert(a&&b&&c&&d);assert([D::invokeStatus(@[],provider,[]{return stopped;})[@"code"] isEqual:@"busy"]&&factoryCalls==statusDone);}
    {auto parent=std::make_shared<TLinkNativeBudget>(nullptr,1,16384);TLinkNativeBudgetScope scope(parent);
        assert([D::invokeStatus(@[],provider,[]{return stopped;})[@"code"] isEqual:@"timeout"]&&factoryCalls==statusDone);}
    {auto parent=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(5),16);TLinkNativeBudgetScope scope(parent);
        assert([D::invokeStatus(@[],provider,[]{return stopped;})[@"code"] isEqual:@"output_limit"]&&TLinkCurrentNativeBudget()==parent);}
    D::Endpoint fixture;fixture.platform=D::Platform::Rootfull;fixture.authorize=[]{return D::Code::OK;};fixture.statusSupport=fixture.authorize;
    fixture.status=[](D::Status &out,const std::function<bool()> &){out.memory=true;out.physicalMemory=std::numeric_limits<uint64_t>::max();
        out.os=true;out.major=-1;out.storage.valid=true;out.storage.free=9;out.storage.total=1;return D::Code::OK;};
    D::installEndpoint(std::move(fixture));
    reply=D::invokeStatus(@[],D::nativeProvider("rootfull","native"),[]{return D::Code::OK;});
    assert([reply[@"value"][@"memory"][@"physicalBytes"][@"value"] isEqual:@"18446744073709551615"]);
    assert([reply[@"value"][@"osVersion"][@"status"] isEqual:@"unavailable"]&&reply[@"value"][@"storage"][@"totalBytes"]==NSNull.null);
    TLinkRegisterSDKAppRunningRoot();
    auto settingsProvider=D::nativeProvider("rootfull","native");assert(settingsProvider);
    const unsigned beforeSettings=brightnessReads;
    NSDictionary *settingsCaps=TLinkJSSDKCapabilities(@"rootfull",@"native")[@"features"][@"settings.read"];
    assert([settingsCaps[@"backendAvailable"] boolValue]&&brightnessReads==beforeSettings);
    reply=D::invokeSettings(@[],settingsProvider,[]{return stopped;});
    assert([reply[@"ok"] boolValue]&&[reply[@"value"][@"schema"] isEqual:@"device_settings_v2"]&&[reply[@"value"][@"readOnly"] boolValue]);
    assert([reply[@"value"][@"brightness"][@"value"] doubleValue]==0.25&&![reply[@"value"][@"brightness"][@"writeSupported"] boolValue]);
    for(NSString *key in @[@"absoluteVolume",@"rotationLock",@"autoBrightness",@"timezone"])
        assert([reply[@"value"][key][@"status"] isEqual:@"unsupported"]&&reply[@"value"][key][@"value"]==NSNull.null&&![reply[@"value"][key][@"writeSupported"] boolValue]);
    changingBrightness=true;reply=D::invokeSettings(@[],settingsProvider,[]{return stopped;});changingBrightness=false;
    assert([reply[@"value"][@"brightness"][@"status"] isEqual:@"inconsistent"]&&reply[@"value"][@"brightness"][@"value"]==NSNull.null);
    observedBrightness=std::numeric_limits<CGFloat>::quiet_NaN();reply=D::invokeSettings(@[],settingsProvider,[]{return stopped;});observedBrightness=0.25;
    assert([reply[@"value"][@"brightness"][@"status"] isEqual:@"unavailable"]&&reply[@"value"][@"brightness"][@"value"]==NSNull.null);
    throwBrightness=true;reply=D::invokeSettings(@[],settingsProvider,[]{return stopped;});throwBrightness=false;
    assert([reply[@"ok"] boolValue]&&[reply[@"value"][@"brightness"][@"status"] isEqual:@"unavailable"]);
    stopOnBrightness=true;assert([D::invokeSettings(@[],settingsProvider,[]{return stopped;})[@"code"] isEqual:@"cancelled"]);stopOnBrightness=false;stopped=D::Code::OK;
    const unsigned settingsDone=brightnessReads;
    for(id args in @[@[@1],@{},NSNull.null])assert([D::invokeSettings(args,settingsProvider,[]{return stopped;})[@"code"] isEqual:@"invalid_argument"]);
    licensed=false;assert([D::invokeSettings(@[],settingsProvider,[]{return stopped;})[@"code"] isEqual:@"license_required"]&&brightnessReads==settingsDone);licensed=true;
    {Q::Admission a,b,c,d;assert(a&&b&&c&&d);assert([D::invokeSettings(@[],settingsProvider,[]{return stopped;})[@"code"] isEqual:@"busy"]&&brightnessReads==settingsDone);}
    {auto parent=std::make_shared<TLinkNativeBudget>(nullptr,1,8192);TLinkNativeBudgetScope scope(parent);
        assert([D::invokeSettings(@[],settingsProvider,[]{return stopped;})[@"code"] isEqual:@"timeout"]&&brightnessReads==settingsDone);}
    {auto parent=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(5),16);TLinkNativeBudgetScope scope(parent);
        assert([D::invokeSettings(@[],settingsProvider,[]{return stopped;})[@"code"] isEqual:@"output_limit"]&&TLinkCurrentNativeBudget()==parent);}
    assert(!brightnessWrites&&!Q::pending());
    NSString *root=[NSTemporaryDirectory() stringByAppendingPathComponent:NSUUID.UUID.UUIDString];
    @try{
        assert([[NSFileManager defaultManager] createDirectoryAtPath:root withIntermediateDirectories:YES attributes:nil error:nil]);
        NSDictionary *manifest=@{@"name":@"Battery fixture",@"runtime":@"javascriptcore",@"apiVersion":@2,@"entry":@"main.js",
            @"coordinateSpace":@"native-pixels",@"execution":@"auto",@"profile":@"core",@"requiredCapabilities":@[@"system.battery",@"screen.size"],@"optionalCapabilities":@[]};
        assert([[NSJSONSerialization dataWithJSONObject:manifest options:0 error:nil] writeToFile:[root stringByAppendingPathComponent:@"manifest.json"] atomically:YES]);
        assert([@"this.battery=device.system.battery(); this.invalid=device.system.battery({}); this.screen=device.screen.size(); this.invalidScreen=device.screen.size(undefined);" writeToFile:[root stringByAppendingPathComponent:@"main.js"] atomically:YES encoding:NSUTF8StringEncoding error:nil]);
        NSError *error=nil;TLinkJSManifest *bundle=[TLinkJSManifest openBundle:root error:&error];assert(bundle);
        for(NSString *platform in @[@"rootfull",@"trollstore"]){
            if([platform isEqual:@"rootfull"])TLinkRegisterSDKAppRunningRoot();else TLinkRegisterSDKAppRunningTroll();
            monitoring=false;const unsigned initial=factoryCalls,initialScreen=screenFactories;JSContext *context=[JSContext new];
            assert(TLinkJSSDKRun(context,bundle,platform,@"native",@"battery",^NSString *{return nil;},
                ^(NSString *l,NSString *m){(void)l;(void)m;},^BOOL{return YES;}));
            assert([context[@"battery"][@"ok"] toBool]&&[context[@"battery"][@"value"][@"levelPercent"] isNull]&&factoryCalls==initial+1);
            assert([[context[@"invalid"][@"code"] toString] isEqual:@"invalid_argument"]);
            assert([context[@"screen"][@"ok"] toBool]&&[context[@"screen"][@"value"][@"width"] toDouble]==1080&&screenFactories==initialScreen+2);
            assert([[context[@"invalidScreen"][@"code"] toString] isEqual:@"invalid_argument"]);
            JSValue *late=[context[@"device"][@"system"] invokeMethod:@"battery" withArguments:@[]];
            assert([[late[@"code"] toString] isEqual:@"cancelled"]&&factoryCalls==initial+1);
            JSValue *lateScreen=[context[@"device"][@"screen"] invokeMethod:@"size" withArguments:@[]];
            assert([[lateScreen[@"code"] toString] isEqual:@"cancelled"]&&screenFactories==initialScreen+2);
            licensed=false;JSContext *deniedContext=[JSContext new];
            assert(!TLinkJSSDKRun(deniedContext,bundle,platform,@"native",@"denied",^NSString *{return nil;},
                ^(NSString *l,NSString *m){(void)l;(void)m;},^BOOL{return YES;}));
            assert(deniedContext.exception&&[deniedContext[@"battery"] isUndefined]&&factoryCalls==initial+1);licensed=true;
        }
        NSString *statusPath=[root stringByAppendingPathComponent:@"Status.tl"];
        assert([[NSFileManager defaultManager] createDirectoryAtPath:statusPath withIntermediateDirectories:YES attributes:nil error:nil]);
        NSMutableDictionary *statusManifest=[manifest mutableCopy];statusManifest[@"profile"]=@"rich";statusManifest[@"requiredCapabilities"]=@[@"system.status"];
        assert([[NSJSONSerialization dataWithJSONObject:statusManifest options:0 error:nil] writeToFile:[statusPath stringByAppendingPathComponent:@"manifest.json"] atomically:YES]);
        assert([@"this.result=device.system.status(); this.invalid=device.system.status(undefined);" writeToFile:[statusPath stringByAppendingPathComponent:@"main.js"] atomically:YES encoding:NSUTF8StringEncoding error:nil]);
        TLinkJSManifest *statusBundle=[TLinkJSManifest openBundle:statusPath error:&error];assert(statusBundle);
        for(NSString *platform in @[@"rootfull",@"trollstore"]){
            if([platform isEqual:@"rootfull"])TLinkRegisterSDKAppRunningRoot();else TLinkRegisterSDKAppRunningTroll();
            const unsigned before=factoryCalls;JSContext *context=[JSContext new];
            assert(TLinkJSSDKRun(context,statusBundle,platform,@"native",@"status",^NSString *{return nil;},
                ^(NSString *l,NSString *m){(void)l;(void)m;},^BOOL{return YES;}));
            assert([context[@"result"][@"ok"] toBool]&&[[context[@"result"][@"value"][@"schema"] toString] isEqual:@"system_status_v2"]&&factoryCalls==before+2);
            assert([[context[@"invalid"][@"code"] toString] isEqual:@"invalid_argument"]);
            JSValue *late=[context[@"device"][@"system"] invokeMethod:@"status" withArguments:@[]];
            assert([[late[@"code"] toString] isEqual:@"cancelled"]&&factoryCalls==before+2);
            licensed=false;JSContext *denied=[JSContext new];
            assert(!TLinkJSSDKRun(denied,statusBundle,platform,@"native",@"denied-status",^NSString *{return nil;},
                ^(NSString *l,NSString *m){(void)l;(void)m;},^BOOL{return YES;}));
            assert(denied.exception&&[denied[@"result"] isUndefined]&&factoryCalls==before+2);licensed=true;
        }
        TLinkRegisterSDKAppRunningRoot();const unsigned statusInitial=factoryCalls;JSContext *unsupportedStatus=[JSContext new];
        assert(!TLinkJSSDKRun(unsupportedStatus,statusBundle,@"rootfull",@"helper",@"no-status-rpc",^NSString *{return nil;},
            ^(NSString *l,NSString *m){(void)l;(void)m;},^BOOL{return YES;}));
        assert(unsupportedStatus.exception&&[unsupportedStatus[@"result"] isUndefined]&&factoryCalls==statusInitial);
        NSString *settingsPath=[root stringByAppendingPathComponent:@"Settings.tl"];
        assert([[NSFileManager defaultManager] createDirectoryAtPath:settingsPath withIntermediateDirectories:YES attributes:nil error:nil]);
        NSMutableDictionary *settingsManifest=[manifest mutableCopy];settingsManifest[@"profile"]=@"rich";settingsManifest[@"requiredCapabilities"]=@[@"settings.read"];
        assert([[NSJSONSerialization dataWithJSONObject:settingsManifest options:0 error:nil] writeToFile:[settingsPath stringByAppendingPathComponent:@"manifest.json"] atomically:YES]);
        assert([@"this.result=device.settings.read();this.invalid=device.settings.read({});" writeToFile:[settingsPath stringByAppendingPathComponent:@"main.js"] atomically:YES encoding:NSUTF8StringEncoding error:nil]);
        TLinkJSManifest *settingsBundle=[TLinkJSManifest openBundle:settingsPath error:&error];assert(settingsBundle);
        for(NSString *platform in @[@"rootfull",@"trollstore"]){
            if([platform isEqual:@"rootfull"])TLinkRegisterSDKAppRunningRoot();else TLinkRegisterSDKAppRunningTroll();
            const unsigned before=brightnessReads;JSContext *context=[JSContext new];
            assert(TLinkJSSDKRun(context,settingsBundle,platform,@"native",@"settings",^NSString *{return nil;},
                ^(NSString *l,NSString *m){(void)l;(void)m;},^BOOL{return YES;}));
            assert([context[@"result"][@"ok"] toBool]&&[[context[@"result"][@"value"][@"schema"] toString] isEqual:@"device_settings_v2"]&&brightnessReads==before+2);
            assert([[context[@"invalid"][@"code"] toString] isEqual:@"invalid_argument"]);
            JSValue *late=[context[@"device"][@"settings"] invokeMethod:@"read" withArguments:@[]];
            assert([[late[@"code"] toString] isEqual:@"cancelled"]&&brightnessReads==before+2);
            licensed=false;JSContext *denied=[JSContext new];
            assert(!TLinkJSSDKRun(denied,settingsBundle,platform,@"native",@"denied-settings",^NSString *{return nil;},
                ^(NSString *l,NSString *m){(void)l;(void)m;},^BOOL{return YES;}));
            assert(denied.exception&&[denied[@"result"] isUndefined]&&brightnessReads==before+2);licensed=true;
        }
        const unsigned settingsInitial=brightnessReads;JSContext *unsupportedSettings=[JSContext new];
        assert(!TLinkJSSDKRun(unsupportedSettings,settingsBundle,@"rootfull",@"helper",@"no-settings-rpc",^NSString *{return nil;},
            ^(NSString *l,NSString *m){(void)l;(void)m;},^BOOL{return YES;}));
        assert(unsupportedSettings.exception&&[unsupportedSettings[@"result"] isUndefined]&&brightnessReads==settingsInitial);
        NSString *geometryPath=[root stringByAppendingPathComponent:@"Geometry.tl"];
        assert([[NSFileManager defaultManager] createDirectoryAtPath:geometryPath withIntermediateDirectories:YES attributes:nil error:nil]);
        NSMutableDictionary *geometryManifest=[manifest mutableCopy];geometryManifest[@"profile"]=@"rich";geometryManifest[@"requiredCapabilities"]=@[@"screen.geometry"];
        assert([[NSJSONSerialization dataWithJSONObject:geometryManifest options:0 error:nil] writeToFile:[geometryPath stringByAppendingPathComponent:@"manifest.json"] atomically:YES]);
        assert([@"this.result=device.screen.geometry();this.invalid=device.screen.geometry({frameId:1});this.explicitUndefined=device.screen.geometry(undefined);" writeToFile:[geometryPath stringByAppendingPathComponent:@"main.js"] atomically:YES encoding:NSUTF8StringEncoding error:nil]);
        TLinkJSManifest *geometryBundle=[TLinkJSManifest openBundle:geometryPath error:&error];assert(geometryBundle);
        for(NSString *platform in @[@"rootfull",@"trollstore"]){
            if([platform isEqual:@"rootfull"])TLinkRegisterSDKAppRunningRoot();else TLinkRegisterSDKAppRunningTroll();
            const unsigned before=screenFactories;JSContext *context=[JSContext new];
            assert(TLinkJSSDKRun(context,geometryBundle,platform,@"native",@"geometry",^NSString *{return nil;},
                ^(NSString *l,NSString *m){(void)l;(void)m;},^BOOL{return YES;}));
            assert([context[@"result"][@"ok"] toBool]&&[[context[@"result"][@"value"][@"schema"] toString] isEqual:@"screen_geometry_v2"]&&screenFactories==before+2);
            assert([context[@"result"][@"value"][@"capturePixels"] isNull]&&![context[@"result"][@"value"][@"deviceQualified"] toBool]);
            assert([[context[@"invalid"][@"code"] toString] isEqual:@"invalid_argument"]&&[[context[@"explicitUndefined"][@"code"] toString] isEqual:@"invalid_argument"]);
            JSValue *late=[context[@"device"][@"screen"] invokeMethod:@"geometry" withArguments:@[]];
            assert([[late[@"code"] toString] isEqual:@"cancelled"]&&screenFactories==before+2);
            licensed=false;JSContext *denied=[JSContext new];
            assert(!TLinkJSSDKRun(denied,geometryBundle,platform,@"native",@"denied-geometry",^NSString *{return nil;},
                ^(NSString *l,NSString *m){(void)l;(void)m;},^BOOL{return YES;}));
            assert(denied.exception&&[denied[@"result"] isUndefined]&&screenFactories==before+2);licensed=true;
        }
        const unsigned geometryInitial=screenFactories;JSContext *unsupportedGeometry=[JSContext new];
        assert(!TLinkJSSDKRun(unsupportedGeometry,geometryBundle,@"rootfull",@"helper",@"no-geometry-rpc",^NSString *{return nil;},
            ^(NSString *l,NSString *m){(void)l;(void)m;},^BOOL{return YES;}));
        assert(unsupportedGeometry.exception&&[unsupportedGeometry[@"result"] isUndefined]&&screenFactories==geometryInitial);
        TLinkRegisterSDKAppRunningRoot();const unsigned initial=factoryCalls;JSContext *helper=[JSContext new];
        assert(!TLinkJSSDKRun(helper,bundle,@"rootfull",@"helper",@"no-battery-rpc",^NSString *{return nil;},
            ^(NSString *l,NSString *m){(void)l;(void)m;},^BOOL{return YES;}));
        assert(helper.exception&&[helper[@"battery"] isUndefined]&&factoryCalls==initial);
        D::Endpoint unavailable;unavailable.platform=D::Platform::Rootfull;unavailable.support=[]{return D::Code::Unsupported;};
        unavailable.authorize=[]{return D::Code::OK;};unavailable.battery=D::Darwin::readBattery;D::installEndpoint(std::move(unavailable));
        JSContext *missing=[JSContext new];
        assert(!TLinkJSSDKRun(missing,bundle,@"rootfull",@"native",@"no-ui",^NSString *{return nil;},
            ^(NSString *l,NSString *m){(void)l;(void)m;},^BOOL{return YES;}));
        assert(missing.exception&&[missing[@"battery"] isUndefined]&&factoryCalls==initial);
    }@finally{[[NSFileManager defaultManager] removeItemAtPath:root error:nil];}
    assert(!writes&&!brightnessWrites&&!S::pending()&&!Q::pending()&&!TLinkCurrentNativeBudget());
    puts("SDK v2 battery/screen/geometry/status/settings Foundation/JSCore/current registration and controlled getters PASS; iOS/device unqualified.");
}return 0;}
