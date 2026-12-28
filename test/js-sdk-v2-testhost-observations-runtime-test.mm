#import <Foundation/Foundation.h>
#import <JavaScriptCore/JavaScriptCore.h>
#include "../shared/jsruntime/TLinkJSSDKBootstrap.h"
#include "../shared/jsruntime/TLinkJSDeviceCore.h"
#include "../shared/jsruntime/TLinkJSFrameCore.h"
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
namespace F=TLinkJSSDK::Frame;

enum class GeometryMode {Default,Stable,ChangedDimensions,ChangedGeneration,MissingFirst,MissingSecond,InvalidFirst,InvalidSecond};
struct FixtureState {unsigned reads=0,captures=0,geometries=0,ocrCalls=0,releases=0,touchExtentReads=0;uint32_t live=0;};
static bool isDescription(NSString *name){return [name isEqual:@"DescribeScreen"]||[name isEqual:@"DescribeScreenOCR"];}
static std::shared_ptr<FixtureState> endpoint(NSString *platform,bool fail,F::Code ocrFault=F::Code::OK,bool hugeOCR=false,bool denyOCR=false,GeometryMode geometry=GeometryMode::Default){
    const auto state=std::make_shared<FixtureState>();
    D::Endpoint e;
    e.platform=[platform isEqual:@"rootfull"]?D::Platform::Rootfull:D::Platform::TrollStore;
    e.authorize=[]{return D::Code::OK;};
    e.statusSupport=e.authorize;e.settingsSupport=e.authorize;e.screenSupport=e.authorize;
    e.screen=[state,fail,geometry](D::Screen &out,const std::function<bool()> &stop){
        assert(stop&&!stop());++state->reads;if(fail)return D::Code::BackendUnavailable;
        if(geometry==GeometryMode::Default){
            out.ui={390.5,844};out.fixed={844,390.5};out.nativePixels={1170,2532};out.scale=3;out.nativeScale=2.5;
        }else{
            out.ui={414,736};out.fixed={414,736};out.nativePixels={1080,1920};out.scale=3;out.nativeScale=2.5;
            out.geometryGeneration=17;
        }
        out.valid=true;return D::Code::OK;
    };
    if(geometry!=GeometryMode::Default)e.touchExtent=[state,geometry](double &w,double &h,uint64_t &generation){
        const bool second=++state->touchExtentReads==2;
        assert(state->touchExtentReads<=2);
        // This callback is the read-only device observation seam. No touch driver,
        // authorization or emit callback is installed in this companion.
        if((!second&&geometry==GeometryMode::MissingFirst)||(second&&geometry==GeometryMode::MissingSecond))return false;
        w=1200;h=2100;generation=41; // Independently observed, deliberately differs from nominal render.
        if(second&&geometry==GeometryMode::ChangedDimensions)++w;
        if(second&&geometry==GeometryMode::ChangedGeneration)++generation;
        if(!second&&geometry==GeometryMode::InvalidFirst)w=1200.5;
        if(second&&geometry==GeometryMode::InvalidSecond)generation=0;
        return true;
    };
    e.settings=[state,fail](D::Settings &out,const std::function<bool()> &stop){
        assert(stop&&!stop());++state->reads;if(fail)return D::Code::BackendUnavailable;
        out.brightnessSupport=Q::State::Available;out.brightnessBefore=0.25;out.brightnessAfter=0.25;
        out.powerSupport=Q::State::Available;out.powerBefore=false;out.powerAfter=false;return D::Code::OK;
    };
    e.status=[state,fail](D::Status &out,const std::function<bool()> &stop){
        assert(stop&&!stop());++state->reads;if(fail)return D::Code::BackendUnavailable;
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
    app.running=[state,fail](AQ::RunningObservation &out,const std::function<bool()> &stop){
        assert(stop&&!stop());++state->reads;if(fail){out.support=AQ::Support::Unavailable;return;}
        AQ::Running row;row.kind=AQ::Kind::Application;row.before={"com.private.fixture",1234567,123};row.after=row.before;
        row.executableName="TestHostPrivate";row.registeredBefore="/fixture/TestHostPrivate";row.registeredAfter=row.registeredBefore;
        row.observedBefore=row.registeredBefore;row.observedAfter=row.observedBefore;
        assert(out.rows.add(row));
        AQ::Running rejected;assert(out.rows.add(rejected));
    };
    A::installEndpoint(std::move(app));
    auto driver=std::make_shared<F::Driver>();
    driver->platform=[platform isEqual:@"rootfull"]?F::Platform::Rootfull:F::Platform::TrollStore;
    driver->authorize=[]{return F::Code::OK;};driver->authorizeDescribe=driver->authorize;
    driver->authorizeOCR=[denyOCR]{return denyOCR?F::Code::PermissionDenied:F::Code::OK;};
    const auto format=driver->platform==F::Platform::Rootfull?F::Format::BGRA:F::Format::RGBA;
    driver->capture=[state,fail,format](uint32_t ttl,F::NativeValue &out,const F::Stop &stop){
        assert(ttl==F::MaxTTL&&stop&&stop()==F::Code::OK&&!state->live);
        ++state->reads;++state->captures;if(fail)return F::Code::BackendUnavailable;
        state->live=7;out={state->live,1170,2532,format};return F::Code::OK;
    };
    driver->release=[state](uint32_t id){assert(id==state->live&&id==7);state->live=0;++state->releases;return 1;};
    driver->describeGeometry=[state](const F::NativeValue &f,TLinkScreenGeometry::Snapshot &out,const F::Stop &stop){
        assert(stop&&stop()==F::Code::OK&&f.id==state->live);++state->geometries;
        out.captured=true;out.pixels={1170,2532};out.generation=5;out.observedMs=100;out.contextStable=true;
        out.sample.valid=true;out.sample.ui={390.5,844};out.sample.fixed={844,390.5};out.sample.nativePixels={1170,2532};
        out.sample.scale=3;out.sample.nativeScale=2.5;return F::Code::OK;
    };
    driver->ocr=[state,ocrFault,hugeOCR](const F::NativeValue &f,const F::OCRPlan &plan,F::OCRValue &out,const F::Stop &stop){
        assert(f.id==state->live&&stop&&stop()==F::Code::OK&&F::validOCRPlan(f,plan));
        assert(plan.region.x==0&&plan.region.y==0&&plan.region.width==64&&plan.region.height==32&&
            plan.language=="eng"&&plan.psm==7&&plan.scaleUp==2&&plan.thresholdMode==0&&plan.whitelist.empty());
        ++state->ocrCalls;if(ocrFault!=F::Code::OK)return ocrFault;
        out.text=hugeOCR?std::string(F::MaxOCRTextBytes,'\x01'):"\xef\xbb\xbfPRIVATE_OCR_CANARY";out.confidence=81.25;
        return F::Code::OK;
    };
    driver->validateOCR=[state](const F::NativeValue &f,const F::Stop &stop){
        const auto code=stop();return code!=F::Code::OK?code:f.id==state->live?F::Code::OK:F::Code::Expired;
    };
    F::Endpoint frame;frame.platform=driver->platform;frame.authorize=driver->authorize;
    frame.authorizeDescribe=driver->authorizeDescribe;frame.authorizeOCR=driver->authorizeOCR;
    frame.makeRun=[driver](const std::string &){return driver;};
    F::installEndpoint(std::move(frame));return state;
}
static NSString *copyProject(NSString *source,NSString *root,NSString *name,NSString *suffix){
    NSString *from=[source stringByAppendingPathComponent:[name stringByAppendingString:@".tl"]];
    NSString *to=[root stringByAppendingPathComponent:[NSString stringWithFormat:@"%@-%@.tl",name,suffix]];
    assert([[NSFileManager defaultManager] copyItemAtPath:from toPath:to error:nullptr]);
    return to;
}
static NSString *reportPath(NSString *bundle,NSString *name){
    NSString *file=@{@"DeviceSettings":@"testhost-device-settings-v2.json",@"SystemStatus":@"testhost-system-status-v2.json",
        @"AppQueries":@"testhost-app-queries-v2.json",@"ScreenGeometry":@"testhost-screen-geometry-v2.json",
        @"DescribeScreen":@"testhost-screen-describe-v2.json",@"DescribeScreenOCR":@"testhost-screen-describe-ocr-v2.json"}[name];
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
static void printContractField(NSArray<NSString *> *logs){
    // The lab emits only a fixed contract field label. Never print arbitrary
    // JS exception text or payloads, even if the component reports failure.
    NSString *prefix=@"Observation contract mismatch at ";
    NSCharacterSet *invalid=[[NSCharacterSet characterSetWithCharactersInString:@"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_."] invertedSet];
    for(NSString *message in logs){
        if(![message isKindOfClass:NSString.class]||![message hasPrefix:prefix])continue;
        NSString *field=[message substringFromIndex:prefix.length];
        if(field.length>0&&field.length<=80&&[field rangeOfCharacterFromSet:invalid].location==NSNotFound)
            fprintf(stderr,"contract_field=%s\n",field.UTF8String);
    }
}
static void checkReport(NSDictionary *report,NSString *platform,NSString *name,BOOL failed,NSString *ocrCode=@"ok",BOOL truncated=NO,GeometryMode geometryMode=GeometryMode::Default){
    assert([report[@"status"] isEqual:failed?@"FAIL":@"PARTIAL"]);
    NSString *schema=@{@"DeviceSettings":@"tlink_device_settings_qualification_v2",@"SystemStatus":@"tlink_system_status_qualification_v2",
        @"AppQueries":@"tlink_app_queries_qualification_v2",@"ScreenGeometry":@"tlink_screen_geometry_qualification_v2",
        @"DescribeScreen":@"tlink_screen_describe_qualification_v2",@"DescribeScreenOCR":@"tlink_screen_describe_ocr_qualification_v2"}[name];
    NSString *field=@{@"DeviceSettings":@"settings",@"SystemStatus":@"systemStatus",
        @"AppQueries":@"appQueries",@"ScreenGeometry":@"screenGeometry",@"DescribeScreen":@"screenDescribe",@"DescribeScreenOCR":@"screenDescribe"}[name];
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
    }else if([name isEqual:@"ScreenGeometry"]){
        const bool baseline=geometryMode==GeometryMode::Default,touch=geometryMode==GeometryMode::Stable;
        NSArray *fields=@[@"schema",@"version",@"status",@"source",@"mode",@"origin",@"coordinates",@"uiPoints",@"referencePoints",
            @"nativeDisplayPixels",@"referenceSource",@"scale",@"nativeScale",@"scaleSource",@"nativeScaleSource",
            @"renderPixels",@"renderPixelsSource",@"renderPixelsVerified",@"touchPixels",@"touchPixelsSource",@"touchMapping",
            @"touchGeometryGeneration",@"geometryGeneration",@"capturePixels",@"capturePoints",@"pixelsVerified",@"orientation",
            @"orientationSource",@"rotationTracked",@"uiMapping",@"contextStable",@"verified",@"deviceQualified",@"atomic",@"cache",
            @"consistency",@"startedMonoMs",@"completedMonoMs"];
        assert(fields.count==38&&[value count]==fields.count&&[[NSSet setWithArray:[value allKeys]] isEqual:[NSSet setWithArray:fields]]);
        assert([value[@"schema"] isEqual:@"screen_geometry_v2"]&&
            [value[@"uiPoints"][@"width"] isEqual:baseline?@390.5:@414]&&[value[@"referencePoints"][@"width"] isEqual:baseline?@844:@414]&&
            [value[@"nativeDisplayPixels"][@"width"] isEqual:baseline?@1170:@1080]&&[value[@"nativeScale"] isEqual:@2.5]&&
            [value[@"capturePixels"] isEqual:NSNull.null]&&[value[@"capturePoints"] isEqual:NSNull.null]&&
            [value[@"pixelsVerified"] isEqual:@NO]&&[value[@"uiMapping"] isEqual:@"unsupported"]&&[value[@"orientation"] isEqual:@"unknown"]&&
            [value[@"rotationTracked"] isEqual:@NO]&&[value[@"contextStable"] isEqual:@NO]&&[value[@"renderPixelsVerified"] isEqual:@NO]&&
            [value[@"touchMapping"] isEqual:@"unverified"]);
        if(baseline){
            assert(value[@"renderPixels"]==NSNull.null&&[value[@"renderPixelsSource"] isEqual:@"unavailable"]&&value[@"geometryGeneration"]==NSNull.null);
        }else{
            assert([value[@"renderPixels"][@"width"] isEqual:@1242]&&[value[@"renderPixels"][@"height"] isEqual:@2208]&&
                [value[@"renderPixelsSource"] isEqual:@"UIScreen.bounds*UIScreen.scale"]&&[value[@"geometryGeneration"] isEqual:@17]);
        }
        if(touch){
            assert([value[@"touchPixels"][@"width"] isEqual:@1200]&&[value[@"touchPixels"][@"height"] isEqual:@2100]&&
                [value[@"touchPixelsSource"] isEqual:@"numeric_touch_endpoint"]&&[value[@"touchGeometryGeneration"] isEqual:@41]);
        }else{
            assert(value[@"touchPixels"]==NSNull.null&&value[@"touchGeometryGeneration"]==NSNull.null&&[value[@"touchPixelsSource"] isEqual:@"unavailable"]);
        }
    }else{
        assert(isDescription(name)&&[value[@"schema"] isEqual:@"screen_describe_summary_v2"]&&
            [value[@"providerSchema"] isEqual:@"screen_describe_v2"]&&[value[@"atomic"] isEqual:@NO]&&
            [value[@"uiStateVerified"] isEqual:@NO]&&[value[@"truncated"] isEqual:@(truncated)]&&
            [value[@"context"][@"status"] isEqual:@"unsupported"]&&[value[@"ax"][@"status"] isEqual:@"unsupported"]);
        id capture=value[@"capture"],geometry=value[@"geometry"],ocr=value[@"ocr"];
        assert([capture[@"width"] isEqual:@1170]&&[capture[@"height"] isEqual:@2532]&&[capture[@"retained"] isEqual:@NO]&&
            [capture[@"released"] isEqual:@YES]&&[capture[@"pixelFormat"] isEqual:[platform isEqual:@"rootfull"]?@"BGRA":@"RGBA"]&&
            !capture[@"id"]&&!capture[@"token"]&&[geometry[@"capturePixels"][@"width"] isEqual:@1170]&&[geometry[@"pixelsVerified"] isEqual:@YES]&&
            [geometry[@"uiMapping"] isEqual:@"unsupported"]&&[geometry[@"verified"] isEqual:@NO]&&[geometry[@"orientation"] isEqual:@"unknown"]);
        assert([ocr[@"textRetained"] isEqual:@NO]&&!ocr[@"text"]&&!ocr[@"confidence"]);
        if([name isEqual:@"DescribeScreen"]){
            assert([ocr[@"status"] isEqual:@"skipped"]&&[ocr[@"requested"] isEqual:@NO]&&[ocr[@"region"] isEqual:NSNull.null]&&
                [ocr[@"confidenceReported"] isEqual:@NO]);
        }else{
            const bool success=[ocrCode isEqual:@"ok"];
            assert([ocr[@"status"] isEqual:success?@"success":@"unavailable"]&&[ocr[@"ok"] isEqual:@(success)]&&[ocr[@"code"] isEqual:ocrCode]&&
                [ocr[@"requested"] isEqual:@YES]&&[ocr[@"region"][@"width"] isEqual:@64]&&[ocr[@"region"][@"height"] isEqual:@32]&&
                [ocr[@"confidenceReported"] isEqual:@(success)]&&[ocr[@"source"] isEqual:success?(id)@"same_private_capture":NSNull.null]);
        }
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
        for(NSString *platform in @[@"rootfull",@"trollstore"])for(NSString *name in @[@"DeviceSettings",@"SystemStatus",@"AppQueries",@"ScreenGeometry",@"DescribeScreen",@"DescribeScreenOCR"]){
            for(NSNumber *fault in @[@NO,@YES]){
                BOOL failed=[fault boolValue];
                NSString *suffix=[NSString stringWithFormat:@"%@-%@",platform,failed?@"failed":@"partial"];
                NSString *project=copyProject(source,temp,name,suffix);
                NSString *path=reportPath(project,name);
                assert(![fm fileExistsAtPath:path]);
                TLinkJSManifest *bundle=[TLinkJSManifest openBundle:project underRoot:temp error:nullptr];assert(bundle);
                auto state=endpoint(platform,failed);
                JSContext *ctx=[JSContext new];NSMutableArray *logs=[NSMutableArray array];
                BOOL ok=execute(bundle,platform,@"native",@"component-fixture",ctx,logs);
                if(ok==failed){
                    fprintf(stderr,"unexpected qualification case=%s platform=%s expectedFailure=%d result=%d hasException=%d\n",
                        name.UTF8String,platform.UTF8String,int(failed),int(ok),ctx.exception?1:0);
                    printContractField(logs);
                }
                assert(ok!=failed&&state->reads==1);
                if(isDescription(name)){
                    assert(state->captures==1&&state->live==0&&state->releases==(failed?0U:1U)&&state->geometries==(failed?0U:2U)&&
                        state->ocrCalls==(!failed&&[name isEqual:@"DescribeScreenOCR"]?1U:0U));
                }else assert(!state->captures&&!state->releases&&!state->ocrCalls&&!state->geometries);
                NSDictionary *report=reportAt(path);checkReport(report,platform,name,failed);
                NSData *before=[NSData dataWithContentsOfFile:path];assert(before);
                if([name isEqual:@"AppQueries"]){
                    NSString *text=[[NSString alloc] initWithData:before encoding:NSUTF8StringEncoding];assert(text);
                    for(NSString *privateField in @[@"com.private.fixture",@"TestHostPrivate",@"\"pid\"",@"\"bundleId\""])
                        assert(![text containsString:privateField]);
                    for(NSString *message in logs)assert(![message containsString:@"com.private.fixture"]);
                }
                if(isDescription(name)){
                    NSString *text=[[NSString alloc] initWithData:before encoding:NSUTF8StringEncoding];assert(text);
                    for(NSString *privateField in @[@"PRIVATE_OCR_CANARY",@"\"text\"",@"\"confidence\"",@"\"frameId\"",@"\"token\"",@"\"bundleId\""])
                        assert(![text containsString:privateField]);
                    for(NSString *message in logs)assert(![message containsString:@"PRIVATE_OCR_CANARY"]);
                }
                JSContext *repeat=[JSContext new];
                assert(!execute(bundle,platform,@"native",@"repeat-fixture",repeat,[NSMutableArray array]));
                assert([[repeat.exception toString] containsString:@"report_exists_use_fresh_bundle"]&&state->reads==1);
                assert([[NSData dataWithContentsOfFile:path] isEqual:before]);
                if(isDescription(name))assert(state->captures==1&&state->releases==(failed?0U:1U)&&!state->live);
            }
        }
        // Actual shared SDK/Device adapter + CommonJS projection on both native identities.
        // Only configured source metadata is sampled; no actual input or frame capture.
        for(NSString *platform in @[@"rootfull",@"trollstore"]){
            for(GeometryMode geometry:{GeometryMode::Stable,GeometryMode::ChangedDimensions,GeometryMode::ChangedGeneration,
                GeometryMode::MissingFirst,GeometryMode::MissingSecond,GeometryMode::InvalidFirst,GeometryMode::InvalidSecond}){
                NSString *name=@"ScreenGeometry";
                NSString *suffix=[NSString stringWithFormat:@"%@-touch-%u",platform,unsigned(geometry)];
                NSString *project=copyProject(source,temp,name,suffix);
                TLinkJSManifest *bundle=[TLinkJSManifest openBundle:project underRoot:temp error:nullptr];assert(bundle);
                auto state=endpoint(platform,false,F::Code::OK,false,false,geometry);
                JSContext *ctx=[JSContext new];NSMutableArray *logs=[NSMutableArray array];
                const BOOL ok=execute(bundle,platform,@"native",@"component-fixture",ctx,logs);
                if(!ok){
                    fprintf(stderr,"unexpected geometry platform=%s scenario=%u hasException=%d\n",platform.UTF8String,unsigned(geometry),ctx.exception?1:0);
                    printContractField(logs);
                }
                assert(ok&&!ctx.exception);
                checkReport(reportAt(reportPath(project,name)),platform,name,NO,@"ok",NO,geometry);
                const bool firstUnavailable=geometry==GeometryMode::MissingFirst||geometry==GeometryMode::InvalidFirst;
                assert(state->reads==1&&state->touchExtentReads==(firstUnavailable?1U:2U)&&!state->captures&&!state->releases&&!state->ocrCalls&&!state->geometries);
            }
        }
        // Actual Apple adapter optional OCR failure and native output truncation
        // still release exactly the private capture, and never expose content.
        for(NSString *platform in @[@"rootfull",@"trollstore"]){
            for(NSNumber *large in @[@NO,@YES]){
                const bool huge=[large boolValue];NSString *name=@"DescribeScreenOCR";
                NSString *project=copyProject(source,temp,name,[NSString stringWithFormat:@"%@-%@",platform,huge?@"truncated":@"busy"]);
                TLinkJSManifest *bundle=[TLinkJSManifest openBundle:project underRoot:temp error:nullptr];assert(bundle);
                auto state=endpoint(platform,false,huge?F::Code::OK:F::Code::Busy,huge);
                JSContext *ctx=[JSContext new];NSMutableArray *logs=[NSMutableArray array];
                assert(execute(bundle,platform,@"native",@"component-fixture",ctx,logs)&&!ctx.exception);
                checkReport(reportAt(reportPath(project,name)),platform,name,NO,huge?@"output_limit":@"busy",huge);
                assert(state->reads==1&&state->captures==1&&state->geometries==2&&state->ocrCalls==1&&state->releases==1&&!state->live);
            }
            NSString *name=@"DescribeScreenOCR";
            NSString *project=copyProject(source,temp,name,[platform stringByAppendingString:@"-ocr-denied"]);
            TLinkJSManifest *bundle=[TLinkJSManifest openBundle:project underRoot:temp error:nullptr];assert(bundle);
            auto state=endpoint(platform,false,F::Code::OK,false,true);JSContext *ctx=[JSContext new];
            assert(!execute(bundle,platform,@"native",@"denied-ocr",ctx,[NSMutableArray array]));
            assert(!state->reads&&!state->captures&&!state->ocrCalls&&!state->releases&&![fm fileExistsAtPath:reportPath(project,name)]);
        }
        // Root helper profile is not admitted: no query and no report publication.
        for(NSString *name in @[@"DeviceSettings",@"SystemStatus",@"AppQueries",@"ScreenGeometry",@"DescribeScreen",@"DescribeScreenOCR"]){
            NSString *project=copyProject(source,temp,name,@"helper-denied");
            TLinkJSManifest *bundle=[TLinkJSManifest openBundle:project underRoot:temp error:nullptr];assert(bundle);
            auto state=endpoint(@"rootfull",false);JSContext *ctx=[JSContext new];
            assert(!execute(bundle,@"rootfull",@"helper",@"denied-helper",ctx,[NSMutableArray array]));
            assert(state->reads==0&&!state->captures&&!state->ocrCalls&&!state->releases&&![fm fileExistsAtPath:reportPath(project,name)]);
        }
    }@finally{[fm removeItemAtPath:temp error:nullptr];}
    std::cout<<"S5f/g/h six actual typed v2 Foundation/JSCore/native storage companion fixtures PASS (controlled endpoint, no device qualification).\n";
}}
