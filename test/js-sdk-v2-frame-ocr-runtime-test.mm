#import <Foundation/Foundation.h>
#import <JavaScriptCore/JavaScriptCore.h>
#import "../shared/jsruntime/TLinkJSSDKBootstrap.h"
#include "../shared/jsruntime/TLinkJSFrameBindings.h"
#include <cassert>
#include <cstdio>
#include <thread>
using namespace TLinkJSSDK;
using namespace TLinkJSSDK::Frame;
static NSDictionary *manifest(BOOL declared=YES){return @{@"name":@"OCR fixture",@"runtime":@"javascriptcore",@"apiVersion":@2,@"entry":@"main.js",
    @"coordinateSpace":@"native-pixels",@"execution":@"native",@"profile":@"rich",
    @"requiredCapabilities":declared?@[@"screen.capture",@"frame.close",@"ocr.tesseract"]:@[@"screen.capture",@"frame.close"],@"optionalCapabilities":@[]};}
static TLinkJSManifest *bundle(NSString *root,NSString *source,NSDictionary *metadata=manifest()){
    NSString *path=[root stringByAppendingPathComponent:NSUUID.UUID.UUIDString];
    assert([[NSFileManager defaultManager] createDirectoryAtPath:path withIntermediateDirectories:YES attributes:nil error:nil]);
    assert([[NSJSONSerialization dataWithJSONObject:metadata options:0 error:nil] writeToFile:[path stringByAppendingPathComponent:@"manifest.json"] atomically:YES]);
    assert([source writeToFile:[path stringByAppendingPathComponent:@"main.js"] atomically:YES encoding:NSUTF8StringEncoding error:nil]);
    return [TLinkJSManifest openBundle:path error:nil];
}
static BOOL execute(JSContext *ctx,TLinkJSManifest *project,NSString *platform,NSString *execution){
    return TLinkJSSDKRun(ctx,project,platform,execution,NSUUID.UUID.UUIDString,^NSString *{return nil;},
        ^(NSString *level,NSString *message){(void)level;(void)message;},^BOOL{return YES;});
}
int main(){@autoreleasepool{
    NSString *root=[NSTemporaryDirectory() stringByAppendingPathComponent:NSUUID.UUID.UUIDString];
    assert([[NSFileManager defaultManager] createDirectoryAtPath:root withIntermediateDirectories:YES attributes:nil error:nil]);
    auto driver=std::make_shared<Driver>();Code gate=Code::OK;uint32_t issued=0,live=0;unsigned captures=0,calls=0,joins=0,releases=0;
    uint64_t captureLimit=0,waitDeadline=0;bool evict=false,revoke=false,waitFixture=false,cancelCapture=false;unsigned waitMisses=0;
    std::shared_ptr<TLinkNativeCancellation> cancel;
    OCRValue engine{"\xef\xbb\xbf\xef\xbb\xbf" "Vietnamese: \xc4\x91\xe1\xbb\x8d" "c\n42",-1};
    driver->authorize=[] {return Code::OK;};driver->authorizeOCR=[&]{return gate;};
    driver->capture=[&](uint32_t ttl,NativeValue &out,const Stop &stop){
        const auto code=stop();if(code!=Code::OK)return code;
        if(waitFixture){
            assert(!live&&TLinkCurrentNativeBudget());if(waitDeadline)assert(TLinkCurrentNativeBudget()->deadline()<=waitDeadline);
            // Reproduce TrollStore's synchronous main-queue admission on a different thread.
            Code admitted=Code::BackendUnavailable;std::thread mainQueue([&]{@autoreleasepool{admitted=stop();}});mainQueue.join();
            if(admitted!=Code::OK)return admitted;
        }
        captureLimit=TLinkNativeNowNs()+uint64_t(ttl)*1000000;live=++issued;++captures;
        out={live,1080,1920,driver->platform==Platform::Rootfull?Format::BGRA:Format::RGBA};
        if(cancelCapture&&cancel)cancel->cancel();return Code::OK;
    };
    driver->release=[&](uint32_t id){if(id!=live)return 0;live=0;++releases;return 1;};
    driver->ocr=[&](const NativeValue &frame,const OCRPlan &plan,OCRValue &out,const Stop &stop){
        const auto code=stop();if(code!=Code::OK)return code;
        assert(frame.id==live&&validOCRPlan(frame,plan)&&TLinkCurrentNativeBudget()&&TLinkCurrentNativeBudget()->deadline()<=captureLimit);
        if(waitFixture&&waitDeadline)assert(TLinkCurrentNativeBudget()->deadline()<=waitDeadline);
        ++calls;out=engine;if(waitMisses){--waitMisses;out.text="not present";}
        if(evict)live=0;if(revoke)gate=Code::LicenseRequired;if(cancel)cancel->cancel();return Code::OK;
    };
    driver->validateOCR=[&](const NativeValue &frame,const Stop &stop){++joins;const auto code=stop();return code!=Code::OK?code:frame.id==live?Code::OK:Code::Expired;};
    const Stop okay=[] {return Code::OK;};
    @try{
        for(NSString *platform in @[@"rootfull",@"trollstore"]){
            driver->platform=[platform isEqual:@"rootfull"]?Platform::Rootfull:Platform::TrollStore;
            Endpoint endpoint;endpoint.platform=driver->platform;endpoint.authorize=driver->authorize;endpoint.authorizeOCR=driver->authorizeOCR;
            endpoint.makeRun=[driver](const std::string &){return driver;};installEndpoint(std::move(endpoint));
            NSDictionary *feature=TLinkJSSDKCapabilities(platform,@"native")[@"features"][@"ocr.tesseract"];
            assert([feature[@"authorized"] boolValue]&&[feature[@"qualification"] isEqual:@"not_run"]);
            NSString *source=@"var f=device.screen.capture({ttlMs:5000}).value,o={region:{x:0,y:0,width:100,height:20},language:'vie+eng',whitelist:'0123',psm:6};"
                @"var r=f.ocr(o);if(!r.ok||r.value.engine!=='tesseract'||r.value.confidence!==null||r.value.text.charCodeAt(0)!==65279||r.value.text.charCodeAt(1)!==65279||r.value.token!==undefined)throw Error('result');"
                @"if(f.ocr({region:{x:1080,y:0,width:1,height:1}}).code!=='invalid_argument'||!f.close().ok||f.ocr(o).code!=='expired')throw Error('lease');";
            const unsigned before=captures,worked=calls,retired=releases;
            JSContext *ctx=[JSContext new];assert(execute(ctx,bundle(root,source),platform,@"native")&&!ctx.exception&&captures==before+1&&calls==worked+1&&releases==retired+1&&!live);
            JSContext *helper=[JSContext new];assert(!execute(helper,bundle(root,source),@"rootfull",@"helper")&&helper.exception&&calls==worked+1);
            JSContext *noIntent=[JSContext new];assert(execute(noIntent,bundle(root,@"var f=device.screen.capture().value;this.result=f.ocr({region:{x:0,y:0,width:1,height:1}});",manifest(NO)),platform,@"native"));
            assert([[noIntent[@"result"][@"code"] toString] isEqual:@"permission_denied"]&&calls==worked+1&&!live);
            gate=Code::LicenseRequired;JSContext *denied=[JSContext new];assert(!execute(denied,bundle(root,source),platform,@"native")&&denied.exception&&calls==worked+1);gate=Code::OK;
            auto run=std::make_shared<Run>(driver);const auto frame=run->capture(5000,okay);assert(frame.code==Code::OK);
            NSDictionary *options=@{@"region":@{@"x":@0,@"y":@0,@"width":@10,@"height":@10},@"language":@"eng",@"psm":@7,@"scaleUp":@2,@"thresholdMode":@0,@"whitelist":@""};
            NSMutableDictionary *invalid=[options mutableCopy];invalid[@"scaleUp"]=@YES;
            assert([invokeOCR(run,@(frame.token),invalid,okay)[@"code"] isEqual:@"invalid_argument"]);
            invalid[@"scaleUp"]=[NSDecimalNumber decimalNumberWithString:@"2.0000000000000000001"];
            assert([invokeOCR(run,@(frame.token),invalid,okay)[@"code"] isEqual:@"invalid_argument"]);
            engine={"value",85.25};NSDictionary *reply=invokeOCR(run,@(frame.token),options,okay);
            assert([reply[@"ok"] boolValue]&&[reply[@"value"][@"confidence"] doubleValue]==85.25);
            engine={std::string(MaxOCRTextBytes+1,'x'),0};assert([invokeOCR(run,@(frame.token),options,okay)[@"code"] isEqual:@"output_limit"]);
            engine={std::string(MaxOCRTextBytes,'\x01'),0};assert([invokeOCR(run,@(frame.token),options,okay)[@"code"] isEqual:@"output_limit"]);
            engine={"\xc0\x80",0};assert([invokeOCR(run,@(frame.token),options,okay)[@"code"] isEqual:@"backend_unavailable"]);
            engine={"value",-1};revoke=true;assert([invokeOCR(run,@(frame.token),options,okay)[@"code"] isEqual:@"license_required"]);revoke=false;gate=Code::OK;
            cancel=std::make_shared<TLinkNativeCancellation>();{auto parent=std::make_shared<TLinkNativeBudget>(cancel,TLinkNativeDeadline(5),MaxOCRReplyBytes);TLinkNativeBudgetScope scope(parent);
                assert([invokeOCR(run,@(frame.token),options,okay)[@"code"] isEqual:@"cancelled"]);}cancel.reset();
            evict=true;assert([invokeOCR(run,@(frame.token),options,okay)[@"code"] isEqual:@"expired"]);evict=false;run->closeAll();assert(!live);
            // S3o actual JSC/Foundation composition: three typed observations, each exact close.
            waitFixture=true;waitMisses=2;engine={"Ready",85};
            NSMutableDictionary *waitManifest=[manifest() mutableCopy];waitManifest[@"requiredCapabilities"]=@[@"wait.text",@"screen.capture",@"ocr.tesseract"];
            NSString *waitSource=@"var r=device.wait.text('READY',{region:{x:0,y:0,width:100,height:20},caseMode:'ascii-insensitive',minConfidence:80},{timeoutMs:5000,intervalMs:1});"
              @"if(!r.ok||r.value.kind!=='text'||r.value.attempts!==3||r.value.text!==undefined||r.value.token!==undefined)throw Error('wait');";
            const unsigned beforeWait=captures,beforeOCR=calls,beforeClose=releases;
            JSContext *waiting=[JSContext new];assert(execute(waiting,bundle(root,waitSource,waitManifest),platform,@"native")&&!waiting.exception);
            assert(captures==beforeWait+3&&calls==beforeOCR+3&&releases==beforeClose+3&&!live);
            const unsigned noCapture=captures;
            for(NSString *missing in @[@"screen.capture",@"ocr.tesseract"]){
                NSMutableDictionary *incomplete=[waitManifest mutableCopy];NSMutableArray *required=[waitManifest[@"requiredCapabilities"] mutableCopy];[required removeObject:missing];incomplete[@"requiredCapabilities"]=required;
                JSContext *invalidWait=[JSContext new];assert(!execute(invalidWait,bundle(root,waitSource,incomplete),platform,@"native")&&invalidWait.exception);
            }
            JSContext *noWaitIntent=[JSContext new];assert(execute(noWaitIntent,bundle(root,@"this.result=device.wait.text('x',{region:{x:0,y:0,width:1,height:1}});"),platform,@"native"));
            assert([[noWaitIntent[@"result"][@"code"] toString] isEqual:@"permission_denied"]);
            gate=Code::LicenseRequired;JSContext *deniedWait=[JSContext new];assert(!execute(deniedWait,bundle(root,waitSource,waitManifest),platform,@"native")&&deniedWait.exception);gate=Code::OK;
            JSContext *helperWait=[JSContext new];assert(!execute(helperWait,bundle(root,waitSource,waitManifest),@"rootfull",@"helper")&&helperWait.exception);
            assert(captures==noCapture);
            auto probe=std::make_shared<Run>(driver);
            NSDictionary *search=@{@"expected":@"READY",@"matchMode":@"equals",@"caseMode":@"ascii-insensitive",@"minConfidence":@80};
            NSMutableDictionary *badSearch=[search mutableCopy];badSearch[@"minConfidence"]=[NSDecimalNumber decimalNumberWithString:@"80.000000000000000001"];
            assert([invokeWaitTextProbe(probe,options,badSearch,@0,okay)[@"code"] isEqual:@"invalid_argument"]);
            assert([invokeWaitTextProbe(probe,options,search,@(App::nowMs()-1),okay)[@"code"] isEqual:@"timeout"]&&captures==noCapture);
            const uint64_t endMs=App::nowMs()+1500;waitDeadline=endMs*1000000;
            assert([invokeWaitTextProbe(probe,options,search,@(endMs),okay)[@"value"] boolValue]&&!live);waitDeadline=0;
            engine={"Ready",-1};NSDictionary *unknown=invokeWaitTextProbe(probe,options,search,@0,okay);
            assert([unknown[@"ok"] boolValue]&&![unknown[@"value"] boolValue]&&!live);engine={"Ready",85};
            const unsigned beforeCancel=calls,beforeRetirement=releases;
            cancelCapture=true;cancel=std::make_shared<TLinkNativeCancellation>();
            {auto parent=std::make_shared<TLinkNativeBudget>(cancel,TLinkNativeDeadline(5),MaxOCRReplyBytes);TLinkNativeBudgetScope scope(parent);
                assert([invokeWaitTextProbe(probe,options,search,@0,okay)[@"code"] isEqual:@"cancelled"]);}
            cancelCapture=false;cancel.reset();assert(calls==beforeCancel&&releases==beforeRetirement+1&&!live);
            cancel=std::make_shared<TLinkNativeCancellation>();
            {auto parent=std::make_shared<TLinkNativeBudget>(cancel,TLinkNativeDeadline(5),MaxOCRReplyBytes);TLinkNativeBudgetScope scope(parent);
                assert([invokeWaitTextProbe(probe,options,search,@0,okay)[@"code"] isEqual:@"cancelled"]);}
            cancel.reset();assert(calls==beforeCancel+1&&releases==beforeRetirement+2&&!live);
            evict=true;assert([invokeWaitTextProbe(probe,options,search,@0,okay)[@"code"] isEqual:@"expired"]);evict=false;probe->closeAll();assert(!live);
            waitFixture=false;engine={"\xef\xbb\xbf\xef\xbb\xbf" "Vietnamese: \xc4\x91\xe1\xbb\x8d" "c\n42",-1};
        }
        assert(calls>=12&&joins>=4);
    }@finally{[[NSFileManager defaultManager] removeItemAtPath:root error:nil];}
    puts("SDK v2 Apple JSC/Foundation frame OCR + wait.text typed admission, response Unicode/output, one probe/cleanup, cancellation, eviction and TTL budget PASS.");
}}
