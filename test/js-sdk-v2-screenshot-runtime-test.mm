#import <Foundation/Foundation.h>
#import <JavaScriptCore/JavaScriptCore.h>
#import "../shared/jsruntime/TLinkJSSDKBootstrap.h"
#include "../shared/jsruntime/TLinkJSScreenshotBindings.h"
#include "../shared/jsruntime/TLinkJSFrameScreenshotDarwin.h"
#include <cassert>
#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>
#include <thread>
using namespace TLinkJSSDK;
using namespace TLinkJSSDK::Frame;
static NSString *child(NSString *parent,NSString *name){return [parent stringByAppendingPathComponent:name];}
static void directory(NSString *path){assert([[NSFileManager defaultManager] createDirectoryAtPath:path withIntermediateDirectories:YES attributes:nil error:nil]);assert(chmod(path.fileSystemRepresentation,0700)==0);}
static bool exists(NSString *path){struct stat st{};return lstat(path.fileSystemRepresentation,&st)==0;}
static NSDictionary *manifest(BOOL declare=YES){return @{@"name":@"Scoped screenshot fixture",@"runtime":@"javascriptcore",@"apiVersion":@2,@"entry":@"main.js",
    @"coordinateSpace":@"native-pixels",@"execution":@"native",@"profile":@"core",@"requiredCapabilities":declare?@[@"screen.capture",@"screen.screenshot"]:@[@"screen.capture"],@"optionalCapabilities":@[]};}
static NSString *project(NSString *root,NSString *source,NSDictionary *metadata=manifest()){
    NSString *path=child(root,[NSUUID.UUID.UUIDString stringByAppendingString:@".tl"]);directory(path);directory(child(path,@"storage"));
    assert([[NSJSONSerialization dataWithJSONObject:metadata options:0 error:nil] writeToFile:child(path,@"manifest.json") atomically:YES]);
    assert([source writeToFile:child(path,@"main.js") atomically:YES encoding:NSUTF8StringEncoding error:nil]);return path;
}
static BOOL execute(JSContext *ctx,TLinkJSManifest *bundle,NSString *platform){
    return TLinkJSSDKRun(ctx,bundle,platform,@"native",NSUUID.UUID.UUIDString,^NSString *{return nil;},
        ^(NSString *level,NSString *message){(void)level;(void)message;},^BOOL{return YES;});
}
static void checkFile(NSString *path,bool jpeg,int width,int height,bool green=false){
    struct stat st{};assert(lstat(path.fileSystemRepresentation,&st)==0&&S_ISREG(st.st_mode)&&st.st_nlink==1&&(st.st_mode&0777)==0600&&st.st_uid==geteuid());
    NSData *data=[NSData dataWithContentsOfFile:path];assert(data.length&&data.length<=MaxScreenshotBytes);
    CGImageSourceRef source=CGImageSourceCreateWithData((__bridge CFDataRef)data,nullptr);assert(source&&CGImageSourceGetCount(source)==1);
    assert(CFEqual(CGImageSourceGetType(source),jpeg?CFSTR("public.jpeg"):CFSTR("public.png")));
    CGImageRef image=CGImageSourceCreateImageAtIndex(source,0,nullptr);assert(image&&CGImageGetWidth(image)==size_t(width)&&CGImageGetHeight(image)==size_t(height));
    if(green){
        uint8_t pixel[4]={};CGColorSpaceRef color=CGColorSpaceCreateDeviceRGB();
        CGContextRef ctx=CGBitmapContextCreate(pixel,1,1,8,4,color,kCGImageAlphaPremultipliedLast|kCGBitmapByteOrder32Big);assert(ctx);
        CGContextDrawImage(ctx,CGRectMake(0,0,1,1),image);assert(pixel[0]<5&&pixel[1]>250&&pixel[2]<5&&pixel[3]==255);
        CGContextRelease(ctx);CGColorSpaceRelease(color);
    }
    CGImageRelease(image);CFRelease(source);
}
int main(){@autoreleasepool{
    NSString *root=[NSTemporaryDirectory() stringByAppendingPathComponent:NSUUID.UUID.UUIDString];directory(root);
    TLinkImageMemory memory(96*1024*1024,64*1024*1024,128*1024*1024);
    auto driver=std::make_shared<Driver>();Code gate=Code::OK;uint32_t issued=0,live=0;unsigned captures=0,encodes=0,releases=0;
    bool failClose=false,cancelCapture=false;uint64_t captureLimit=0;std::shared_ptr<TLinkNativeCancellation> cancellation;
    std::array<uint8_t,24> pixels{};
    driver->authorize=[] {return Code::OK;};driver->authorizeScreenshot=[&]{return gate;};
    driver->capture=[&](uint32_t ttl,NativeValue &out,const Stop &stop){
        Code admitted=Code::BackendUnavailable;std::thread mainQueue([&]{@autoreleasepool{admitted=stop();}});mainQueue.join();if(admitted!=Code::OK)return admitted;
        assert(!live&&TLinkCurrentNativeBudget());captureLimit=TLinkNativeNowNs()+uint64_t(ttl)*1000000;live=++issued;++captures;
        out={live,2,2,driver->platform==Platform::Rootfull?Format::BGRA:Format::RGBA};if(cancelCapture&&cancellation)cancellation->cancel();return Code::OK;
    };
    driver->release=[&](uint32_t id){if(id!=live)return 0;if(failClose)return -1;live=0;++releases;return 1;};
    driver->encodeScreenshot=[&](const NativeValue &frame,const ScreenshotPlan &plan,ScreenshotValue &out,const Stop &stop){
        assert(frame.id==live&&TLinkCurrentNativeBudget()&&TLinkCurrentNativeBudget()->deadline()<=captureLimit);++encodes;
        auto charge=memory.reserve(TLinkImageKind::Image,screenshotWorkBytes(frame,plan));if(!charge)return Code::Busy;
        return encodeScreenshotPixels(frame,pixels.data(),12,pixels.size(),plan,std::move(charge),out,stop);
    };
    driver->validateScreenshot=[&](const NativeValue &frame,const Stop &stop){const auto code=stop();return code!=Code::OK?code:frame.id==live?Code::OK:Code::Expired;};
    const Stop okay=[] {return Code::OK;};
    @try{
        for(NSString *platform in @[@"rootfull",@"trollstore"]){
            driver->platform=[platform isEqual:@"rootfull"]?Platform::Rootfull:Platform::TrollStore;
            // Padded row 0: red, green; row 1: blue, white. Alpha deliberately zero; screenshot is opaque RGB.
            const bool bgra=driver->platform==Platform::Rootfull;
            pixels={uint8_t(bgra?0:255),0,uint8_t(bgra?255:0),0,0,255,0,0,9,9,9,9,
                    uint8_t(bgra?255:0),0,uint8_t(bgra?0:255),0,255,255,255,0,9,9,9,9};
            Endpoint endpoint;endpoint.platform=driver->platform;endpoint.authorize=driver->authorize;endpoint.authorizeScreenshot=driver->authorizeScreenshot;
            endpoint.makeRun=[driver](const std::string &){return driver;};installEndpoint(std::move(endpoint));
            assert([TLinkJSSDKCapabilities(platform,@"native")[@"features"][@"screen.screenshot"][@"authorized"] boolValue]);
            NSString *source=@"this.png=device.screen.screenshot({path:'roi.png',region:{x:1,y:0,width:1,height:1}});"
                @"this.jpeg=device.screen.screenshot({path:'full.jpg',format:'jpeg',quality:90});";
            NSString *path=project(root,source),*storage=child(path,@"storage");TLinkJSManifest *bundle=[TLinkJSManifest openBundle:path underRoot:root error:nil];assert(bundle);
            const unsigned before=captures,beforeEncode=encodes,beforeRelease=releases;
            JSContext *ctx=[JSContext new];assert(execute(ctx,bundle,platform)&&!ctx.exception);
            assert([ctx[@"png"][@"ok"] toBool]&&[ctx[@"jpeg"][@"ok"] toBool]&&[[ctx[@"png"][@"value"][@"format"] toString] isEqual:@"png"]);
            assert([ctx[@"png"][@"value"][@"bytes"] isUndefined]&&[ctx[@"png"][@"value"][@"path"] isUndefined]);
            assert(captures==before+2&&encodes==beforeEncode+2&&releases==beforeRelease+2&&!live&&memory.stats().images==0);
            checkFile(child(storage,@"roi.png"),false,1,1,true);checkFile(child(storage,@"full.jpg"),true,2,2);
            JSContext *duplicate=[JSContext new];assert(execute(duplicate,bundle,platform)&&[[duplicate[@"png"][@"reason"] toString] isEqual:@"destination_exists"]&&captures==before+2);
            TLinkJSManifest *generic=[TLinkJSManifest openBundle:path error:nil];JSContext *unmanaged=[JSContext new];
            assert(execute(unmanaged,generic,platform)&&[[unmanaged[@"png"][@"code"] toString] isEqual:@"permission_denied"]&&captures==before+2);
            NSString *noPath=project(root,@"this.result=device.screen.screenshot({path:'denied.png'});",manifest(NO));
            JSContext *undeclared=[JSContext new];assert(execute(undeclared,[TLinkJSManifest openBundle:noPath underRoot:root error:nil],platform));
            assert([[undeclared[@"result"][@"code"] toString] isEqual:@"permission_denied"]&&captures==before+2);
            gate=Code::LicenseRequired;JSContext *licensed=[JSContext new];assert(!execute(licensed,bundle,platform)&&licensed.exception&&captures==before+2);gate=Code::OK;
            auto run=std::make_shared<Run>(driver);auto quota=std::make_shared<Storage::CreateRunQuota>();
            NSDictionary *args=@{@"path":@"cancel.png",@"format":@"png",@"quality":@85,@"region":NSNull.null};
            cancellation=std::make_shared<TLinkNativeCancellation>();cancelCapture=true;
            {auto parent=std::make_shared<TLinkNativeBudget>(cancellation,TLinkNativeDeadline(5),512);TLinkNativeBudgetScope scope(parent);
                assert([invokeScreenshot(run,args,bundle,quota,okay)[@"code"] isEqual:@"cancelled"]);}
            cancellation.reset();cancelCapture=false;assert(!exists(child(storage,@"cancel.png"))&&!live&&encodes==beforeEncode+2);
            NSMutableDictionary *closeArgs=[args mutableCopy];closeArgs[@"path"]=@"close.png";failClose=true;
            assert([invokeScreenshot(run,closeArgs,bundle,quota,okay)[@"code"] isEqual:@"backend_unavailable"]&&!exists(child(storage,@"close.png")));
            failClose=false;run->closeAll();assert(!live&&memory.stats().images==0);
        }
    }@finally{[[NSFileManager defaultManager] removeItemAtPath:root error:nil];}
    puts("SDK v2 Apple JSC/Foundation screenshot managed-exclusive PNG/JPEG pixels, pre-capture admission and close/cancel fences PASS.");
}}
