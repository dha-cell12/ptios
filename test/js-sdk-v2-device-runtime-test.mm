#import <Foundation/Foundation.h>
#import <JavaScriptCore/JavaScriptCore.h>
#include "../shared/jsruntime/TLinkJSDeviceDarwin.h"
#include "../shared/jsruntime/TLinkJSDeviceBindings.h"
#include "../shared/jsruntime/TLinkJSAppDarwin.h"
#include "../shared/jsruntime/TLinkJSSDKBootstrap.h"
#include "../shared/TLinkRootfullLicensePolicy.h"
#include "../shared/TLinkLicenseVerifier.h"
#include <cassert>
#include <cstdio>
#include <limits>
namespace D=TLinkJSSDK::Device;
namespace S=TLinkSystemStatus;
static bool licensed=true,monitoring=false,throwLevel=false,disableOnLevel=false,missingDevice=false;
static float level=-1;static NSInteger state=0;
static unsigned factoryCalls=0,monitorReads=0,levelReads=0,stateReads=0,writes=0,licenseCalls=0;
static D::Code stopped=D::Code::OK;
BOOL TLinkRootfullLicenseTaskAllowed(NSInteger task,NSString **error){(void)error;
    assert(task==25||task==32||task==33||task==53);++licenseCalls;return licensed;}
BOOL TLinkLicenseFeatureAllowed(NSString *feature,NSString **error){(void)error;assert([feature isEqual:@"automation"]);++licenseCalls;return licensed;}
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
// Current production registration blocks; metadata/device callbacks are real.
#include "SDKAppRootRegistration.inc"
#include "SDKAppTrollRegistration.inc"
static NSDictionary *query(const D::ProviderPtr &provider){return D::invokeBattery(@[],provider,[]{return stopped;});}
int main(){@autoreleasepool{
    assert(!factoryCalls&&!monitorReads&&!levelReads&&!stateReads&&!writes&&!licenseCalls);
    assert(D::Darwin::supported(UIDevice.class)&&!factoryCalls); // Metadata discovery never samples.
    TLinkRegisterSDKAppRunningRoot();auto provider=D::nativeProvider("rootfull","native");assert(provider);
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
    NSString *root=[NSTemporaryDirectory() stringByAppendingPathComponent:NSUUID.UUID.UUIDString];
    @try{
        assert([[NSFileManager defaultManager] createDirectoryAtPath:root withIntermediateDirectories:YES attributes:nil error:nil]);
        NSDictionary *manifest=@{@"name":@"Battery fixture",@"runtime":@"javascriptcore",@"apiVersion":@2,@"entry":@"main.js",
            @"coordinateSpace":@"native-pixels",@"execution":@"auto",@"profile":@"core",@"requiredCapabilities":@[@"system.battery"],@"optionalCapabilities":@[]};
        assert([[NSJSONSerialization dataWithJSONObject:manifest options:0 error:nil] writeToFile:[root stringByAppendingPathComponent:@"manifest.json"] atomically:YES]);
        assert([@"this.battery=device.system.battery(); this.invalid=device.system.battery({});" writeToFile:[root stringByAppendingPathComponent:@"main.js"] atomically:YES encoding:NSUTF8StringEncoding error:nil]);
        NSError *error=nil;TLinkJSManifest *bundle=[TLinkJSManifest openBundle:root error:&error];assert(bundle);
        for(NSString *platform in @[@"rootfull",@"trollstore"]){
            if([platform isEqual:@"rootfull"])TLinkRegisterSDKAppRunningRoot();else TLinkRegisterSDKAppRunningTroll();
            monitoring=false;const unsigned initial=factoryCalls;JSContext *context=[JSContext new];
            assert(TLinkJSSDKRun(context,bundle,platform,@"native",@"battery",^NSString *{return nil;},
                ^(NSString *l,NSString *m){(void)l;(void)m;},^BOOL{return YES;}));
            assert([context[@"battery"][@"ok"] toBool]&&[context[@"battery"][@"value"][@"levelPercent"] isNull]&&factoryCalls==initial+1);
            assert([[context[@"invalid"][@"code"] toString] isEqual:@"invalid_argument"]);
            JSValue *late=[context[@"device"][@"system"] invokeMethod:@"battery" withArguments:@[]];
            assert([[late[@"code"] toString] isEqual:@"cancelled"]&&factoryCalls==initial+1);
            licensed=false;JSContext *deniedContext=[JSContext new];
            assert(!TLinkJSSDKRun(deniedContext,bundle,platform,@"native",@"denied",^NSString *{return nil;},
                ^(NSString *l,NSString *m){(void)l;(void)m;},^BOOL{return YES;}));
            assert(deniedContext.exception&&[deniedContext[@"battery"] isUndefined]&&factoryCalls==initial+1);licensed=true;
        }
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
    assert(!writes&&!S::pending()&&!TLinkCurrentNativeBudget());
    puts("SDK v2 battery Foundation/JSCore/current registration and read-only UIDevice-double checks PASS; iOS/device unqualified.");
}return 0;}
