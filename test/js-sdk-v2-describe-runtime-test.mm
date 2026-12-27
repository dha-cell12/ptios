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
using TLinkScreenGeometry::Snapshot;
static NSString *child(NSString *p,NSString *n){return [p stringByAppendingPathComponent:n];}
static void directory(NSString *path){assert([[NSFileManager defaultManager] createDirectoryAtPath:path withIntermediateDirectories:YES attributes:nil error:nil]);assert(chmod(path.fileSystemRepresentation,0700)==0);}
static NSDictionary *manifest(NSArray *required,NSArray *optional){return @{@"name":@"Screen describe fixture",@"runtime":@"javascriptcore",@"apiVersion":@2,
    @"entry":@"main.js",@"coordinateSpace":@"native-pixels",@"execution":@"native",@"profile":@"rich",@"requiredCapabilities":required,@"optionalCapabilities":optional};}
static TLinkJSManifest *project(NSString *root,NSString *source,NSArray *required,NSArray *optional=@[]){
    NSString *path=child(root,[NSUUID.UUID.UUIDString stringByAppendingString:@".tl"]);directory(path);
    assert([[NSJSONSerialization dataWithJSONObject:manifest(required,optional) options:0 error:nil] writeToFile:child(path,@"manifest.json") atomically:YES]);
    assert([source writeToFile:child(path,@"main.js") atomically:YES encoding:NSUTF8StringEncoding error:nil]);
    TLinkJSManifest *bundle=[TLinkJSManifest openBundle:path underRoot:root error:nil];assert(bundle);return bundle;
}
static BOOL execute(JSContext *ctx,TLinkJSManifest *bundle,NSString *platform,NSString *execution=@"native"){
    return TLinkJSSDKRun(ctx,bundle,platform,execution,NSUUID.UUID.UUIDString,^NSString *{return nil;},
        ^(NSString *level,NSString *message){(void)level;(void)message;},^BOOL{return YES;});
}
int main(){@autoreleasepool{
    NSString *root=[NSTemporaryDirectory() stringByAppendingPathComponent:NSUUID.UUID.UUIDString];directory(root);
    auto driver=std::make_shared<Driver>();Code gate=Code::OK,ocrGate=Code::OK;unsigned captures=0,geometries=0,ocrCalls=0,releases=0;
    uint32_t live=0;uint64_t expires=0;bool optionalTimeout=false,huge=false,failClose=false,evict=false,unstable=false,cancelCapture=false;
    std::shared_ptr<TLinkNativeCancellation> cancellation;
    driver->authorize=[] {return Code::OK;};driver->authorizeDescribe=[&]{return gate;};driver->authorizeOCR=[&]{return ocrGate;};
    driver->capture=[&](uint32_t ttl,NativeValue &out,const Stop &stop){
        Code admitted=Code::BackendUnavailable;std::thread mainQueue([&]{@autoreleasepool{admitted=stop();}});mainQueue.join();
        if(admitted!=Code::OK)return admitted;
        assert(!live&&TLinkCurrentNativeBudget());live=++captures;expires=TLinkNativeNowNs()+uint64_t(ttl)*1000000;
        out={live,100,80,driver->platform==Platform::Rootfull?Format::BGRA:Format::RGBA};
        if(cancelCapture&&cancellation)cancellation->cancel();
        return Code::OK;
    };
    driver->release=[&](uint32_t id){if(id!=live)return 0;if(failClose)return -1;live=0;++releases;return 1;};
    driver->describeGeometry=[&](const NativeValue &f,Snapshot &out,const Stop &stop){
        const auto code=stop();if(code!=Code::OK)return code;if(f.id!=live)return Code::Expired;
        ++geometries;out.captured=true;out.pixels={100,80};out.generation=5;out.observedMs=100;
        out.sample.valid=!unstable;out.contextStable=!unstable;out.sample.ui={50,40};out.sample.fixed={40,50};out.sample.nativePixels={200,160};
        out.sample.scale=2;out.sample.nativeScale=3;return Code::OK;
    };
    driver->ocr=[&](const NativeValue &f,const OCRPlan &plan,OCRValue &out,const Stop &stop){
        assert(f.id==live&&validOCRPlan(f,plan));++ocrCalls;
        const auto budget=TLinkCurrentNativeBudget();assert(budget&&budget->isolatedOutput()&&budget->deadline()<=expires);
        if(optionalTimeout){(void)budget->waitNs(60000000);return stop();}
        out.text=huge?std::string(MaxOCRTextBytes,'\x01'):"\xef\xbb\xbfHello";out.confidence=83.5;
        if(evict)live=0;return Code::OK;
    };
    driver->validateOCR=[&](const NativeValue &f,const Stop &stop){const auto code=stop();return code!=Code::OK?code:f.id==live?Code::OK:Code::Expired;};
    const Stop okay=[] {return Code::OK;};
    NSArray *required=@[@"screen.capture",@"screen.describe"];
    @try{
        for(NSString *platform in @[@"rootfull",@"trollstore"]){
            driver->platform=[platform isEqual:@"rootfull"]?Platform::Rootfull:Platform::TrollStore;
            Endpoint endpoint;endpoint.platform=driver->platform;endpoint.authorize=driver->authorize;endpoint.authorizeDescribe=driver->authorizeDescribe;
            endpoint.authorizeOCR=driver->authorizeOCR;endpoint.makeRun=[driver](const std::string &){return driver;};installEndpoint(std::move(endpoint));
            NSDictionary *cap=TLinkJSSDKCapabilities(platform,@"native")[@"features"][@"screen.describe"];assert([cap[@"authorized"] boolValue]&&![cap[@"ax"] boolValue]);
            NSString *source=@"this.base=device.screen.describe();this.ocr=device.screen.describe({ocr:{region:{x:0,y:0,width:10,height:10}}});";
            TLinkJSManifest *bundle=project(root,source,required,@[@"ocr.tesseract"]);
            const auto before=captures,beforeOCR=ocrCalls,beforeGeom=geometries,beforeRelease=releases;
            JSContext *ctx=[JSContext new];assert(execute(ctx,bundle,platform)&&!ctx.exception);
            assert([ctx[@"base"][@"ok"] toBool]&&[ctx[@"ocr"][@"ok"] toBool]);
            JSValue *v=ctx[@"ocr"][@"value"];assert([[v[@"status"] toString] isEqual:@"partial"]&&![v[@"atomic"] toBool]&&![v[@"uiStateVerified"] toBool]);
            assert([[v[@"ax"][@"status"] toString] isEqual:@"unsupported"]&&[[v[@"context"][@"status"] toString] isEqual:@"unsupported"]);
            assert([v[@"capture"][@"released"] toBool]&&[v[@"capture"][@"id"] isUndefined]&&[v[@"capture"][@"token"] isUndefined]);
            assert([[v[@"ocr"][@"text"] toString] isEqual:@"\ufeffHello"]&&[v[@"ocr"][@"confidence"] toDouble]==83.5);
            assert(captures==before+2&&geometries==beforeGeom+4&&ocrCalls==beforeOCR+1&&releases==beforeRelease+2&&!live);
            TLinkJSManifest *noOCR=project(root,@"this.r=device.screen.describe({ocr:{region:{x:0,y:0,width:10,height:10}}});",required);
            JSContext *denied=[JSContext new];assert(execute(denied,noOCR,platform)&&[[denied[@"r"][@"code"] toString] isEqual:@"permission_denied"]&&captures==before+2);
            gate=Code::LicenseRequired;JSContext *noLicense=[JSContext new];assert(!execute(noLicense,bundle,platform)&&noLicense.exception&&captures==before+2);gate=Code::OK;
            if([platform isEqual:@"rootfull"]){JSContext *helper=[JSContext new];assert(!execute(helper,bundle,platform,@"helper")&&helper.exception&&captures==before+2);}
            auto run=std::make_shared<Run>(driver);
            NSDictionary *ocr=@{@"region":@{@"x":@0,@"y":@0,@"width":@10,@"height":@10},@"language":@"eng",@"psm":@7,@"scaleUp":@2,@"thresholdMode":@0,@"whitelist":@""};
            NSDictionary *options=@{@"timeoutMs":@3000,@"maxOutputBytes":@8192,@"ocrTimeoutMs":@25,@"ocr":ocr};
            optionalTimeout=true;NSDictionary *partial=invokeDescribe(run,options,bundle,okay);
            assert([partial[@"ok"] boolValue]&&[partial[@"value"][@"ocr"][@"code"] isEqual:@"timeout"]&&!live);optionalTimeout=false;
            huge=true;partial=invokeDescribe(run,options,bundle,okay);
            assert([partial[@"ok"] boolValue]&&[partial[@"value"][@"truncated"] boolValue]&&[partial[@"value"][@"ocr"][@"code"] isEqual:@"output_limit"]&&!live);huge=false;
            unstable=true;partial=invokeDescribe(run,options,bundle,okay);
            assert([partial[@"ok"] boolValue]&&[partial[@"value"][@"geometry"][@"uiPoints"] isEqual:NSNull.null]&&![partial[@"value"][@"geometry"][@"captureEndpointSamplesEqual"] boolValue]);unstable=false;
            evict=true;assert([invokeDescribe(run,options,bundle,okay)[@"code"] isEqual:@"expired"]&&!live);evict=false;
            ocrGate=Code::LicenseRequired;const auto count=captures;assert([invokeDescribe(run,options,bundle,okay)[@"code"] isEqual:@"license_required"]&&captures==count);ocrGate=Code::OK;
            NSMutableDictionary *bad=[options mutableCopy];bad[@"timeoutMs"]=@YES;assert([invokeDescribe(run,bad,bundle,okay)[@"code"] isEqual:@"invalid_argument"]&&captures==count);
            {auto parent=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(3),4096);TLinkNativeBudgetScope scope(parent);
                assert([invokeDescribe(run,options,bundle,okay)[@"code"] isEqual:@"output_limit"]&&captures==count);}
            cancellation=std::make_shared<TLinkNativeCancellation>();cancelCapture=true;
            {auto parent=std::make_shared<TLinkNativeBudget>(cancellation,TLinkNativeDeadline(3),8192);TLinkNativeBudgetScope scope(parent);
                assert([invokeDescribe(run,options,bundle,okay)[@"code"] isEqual:@"cancelled"]&&!live);}
            cancellation.reset();cancelCapture=false;
            failClose=true;assert([invokeDescribe(run,options,bundle,okay)[@"code"] isEqual:@"backend_unavailable"]);failClose=false;run->closeAll();assert(!live);
        }
    }@finally{[[NSFileManager defaultManager] removeItemAtPath:root error:nil];}
    puts("SDK v2 Apple JSC/Foundation screen description, unchanged capture ownership, optional OCR child timeout/output and partial/unsupported metadata PASS.");
}}
