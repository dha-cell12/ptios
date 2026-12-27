#import <Foundation/Foundation.h>
#import <JavaScriptCore/JavaScriptCore.h>
#import "../shared/jsruntime/TLinkJSSDKBootstrap.h"
#include "../shared/jsruntime/TLinkJSDescribeBindings.h"
#include <cassert>
#include <cstdio>
#include <sys/stat.h>
#include <thread>
using namespace TLinkJSSDK;
using namespace TLinkJSSDK::Frame;
namespace A=TLinkJSSDK::App;
using TLinkScreenGeometry::Snapshot;
static void directory(NSString *path){assert([[NSFileManager defaultManager] createDirectoryAtPath:path withIntermediateDirectories:YES attributes:nil error:nil]);assert(chmod(path.fileSystemRepresentation,0700)==0);}
static TLinkJSManifest *project(NSString *root,NSString *source,NSArray *required,NSArray *optional=@[]){
    NSString *path=[root stringByAppendingPathComponent:[NSUUID.UUID.UUIDString stringByAppendingString:@".tl"]];directory(path);
    NSDictionary *manifest=@{@"name":@"Describe foreground fixture",@"runtime":@"javascriptcore",@"apiVersion":@2,@"entry":@"main.js",
        @"coordinateSpace":@"native-pixels",@"execution":@"native",@"profile":@"rich",@"requiredCapabilities":required,@"optionalCapabilities":optional};
    assert([[NSJSONSerialization dataWithJSONObject:manifest options:0 error:nil] writeToFile:[path stringByAppendingPathComponent:@"manifest.json"] atomically:YES]);
    assert([source writeToFile:[path stringByAppendingPathComponent:@"main.js"] atomically:YES encoding:NSUTF8StringEncoding error:nil]);
    TLinkJSManifest *bundle=[TLinkJSManifest openBundle:path underRoot:root error:nil];assert(bundle);return bundle;
}
static BOOL execute(JSContext *ctx,TLinkJSManifest *bundle,NSString *platform,NSString *execution=@"native"){
    return TLinkJSSDKRun(ctx,bundle,platform,execution,NSUUID.UUID.UUIDString,^NSString *{return nil;},
        ^(NSString *level,NSString *message){(void)level;(void)message;},^BOOL{return YES;});
}
static void checkEndpoint(JSValue *value,NSString *bundle,NSString *source){
    assert([value[@"ok"] toBool]&&[[value[@"status"] toString] isEqual:(bundle?@"observed":@"unknown")]);
    assert([[value[@"source"] toString] isEqual:source]);
    if(bundle)assert([[value[@"bundleId"] toString] isEqual:bundle]);else assert([value[@"bundleId"] isNull]);
    const double t0=[value[@"startedMonoMs"] toDouble],t1=[value[@"firstObservedMonoMs"] toDouble],
        t2=[value[@"observedMonoMs"] toDouble],t3=[value[@"completedMonoMs"] toDouble];
    assert(t0>=0&&t0<=t1&&t1<=t2&&t2<=t3);
    for(NSString *key in @[@"pid",@"path",@"raw",@"name",@"frame",@"pixels",@"token"])assert([value[key] isUndefined]);
}
static void checkContext(JSValue *value,NSString *consistency,NSString *status,NSString *topConsistency){
    JSValue *context=value[@"context"];
    assert([[value[@"status"] toString] isEqual:status]&&[[value[@"consistency"] toString] isEqual:topConsistency]);
    assert([[context[@"status"] toString] isEqual:status]&&[[context[@"consistency"] toString] isEqual:consistency]);
    assert(![value[@"atomic"] toBool]&&![value[@"uiStateVerified"] toBool]&&![value[@"deviceQualified"] toBool]&&
        ![context[@"atomic"] toBool]&&![context[@"pixelOwnershipVerified"] toBool]&&![context[@"uiStateVerified"] toBool]);
    assert([context[@"captureStartedMonoMs"] toDouble]<=[context[@"captureCompletedMonoMs"] toDouble]);
    assert([value[@"capture"][@"released"] toBool]&&![value[@"capture"][@"retained"] toBool]&&[value[@"capture"][@"token"] isUndefined]);
    assert([[value[@"ax"][@"status"] toString] isEqual:@"unsupported"]&&[[value[@"inlineImageStatus"] toString] isEqual:@"unsupported"]);
}
int main(){@autoreleasepool{
    NSString *root=[NSTemporaryDirectory() stringByAppendingPathComponent:NSUUID.UUID.UUIDString];directory(root);
    auto driver=std::make_shared<Driver>();unsigned captures=0,releases=0,appReads=0,ocrReads=0,mode=0;
    uint32_t live=0;uint64_t expires=0;bool cancelAfter=false;
    Code appGate=Code::OK;
    std::string events;std::shared_ptr<TLinkNativeCancellation> cancellation;
    driver->authorize=[] {return Code::OK;};driver->authorizeDescribe=driver->authorize;driver->authorizeOCR=driver->authorize;
    driver->capture=[&](uint32_t ttl,NativeValue &out,const Stop &stop){
        Code admitted=Code::BackendUnavailable;std::thread nativeQueue([&]{@autoreleasepool{admitted=stop();}});nativeQueue.join();
        if(admitted!=Code::OK)return admitted;
        assert(!live&&TLinkCurrentNativeBudget());events+='C';live=++captures;expires=TLinkNativeNowNs()+uint64_t(ttl)*1000000;
        out={live,100,80,driver->platform==Platform::Rootfull?Format::BGRA:Format::RGBA};return Code::OK;
    };
    driver->release=[&](uint32_t id){if(id!=live)return 0;events+='R';live=0;++releases;return 1;};
    driver->describeGeometry=[&](const NativeValue &f,Snapshot &out,const Stop &stop){
        Code code=stop();if(code!=Code::OK)return code;if(f.id!=live)return Code::Expired;
        events+='G';out.captured=true;out.pixels={100,80};out.generation=5;out.observedMs=100;
        return Code::OK;
    };
    driver->ocr=[&](const NativeValue &f,const OCRPlan &plan,OCRValue &out,const Stop &stop){
        const Code code=stop();if(code!=Code::OK)return code;
        assert(f.id==live&&validOCRPlan(f,plan));events+='O';++ocrReads;
        out.text="Fixture";out.confidence=83.5;return Code::OK;
    };
    driver->validateOCR=[&](const NativeValue &f,const Stop &stop){const Code code=stop();return code!=Code::OK?code:f.id==live?Code::OK:Code::Expired;};
    const Stop okay=[] {return Code::OK;};
    @try{
        for(NSString *platform in @[@"rootfull",@"trollstore"]){
            const bool rootfull=[platform isEqual:@"rootfull"];
            driver->platform=rootfull?Platform::Rootfull:Platform::TrollStore;
            Frame::Endpoint frameEndpoint;frameEndpoint.platform=driver->platform;frameEndpoint.authorize=driver->authorize;
            frameEndpoint.authorizeDescribe=driver->authorizeDescribe;frameEndpoint.authorizeOCR=driver->authorizeOCR;
            frameEndpoint.makeRun=[driver](const std::string &){return driver;};Frame::installEndpoint(std::move(frameEndpoint));
            const auto source=rootfull?A::FrontmostSource::RootSpringBoard:A::FrontmostSource::TrollSBSCopy;
            NSString *sourceName=rootfull?@"springboard_in_process":@"sbs_direct_display_identifier";
            const auto installApp=[&,source,rootfull]{
                A::Endpoint endpoint;endpoint.platform=rootfull?A::Platform::Rootfull:A::Platform::TrollStore;
                endpoint.authorizeFrontmost=[&]{return appGate;};endpoint.frontmostSupport=[] {return Code::OK;};
                endpoint.frontmost=[&,source](A::FrontmostSample &out,const std::function<bool()> &stop){
                    assert(TLinkCurrentNativeBudget()&&TLinkCurrentNativeBudget()->isolatedOutput()&&!stop());
                    const auto deadline=TLinkCurrentNativeBudget()->deadline();assert(deadline&&deadline<=TLinkNativeDeadline(.5));
                    if(live)assert(deadline<=expires);
                    events+=live?'a':'b';++appReads;out={};out.source=source;
                    if(mode==3&&!live)return Code::BackendUnavailable;
                    if(mode==4&&live){(void)TLinkNativeWaitNs(600000000);return stop()?Code::Cancelled:Code::BackendUnavailable;}
                    if(mode==5&&cancellation&&bool(live)==cancelAfter){cancellation->cancel();return Code::OK;}
                    if(mode==6&&live){A::installEndpoint(A::Endpoint{});return Code::OK;}
                    if(mode==2)return Code::OK;
                    out.observed=true;out.bundleId=mode==1&&live?"com.example.changed":"com.example.initial";
                    return Code::OK;
                };
                A::installEndpoint(std::move(endpoint));
            };
            installApp();mode=0;events.clear();
            const unsigned beforeDiscovery=appReads;
            NSDictionary *discovery=TLinkJSSDKCapabilities(platform,@"native")[@"features"][@"screen.describe"];
            assert([discovery[@"foregroundContextOption"] boolValue]&&[discovery[@"foregroundContextAvailable"] boolValue]&&
                [discovery[@"foregroundContext"] boolValue]&&![discovery[@"foregroundPixelOwnershipVerified"] boolValue]&&appReads==beforeDiscovery);
            NSArray *required=@[@"screen.capture",@"screen.describe",@"app.frontmost"];
            NSString *body=@"this.entered=true;this.feature=device.runtime.capabilities().value.features['screen.describe'];"
                @"this.reply=device.screen.describe({foreground:true,ocr:{region:{x:0,y:0,width:10,height:10}}});";
            TLinkJSManifest *bundle=project(root,body,required,@[@"ocr.tesseract"]);
            const unsigned before=captures,beforeRelease=releases,beforeApp=appReads,beforeOCR=ocrReads;
            JSContext *same=[JSContext new];assert(execute(same,bundle,platform)&&!same.exception&&[same[@"reply"][@"ok"] toBool]);
            assert(events=="bbCGaaOGR"&&captures==before+1&&releases==beforeRelease+1&&appReads==beforeApp+4&&ocrReads==beforeOCR+1&&!live);
            assert([same[@"feature"][@"foregroundContext"] toBool]&&[[same[@"feature"][@"optionalForegroundCapability"] toString] isEqual:@"app.frontmost"]);
            JSValue *value=same[@"reply"][@"value"];
            checkContext(value,@"endpoints_equal_unverified",@"partial",@"foreground_endpoints_equal_unverified");
            checkEndpoint(value[@"context"][@"before"],@"com.example.initial",sourceName);checkEndpoint(value[@"context"][@"after"],@"com.example.initial",sourceName);
            assert([value[@"context"][@"before"][@"completedMonoMs"] toDouble]<=[value[@"context"][@"captureStartedMonoMs"] toDouble]&&
                [value[@"context"][@"captureCompletedMonoMs"] toDouble]<=[value[@"context"][@"after"][@"startedMonoMs"] toDouble]);
            assert([[value[@"ocr"][@"text"] toString] isEqual:@"Fixture"]);
            mode=1;events.clear();JSContext *changed=[JSContext new];assert(execute(changed,bundle,platform)&&[changed[@"reply"][@"ok"] toBool]);
            value=changed[@"reply"][@"value"];checkContext(value,@"context_changed",@"context_changed",@"context_changed");
            checkEndpoint(value[@"context"][@"before"],@"com.example.initial",sourceName);checkEndpoint(value[@"context"][@"after"],@"com.example.changed",sourceName);
            assert(events=="bbCGaaOGR"&&!live);
            mode=2;events.clear();JSContext *unknown=[JSContext new];assert(execute(unknown,bundle,platform)&&[unknown[@"reply"][@"ok"] toBool]);
            value=unknown[@"reply"][@"value"];checkContext(value,@"unknown",@"partial",@"unknown");
            checkEndpoint(value[@"context"][@"before"],nil,sourceName);checkEndpoint(value[@"context"][@"after"],nil,sourceName);
            assert(events=="bbCGaaOGR"&&!live);
            for(unsigned fault:{3u,4u}){
                mode=fault;events.clear();JSContext *incomplete=[JSContext new];assert(execute(incomplete,bundle,platform)&&[incomplete[@"reply"][@"ok"] toBool]);
                value=incomplete[@"reply"][@"value"];checkContext(value,@"unknown",@"partial",@"unknown");
                JSValue *failed=value[@"context"][fault==3?@"before":@"after"];
                assert(![failed[@"ok"] toBool]&&[[failed[@"status"] toString] isEqual:@"unavailable"]&&[failed[@"bundleId"] isNull]&&[failed[@"source"] isNull]&&[failed[@"completedMonoMs"] isNull]);
                assert([[failed[@"code"] toString] isEqual:(fault==3?@"backend_unavailable":@"timeout")]&&!live);
            }
            mode=0;events.clear();const unsigned noRead=appReads,noCapture=captures;
            JSContext *without=[JSContext new];assert(execute(without,project(root,@"this.r=device.screen.describe({foreground:false});",@[@"screen.capture",@"screen.describe"]),platform));
            assert([without[@"r"][@"ok"] toBool]&&[[without[@"r"][@"value"][@"context"][@"status"] toString] isEqual:@"unsupported"]&&events=="CGGR"&&appReads==noRead);
            JSContext *missing=[JSContext new];assert(execute(missing,project(root,body,@[@"screen.capture",@"screen.describe"],@[@"ocr.tesseract"]),platform));
            assert([[missing[@"reply"][@"code"] toString] isEqual:@"permission_denied"]&&appReads==noRead&&captures==noCapture+1);
            assert(![missing[@"feature"][@"foregroundContext"] toBool]&&[missing[@"feature"][@"foregroundContextAvailable"] toBool]);
            appGate=Code::LicenseRequired;JSContext *denied=[JSContext new];assert(!execute(denied,bundle,platform)&&denied.exception&&[denied[@"entered"] isUndefined]);appGate=Code::OK;
            assert(appReads==noRead&&captures==noCapture+1);
            auto provider=A::nativeProvider(platform.UTF8String,"native");auto run=std::make_shared<Run>(driver);
            NSDictionary *options=@{@"timeoutMs":@3000,@"ocrTimeoutMs":@1500,@"maxOutputBytes":@8192,@"ocr":NSNull.null,@"foreground":@YES};
            assert([invokeDescribe(run,options,bundle,okay,provider,false)[@"code"] isEqual:@"owner_mismatch"]&&captures==noCapture+1);
            for(id bad in @[@1,@"true",NSNull.null,@[]]){
                NSMutableDictionary *invalid=[options mutableCopy];invalid[@"foreground"]=bad;
                assert([invokeDescribe(run,invalid,bundle,okay,provider,true)[@"code"] isEqual:@"invalid_argument"]);
            }
            for(bool after:{false,true}){
                mode=5;cancelAfter=after;cancellation=std::make_shared<TLinkNativeCancellation>();events.clear();
                const auto count=captures;
                {auto parent=std::make_shared<TLinkNativeBudget>(cancellation,TLinkNativeDeadline(3),8192);TLinkNativeBudgetScope scope(parent);
                    assert([invokeDescribe(run,options,bundle,okay,provider,true)[@"code"] isEqual:@"cancelled"]);}
                assert(captures==count+(after?1u:0u)&&!live);cancellation.reset();
            }
            mode=6;events.clear();assert([invokeDescribe(run,options,bundle,okay,provider,true)[@"code"] isEqual:@"context_changed"]&&!live);
            installApp();mode=0;run->closeAll();
        }
    }@finally{
        A::installEndpoint(A::Endpoint{});Frame::installEndpoint(Frame::Endpoint{});
        [[NSFileManager defaultManager] removeItemAtPath:root error:nil];
    }
    std::puts("SDK v2 Apple JSC/Foundation foreground screen description: exact before/capture/after/OCR order, partial typed context, dependency and stop/owner guards PASS.");
}}
