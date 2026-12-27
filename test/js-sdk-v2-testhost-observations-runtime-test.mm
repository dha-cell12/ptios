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
namespace S=TLinkSystemStatus;
namespace Q=TLinkDeviceSettings;

static std::shared_ptr<unsigned> endpoint(NSString *platform,bool fail){
    const auto reads=std::make_shared<unsigned>(0);
    D::Endpoint e;
    e.platform=[platform isEqual:@"rootfull"]?D::Platform::Rootfull:D::Platform::TrollStore;
    e.authorize=[]{return D::Code::OK;};
    e.statusSupport=e.authorize;e.settingsSupport=e.authorize;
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
    D::installEndpoint(std::move(e));return reads;
}
static NSString *copyProject(NSString *source,NSString *root,NSString *name,NSString *suffix){
    NSString *from=[source stringByAppendingPathComponent:[name stringByAppendingString:@".tl"]];
    NSString *to=[root stringByAppendingPathComponent:[NSString stringWithFormat:@"%@-%@.tl",name,suffix]];
    assert([[NSFileManager defaultManager] copyItemAtPath:from toPath:to error:nullptr]);
    return to;
}
static NSString *reportPath(NSString *bundle,BOOL settings){
    return [bundle stringByAppendingPathComponent:settings?@"storage/qualification/testhost-device-settings-v2.json":@"storage/qualification/testhost-system-status-v2.json"];
}
static NSDictionary *reportAt(NSString *path){
    NSData *data=[NSData dataWithContentsOfFile:path];assert(data&&data.length>0&&data.length<=32768);
    NSDictionary *report=[NSJSONSerialization JSONObjectWithData:data options:0 error:nullptr];assert([report isKindOfClass:NSDictionary.class]);return report;
}
static BOOL execute(TLinkJSManifest *bundle,NSString *platform,NSString *execution,NSString *run,JSContext *ctx,NSMutableArray *logs){
    return TLinkJSSDKRun(ctx,bundle,platform,execution,run,^NSString *{return nil;},
        ^(NSString *level,NSString *message){(void)level;[logs addObject:message];},^BOOL{return YES;});
}
static void checkReport(NSDictionary *report,NSString *platform,BOOL settings,BOOL failed){
    assert([report[@"status"] isEqual:failed?@"FAIL":@"PARTIAL"]);
    assert([report[@"schema"] isEqual:settings?@"tlink_device_settings_qualification_v2":@"tlink_system_status_qualification_v2"]);
    assert([report[@"device_verified"] isEqual:@NO]&&[report[@"qualification_complete"] isEqual:@NO]&&
        [report[@"runtime_sha_verified"] isEqual:@NO]&&[report[@"testhost_ground_truth"] isEqual:@"not_observed"]&&
        [report[@"independent_comparison"] isEqual:@"pending"]);
    assert([report[@"runtime"][@"apiVersion"] isEqual:@2]&&[report[@"runtime"][@"execution"] isEqual:@"native"]&&
        [report[@"runtime"][@"platform"] isEqual:platform]&&[report[@"runtime"][@"runId"] isEqual:@"component-fixture"]);
    id value=report[settings?@"settings":@"systemStatus"];
    if(failed){assert(value==NSNull.null&&[report[@"errors"] isEqual:@[@"backend_unavailable"]]);return;}
    assert([report[@"errors"] count]==0&&[value[@"deviceQualified"] isEqual:@NO]);
    if(settings){
        assert([value[@"schema"] isEqual:@"device_settings_v2"]&&[value[@"brightness"][@"value"] isEqual:@0.25]&&
            [value[@"brightness"][@"verified"] isEqual:@NO]&&[value[@"absoluteVolume"][@"status"] isEqual:@"unsupported"]);
    }else{
        assert([value[@"schema"] isEqual:@"system_status_v2"]&&[value[@"memory"][@"physicalBytes"][@"value"] isEqual:@"18446744073709551615"]&&
            [value[@"storage"][@"condition"] isEqual:@"low"]&&[value[@"battery"][@"levelPercent"][@"value"] isEqual:NSNull.null]);
        assert([value[@"services"] count]==4);
        for(NSDictionary *peer in value[@"services"])assert([peer[@"status"] isEqual:@"unknown"]&&[peer[@"verified"] isEqual:@NO]);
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
        for(NSString *platform in @[@"rootfull",@"trollstore"])for(NSString *name in @[@"DeviceSettings",@"SystemStatus"]){
            BOOL isSettings=[name isEqual:@"DeviceSettings"];
            for(NSNumber *fault in @[@NO,@YES]){
                BOOL failed=[fault boolValue];
                NSString *suffix=[NSString stringWithFormat:@"%@-%@",platform,failed?@"failed":@"partial"];
                NSString *project=copyProject(source,temp,name,suffix);
                NSString *path=reportPath(project,isSettings);
                assert(![fm fileExistsAtPath:path]);
                TLinkJSManifest *bundle=[TLinkJSManifest openBundle:project underRoot:temp error:nullptr];assert(bundle);
                auto reads=endpoint(platform,failed);
                JSContext *ctx=[JSContext new];NSMutableArray *logs=[NSMutableArray array];
                BOOL ok=execute(bundle,platform,@"native",@"component-fixture",ctx,logs);
                if(ok==failed)fprintf(stderr,"unexpected %s %s: %s\n",name.UTF8String,platform.UTF8String,([ctx.exception toString].UTF8String?:"<no JS exception>"));
                assert(ok!=failed&&*reads==1);
                NSDictionary *report=reportAt(path);checkReport(report,platform,isSettings,failed);
                NSData *before=[NSData dataWithContentsOfFile:path];assert(before);
                JSContext *repeat=[JSContext new];
                assert(!execute(bundle,platform,@"native",@"repeat-fixture",repeat,[NSMutableArray array]));
                assert([[repeat.exception toString] containsString:@"report_exists_use_fresh_bundle"]&&*reads==1);
                assert([[NSData dataWithContentsOfFile:path] isEqual:before]);
            }
        }
        // Root helper profile is not admitted: no query and no report publication.
        NSString *project=copyProject(source,temp,@"DeviceSettings",@"helper-denied");
        TLinkJSManifest *bundle=[TLinkJSManifest openBundle:project underRoot:temp error:nullptr];assert(bundle);
        auto reads=endpoint(@"rootfull",false);JSContext *ctx=[JSContext new];
        assert(!execute(bundle,@"rootfull",@"helper",@"denied-helper",ctx,[NSMutableArray array]));
        assert(*reads==0&&![fm fileExistsAtPath:reportPath(project,YES)]);
    }@finally{[fm removeItemAtPath:temp error:nullptr];}
    std::cout<<"S5f actual typed v2 Foundation/JSCore/native storage companion fixtures PASS (controlled endpoint, no device qualification).\n";
}}
