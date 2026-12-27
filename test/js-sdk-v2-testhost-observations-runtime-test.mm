#import <Foundation/Foundation.h>
#import <JavaScriptCore/JavaScriptCore.h>
#include "../shared/jsruntime/TLinkJSSDKBootstrap.h"
#include "../shared/jsruntime/TLinkJSDeviceCore.h"
#include <cassert>
#include <cstring>
#include <iostream>
#include <limits>
#include <memory>

namespace D=TLinkJSSDK::Device;
namespace A=TLinkJSSDK::App;
namespace AQ=TLinkAppQueries;
namespace S=TLinkSystemStatus;
namespace Q=TLinkDeviceSettings;

static std::shared_ptr<unsigned> endpoint(NSString *platform,bool fail){
    const auto reads=std::make_shared<unsigned>(0);
    D::Endpoint e;
    e.platform=[platform isEqual:@"rootfull"]?D::Platform::Rootfull:D::Platform::TrollStore;
    e.authorize=[]{return D::Code::OK;};
    e.statusSupport=e.authorize;e.settingsSupport=e.authorize;e.screenSupport=e.authorize;
    e.screen=[reads,fail](D::Screen &out,const std::function<bool()> &stop){
        assert(stop&&!stop());++*reads;if(fail)return D::Code::BackendUnavailable;
        out.ui={390.5,844};out.fixed={844,390.5};out.nativePixels={1170,2532};out.scale=3;out.nativeScale=2.5;out.valid=true;
        return D::Code::OK;
    };
    e.settings=[reads,fail](D::Settings &out,const std::function<bool()> &stop){
        assert(stop&&!stop());++*reads;if(fail)return D::Code::BackendUnavailable;
        out.brightnessSupport=Q::State::Available;out.brightnessBefore=0.25;out.brightnessAfter=0.25;
        out.powerSupport=Q::State::Available;out.powerBefore=false;out.powerAfter=false;return D::Code::OK;
    };
    e.status=[reads,fail](D::Status &out,const std::function<bool()> &stop){
        assert(stop&&!stop());++*reads;if(fail)return D::Code::BackendUnavailable;
        out.os=true;out.major=17;out.minor=7;out.patch=2;
        out.machine=true;std::strcpy(out.hardwareMachine,"iPhone10,6");
        out.processors=true;out.processorsTotal=6;out.processorsActive=4;
        out.memory=true;out.physicalMemory=std::numeric_limits<uint64_t>::max();
        out.uptimeKnown=true;out.uptimeSeconds=123.5;
        out.storage={true,std::numeric_limits<uint64_t>::max(),std::numeric_limits<uint64_t>::max(),922337203685477580ULL};
        out.battery.support=S::State::Available;out.battery.monitoring=false;
        out.lowPower=S::State::Available;out.lowPowerEnabled=false;return D::Code::OK;
    };
    D::installEndpoint(std::move(e));
    A::Endpoint app;
    app.platform=[platform isEqual:@"rootfull"]?A::Platform::Rootfull:A::Platform::TrollStore;
    app.authorize=[]{return A::Code::OK;};
    app.running=[reads,fail](AQ::RunningObservation &out,const std::function<bool()> &stop){
        assert(stop&&!stop());++*reads;if(fail){out.support=AQ::Support::Unavailable;return;}
        AQ::Running row;row.kind=AQ::Kind::Application;row.before={"com.private.fixture",1234567,123};row.after=row.before;
        row.executableName="TestHostPrivate";row.registeredBefore="/fixture/TestHostPrivate";row.registeredAfter=row.registeredBefore;
        row.observedBefore=row.registeredBefore;row.observedAfter=row.observedBefore;
        assert(out.rows.add(row));
        AQ::Running rejected;assert(out.rows.add(rejected));
    };
    A::installEndpoint(std::move(app));return reads;
}
static NSString *copyProject(NSString *source,NSString *root,NSString *name,NSString *suffix){
    NSString *from=[source stringByAppendingPathComponent:[name stringByAppendingString:@".tl"]];
    NSString *to=[root stringByAppendingPathComponent:[NSString stringWithFormat:@"%@-%@.tl",name,suffix]];
    assert([[NSFileManager defaultManager] copyItemAtPath:from toPath:to error:nullptr]);
    return to;
}
static NSString *reportPath(NSString *bundle,NSString *name){
    NSString *file=@{@"DeviceSettings":@"testhost-device-settings-v2.json",@"SystemStatus":@"testhost-system-status-v2.json",
        @"AppQueries":@"testhost-app-queries-v2.json",@"ScreenGeometry":@"testhost-screen-geometry-v2.json"}[name];
    assert(file);return [bundle stringByAppendingPathComponent:[@"storage/qualification" stringByAppendingPathComponent:file]];
}
static NSDictionary *reportAt(NSString *path){
    NSData *data=[NSData dataWithContentsOfFile:path];assert(data&&data.length>0&&data.length<=32768);
    NSDictionary *report=[NSJSONSerialization JSONObjectWithData:data options:0 error:nullptr];assert([report isKindOfClass:NSDictionary.class]);return report;
}
static BOOL execute(TLinkJSManifest *bundle,NSString *platform,NSString *execution,NSString *run,JSContext *ctx,NSMutableArray *logs){
    return TLinkJSSDKRun(ctx,bundle,platform,execution,run,^NSString *{return nil;},
        ^(NSString *level,NSString *message){(void)level;[logs addObject:message];},^BOOL{return YES;});
}
static void checkReport(NSDictionary *report,NSString *platform,NSString *name,BOOL failed){
    assert([report[@"status"] isEqual:failed?@"FAIL":@"PARTIAL"]);
    NSString *schema=@{@"DeviceSettings":@"tlink_device_settings_qualification_v2",@"SystemStatus":@"tlink_system_status_qualification_v2",
        @"AppQueries":@"tlink_app_queries_qualification_v2",@"ScreenGeometry":@"tlink_screen_geometry_qualification_v2"}[name];
    NSString *field=@{@"DeviceSettings":@"settings",@"SystemStatus":@"systemStatus",
        @"AppQueries":@"appQueries",@"ScreenGeometry":@"screenGeometry"}[name];
    assert(schema&&field&&[report[@"schema"] isEqual:schema]);
    assert([report[@"device_verified"] isEqual:@NO]&&[report[@"qualification_complete"] isEqual:@NO]&&
        [report[@"runtime_sha_verified"] isEqual:@NO]&&[report[@"testhost_ground_truth"] isEqual:@"not_observed"]&&
        [report[@"independent_comparison"] isEqual:@"pending"]);
    assert([report[@"runtime"][@"apiVersion"] isEqual:@2]&&[report[@"runtime"][@"execution"] isEqual:@"native"]&&
        [report[@"runtime"][@"platform"] isEqual:platform]&&[report[@"runtime"][@"runId"] isEqual:@"component-fixture"]);
    id value=report[field];
    if(failed){assert(value==NSNull.null&&[report[@"errors"] isEqual:@[@"backend_unavailable"]]);return;}
    assert([report[@"errors"] count]==0&&[value[@"deviceQualified"] isEqual:@NO]);
    if([name isEqual:@"DeviceSettings"]){
        assert([value[@"schema"] isEqual:@"device_settings_v2"]&&[value[@"brightness"][@"value"] isEqual:@0.25]&&
            [value[@"brightness"][@"verified"] isEqual:@NO]&&[value[@"absoluteVolume"][@"status"] isEqual:@"unsupported"]);
    }else if([name isEqual:@"SystemStatus"]){
        assert([value[@"schema"] isEqual:@"system_status_v2"]&&[value[@"memory"][@"physicalBytes"][@"value"] isEqual:@"18446744073709551615"]&&
            [value[@"storage"][@"condition"] isEqual:@"low"]&&[value[@"battery"][@"levelPercent"][@"value"] isEqual:NSNull.null]);
        assert([value[@"services"] count]==4);
        for(NSDictionary *peer in value[@"services"])assert([peer[@"status"] isEqual:@"unknown"]&&[peer[@"verified"] isEqual:@NO]);
    }else if([name isEqual:@"AppQueries"]){
        assert([value[@"schema"] isEqual:@"app_running_summary_v2"]&&[value[@"providerSchema"] isEqual:@"app_running_v2"]&&
            [value[@"itemCount"] isEqual:@1]&&[value[@"rejectedCount"] isEqual:@1]&&[value[@"ambiguousCount"] isEqual:@0]&&
            [value[@"complete"] isEqual:@NO]&&[value[@"verified"] isEqual:@NO]&&[value[@"urlHandler"] isEqual:@"not_run_unsupported_v2"]&&
            [value[@"foreground"] isEqual:@"not_observed"]&&!value[@"items"]);
        assert(!value[@"bundleId"]&&!value[@"pid"]);
    }else{
        assert([name isEqual:@"ScreenGeometry"]&&[value[@"schema"] isEqual:@"screen_geometry_v2"]&&
            [value[@"uiPoints"][@"width"] isEqual:@390.5]&&[value[@"referencePoints"][@"width"] isEqual:@844]&&
            [value[@"nativeDisplayPixels"][@"width"] isEqual:@1170]&&[value[@"nativeScale"] isEqual:@2.5]&&
            [value[@"capturePixels"] isEqual:NSNull.null]&&[value[@"capturePoints"] isEqual:NSNull.null]&&
            [value[@"pixelsVerified"] isEqual:@NO]&&[value[@"uiMapping"] isEqual:@"unsupported"]&&[value[@"orientation"] isEqual:@"unknown"]&&
            [value[@"rotationTracked"] isEqual:@NO]&&[value[@"contextStable"] isEqual:@NO]);
    }
}
int main(int argc,char **argv){@autoreleasepool{
    assert(argc==2);
    NSString *source=[NSString stringWithUTF8String:argv[1]];
    NSString *temp=[NSTemporaryDirectory() stringByAppendingPathComponent:[NSString stringWithFormat:@"ptios-observation-%@",NSUUID.UUID.UUIDString]];
    NSFileManager *fm=[NSFileManager defaultManager];
    assert([fm createDirectoryAtPath:temp withIntermediateDirectories:NO attributes:nil error:nullptr]);
    temp=[temp stringByResolvingSymlinksInPath];
    @try{
        for(NSString *platform in @[@"rootfull",@"trollstore"])for(NSString *name in @[@"DeviceSettings",@"SystemStatus",@"AppQueries",@"ScreenGeometry"]){
            for(NSNumber *fault in @[@NO,@YES]){
                BOOL failed=[fault boolValue];
                NSString *suffix=[NSString stringWithFormat:@"%@-%@",platform,failed?@"failed":@"partial"];
                NSString *project=copyProject(source,temp,name,suffix);
                NSString *path=reportPath(project,name);
                assert(![fm fileExistsAtPath:path]);
                TLinkJSManifest *bundle=[TLinkJSManifest openBundle:project underRoot:temp error:nullptr];assert(bundle);
                auto reads=endpoint(platform,failed);
                JSContext *ctx=[JSContext new];NSMutableArray *logs=[NSMutableArray array];
                BOOL ok=execute(bundle,platform,@"native",@"component-fixture",ctx,logs);
                if(ok==failed)fprintf(stderr,"unexpected %s %s: %s\n",name.UTF8String,platform.UTF8String,([ctx.exception toString].UTF8String?:"<no JS exception>"));
                assert(ok!=failed&&*reads==1);
                NSDictionary *report=reportAt(path);checkReport(report,platform,name,failed);
                NSData *before=[NSData dataWithContentsOfFile:path];assert(before);
                if([name isEqual:@"AppQueries"]){
                    NSString *text=[[NSString alloc] initWithData:before encoding:NSUTF8StringEncoding];assert(text);
                    for(NSString *privateField in @[@"com.private.fixture",@"TestHostPrivate",@"\"pid\"",@"\"bundleId\""])
                        assert(![text containsString:privateField]);
                    for(NSString *message in logs)assert(![message containsString:@"com.private.fixture"]);
                }
                JSContext *repeat=[JSContext new];
                assert(!execute(bundle,platform,@"native",@"repeat-fixture",repeat,[NSMutableArray array]));
                assert([[repeat.exception toString] containsString:@"report_exists_use_fresh_bundle"]&&*reads==1);
                assert([[NSData dataWithContentsOfFile:path] isEqual:before]);
            }
        }
        // Root helper profile is not admitted: no query and no report publication.
        for(NSString *name in @[@"DeviceSettings",@"SystemStatus",@"AppQueries",@"ScreenGeometry"]){
            NSString *project=copyProject(source,temp,name,@"helper-denied");
            TLinkJSManifest *bundle=[TLinkJSManifest openBundle:project underRoot:temp error:nullptr];assert(bundle);
            auto reads=endpoint(@"rootfull",false);JSContext *ctx=[JSContext new];
            assert(!execute(bundle,@"rootfull",@"helper",@"denied-helper",ctx,[NSMutableArray array]));
            assert(*reads==0&&![fm fileExistsAtPath:reportPath(project,name)]);
        }
    }@finally{[fm removeItemAtPath:temp error:nullptr];}
    std::cout<<"S5f/g four actual typed v2 Foundation/JSCore/native storage companion fixtures PASS (controlled endpoint, no device qualification).\n";
}}
