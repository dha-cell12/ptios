#import <Foundation/Foundation.h>
#import <JavaScriptCore/JavaScriptCore.h>
#import <CoreGraphics/CoreGraphics.h>
#import "../shared/jsruntime/TLinkJSSDKBootstrap.h"
#include "../shared/jsruntime/TLinkJSFrameCore.h"
#include "../shared/jsruntime/TLinkJSFrameMatch.h"
#include "../shared/jsruntime/TLinkJSFrameCrop.h"
#include "../shared/jsruntime/TLinkJSFrameBindings.h"
#include "../shared/jsruntime/TLinkJSImageDarwin.h"
#include "../shared/TLinkNativeBudget.h"
#include <cassert>
#include <cstdio>
#include <thread>
#include <fcntl.h>
#include <unistd.h>
using namespace TLinkJSSDK;
static NSData *png(){return [[NSData alloc] initWithBase64EncodedString:
    @"iVBORw0KGgoAAAANSUhEUgAAAAIAAAACCAIAAAD91JpzAAAAFElEQVR4nGP4z8DAAMIM/////w8AH+4F+7C4l8kAAAAASUVORK5CYII=" options:0];}
static NSData *jpeg(){
    CGImageSourceRef source=CGImageSourceCreateWithData((__bridge CFDataRef)png(),nullptr);assert(source);
    CGImageRef image=CGImageSourceCreateImageAtIndex(source,0,nullptr);assert(image);
    NSMutableData *data=[NSMutableData data];
    CGImageDestinationRef destination=CGImageDestinationCreateWithData((__bridge CFMutableDataRef)data,CFSTR("public.jpeg"),1,nullptr);
    assert(destination);CGImageDestinationAddImage(destination,image,nullptr);assert(CGImageDestinationFinalize(destination));
    CFRelease(destination);CGImageRelease(image);CFRelease(source);return data;
}
static NSDictionary *manifest(BOOL authorized=YES,BOOL cropOnly=NO,BOOL waitImage=NO,NSString *omit=nil){
    NSMutableArray *required=[(authorized?(cropOnly?@[@"frame.crop",@"image.close",@"screen.capture",@"frame.matchImage",@"frame.close"]:
        @[@"image.open",@"image.close",@"screen.capture",@"frame.matchImage",@"frame.close"]):@[]) mutableCopy];
    if(waitImage)[required addObject:@"wait.image"];
    if(omit)[required removeObject:omit];
    return @{@"name":@"Image fixture",@"runtime":@"javascriptcore",@"apiVersion":@2,@"entry":@"main.js",
        @"coordinateSpace":@"native-pixels",@"execution":@"auto",@"profile":@"core",@"requiredCapabilities":required,@"optionalCapabilities":@[]};
}
static void put(NSString *path,NSData *bytes){assert([bytes writeToFile:path atomically:YES]);}
static TLinkJSManifest *project(NSString *root,NSString *source,BOOL declared=YES,BOOL cropOnly=NO,BOOL waitImage=NO,NSString *omit=nil){
    NSString *path=[root stringByAppendingPathComponent:NSUUID.UUID.UUIDString];
    assert([[NSFileManager defaultManager] createDirectoryAtPath:[path stringByAppendingPathComponent:@"assets"] withIntermediateDirectories:YES attributes:nil error:nil]);
    put([path stringByAppendingPathComponent:@"manifest.json"],[NSJSONSerialization dataWithJSONObject:manifest(declared,cropOnly,waitImage,omit) options:0 error:nil]);
    put([path stringByAppendingPathComponent:@"main.js"],[source dataUsingEncoding:NSUTF8StringEncoding]);
    if(!cropOnly)put([path stringByAppendingPathComponent:@"assets/sample.png"],png());
    return [TLinkJSManifest openBundle:path error:nil];
}
static BOOL execute(JSContext *ctx,TLinkJSManifest *bundle,NSString *platform,NSString *execution){
    return TLinkJSSDKRun(ctx,bundle,platform,execution,NSUUID.UUID.UUIDString,^NSString *{return nil;},
        ^(NSString *level,NSString *message){(void)level;(void)message;},^BOOL{return YES;});
}
int main(){@autoreleasepool{
    NSString *root=[NSTemporaryDirectory() stringByAppendingPathComponent:NSUUID.UUID.UUIDString];
    assert([[NSFileManager defaultManager] createDirectoryAtPath:root withIntermediateDirectories:YES attributes:nil error:nil]);
    size_t decodes=0,live=0;Image::Code gate=Image::Code::OK;
    std::array<uint8_t,16> fixtureFrame{{255,0,0,255,0,255,0,255,0,0,255,255,255,255,255,255}};
    auto image=std::make_shared<Image::Driver>();
    image->authorize=[&]{return gate;};
    image->decode=[&](const uint8_t *bytes,size_t length,Image::Encoding encoding,Image::Payload &out,const Image::Stop &stop){
        ++decodes;assert(TLinkCurrentNativeBudget());
        Image::Source source;Image::Code code=Image::inspect(bytes,length,encoding,source,stop);if(code!=Image::Code::OK)return code;
        CGImageRef decoded=CGImageSourceCreateImageAtIndex(source.value,0,nullptr);
        if(!decoded)return Image::Code::BackendUnavailable;
        if(CGImageGetWidth(decoded)!=source.width||CGImageGetHeight(decoded)!=source.height){CGImageRelease(decoded);return Image::Code::BackendUnavailable;}
        CGColorSpaceRef color=CGColorSpaceCreateDeviceRGB();
        CGContextRef raster=color?CGBitmapContextCreate(nullptr,source.width,source.height,8,source.width*4,color,kCGImageAlphaPremultipliedLast):nullptr;
        if(color)CGColorSpaceRelease(color);
        if(!raster){CGImageRelease(decoded);return Image::Code::BackendUnavailable;}
        CGContextDrawImage(raster,CGRectMake(0,0,CGFloat(source.width),CGFloat(source.height)),decoded);CGImageRelease(decoded);
        ++live;
        if(source.width==2&&source.height==2)std::copy_n(static_cast<const uint8_t *>(CGBitmapContextGetData(raster)),16,fixtureFrame.begin());
        out=Image::Payload{int(source.width),int(source.height),Image::Format::RGBA,
            std::shared_ptr<const void>(raster,[&live](const void *value){CGContextRelease(static_cast<CGContextRef>(const_cast<void *>(value)));--live;}),
            static_cast<const uint8_t *>(CGBitmapContextGetData(raster)),source.width*4,source.pixels*4};
        return stop();
    };
    auto driver=std::make_shared<Frame::Driver>();driver->image=image;driver->authorize=[] {return Frame::Code::OK;};
    driver->authorizeMatch=image->authorize;driver->authorizeCrop=image->authorize;
    uint32_t issued=0,liveFrame=0;unsigned captures=0,matches=0,crops=0,releases=0,waitMisses=0;
    bool waitFixture=false;uint64_t expectedDeadlineNs=0;std::shared_ptr<TLinkNativeCancellation> cancelAfterCapture;
    driver->capture=[&](uint32_t,Frame::NativeValue &out,const Frame::Stop &stop){
        auto code=stop();if(code!=Frame::Code::OK)return code;
        if(waitFixture){
            assert(!liveFrame&&TLinkCurrentNativeBudget());if(expectedDeadlineNs)assert(TLinkCurrentNativeBudget()->deadline()<=expectedDeadlineNs);
            // TrollStore capture invokes admission synchronously on the UIKit main queue.
            // The fixture can run its JSC on main, so reproduce the cross-thread callback explicitly.
            Frame::Code callback=Frame::Code::BackendUnavailable;
            std::thread admission([&]{@autoreleasepool{callback=stop();}});admission.join();
            if(callback!=Frame::Code::OK)return callback;
        }
        liveFrame=++issued;++captures;out={liveFrame,2,2,Frame::Format::RGBA};if(cancelAfterCapture)cancelAfterCapture->cancel();return Frame::Code::OK;
    };
    driver->release=[&](uint32_t identifier){if(identifier!=liveFrame)return 0;liveFrame=0;++releases;return 1;};
    driver->validateMatch=[&](const Frame::NativeValue &value,const Frame::Stop &stop){
        const auto code=stop();return code!=Frame::Code::OK?code:value.id==liveFrame?Frame::Code::OK:Frame::Code::Expired;
    };
    driver->validateCrop=driver->validateMatch;
    driver->matchImage=[&](const Frame::NativeValue &frame,const Image::Payload &payload,const Frame::ImagePlan &plan,Frame::ImageMatch &out,const Frame::Stop &stop){
        ++matches;if(frame.id!=liveFrame)return Frame::Code::Expired;
        if(waitFixture){assert(TLinkCurrentNativeBudget());if(expectedDeadlineNs)assert(TLinkCurrentNativeBudget()->deadline()<=expectedDeadlineNs);}
        if(waitMisses){--waitMisses;out=Frame::ImageMatch{};return stop();}
        return Frame::matchPixels(frame,fixtureFrame.data(),8,fixtureFrame.size(),payload,plan,out,stop);
    };
    driver->cropImage=[&](const Frame::NativeValue &frame,const Frame::Region &region,Image::Payload &out,const Frame::Stop &stop){
        ++crops;if(frame.id!=liveFrame)return Frame::Code::Expired;
        const size_t row=size_t(region.width)*4,length=row*size_t(region.height);
        auto pixels=std::shared_ptr<std::vector<uint8_t>>(new std::vector<uint8_t>(length),[&live](std::vector<uint8_t> *value){delete value;--live;});++live;
        const auto code=Frame::copyCropPixels(frame,fixtureFrame.data(),8,fixtureFrame.size(),region,pixels->data(),pixels->size(),stop);
        if(code==Frame::Code::OK)out={region.width,region.height,Image::Format::RGBA,pixels,pixels->data(),row,length};
        return code;
    };
    @try{
        for(NSString *platform in @[@"rootfull",@"trollstore"]){
            driver->platform=[platform isEqual:@"rootfull"]?Frame::Platform::Rootfull:Frame::Platform::TrollStore;
            Frame::Endpoint endpoint;endpoint.platform=driver->platform;endpoint.authorize=driver->authorize;endpoint.authorizeImage=image->authorize;endpoint.authorizeMatch=image->authorize;endpoint.authorizeCrop=image->authorize;
            endpoint.makeRun=[driver](const std::string &){return driver;};Frame::installEndpoint(std::move(endpoint));
            NSString *body=@"var r=device.image.open('sample.png');if(!r.ok||r.value.width!==2||r.value.height!==2||r.value.token!==undefined||!Object.isFrozen(r.value))throw Error('image');"
                @"var h=r.value,f=device.screen.capture({ttlMs:5000});if(!f.ok)throw Error(f.code);"
                @"var opts={region:{x:0,y:0,width:2,height:2},minScorePermille:1000};"
                @"var matched=f.value.matchImage(h,opts);if(!matched.ok||!matched.value.matched||matched.value.scorePermille!==1000||matched.value.rect.width!==2)throw Error('match');"
                @"if(f.value.matchImage({},opts).code!=='owner_mismatch'||f.value.crop(opts.region).code!=='permission_denied')throw Error('forged or undeclared crop');"
                @"if(!h.close().ok||!h.close().value.alreadyClosed||f.value.matchImage(h,opts).code!=='expired'||!f.value.close().ok)throw Error('close');"
                @"if(device.image.open('../sample.png').code!=='invalid_argument'||device.image.open('missing.png').code!=='not_found')throw Error('path');"
                @"if(device.image.open('sample.jpg').code!=='invalid_argument')throw Error('format');"
                @"var j=device.image.open('real.jpeg');if(!j.ok||j.value.width!==2||j.value.height!==2||!j.value.close().ok)throw Error('jpeg');"
                @"var kept=device.image.open('sample.png');if(!kept.ok)throw Error(kept.code);this.keptImage=kept.value;";
            TLinkJSManifest *bundle=project(root,body);NSString *assets=[bundle.bundlePath stringByAppendingPathComponent:@"assets"];
            put([assets stringByAppendingPathComponent:@"sample.jpg"],png());
            put([assets stringByAppendingPathComponent:@"real.jpeg"],jpeg());
            const size_t before=decodes;const unsigned beforeMatches=matches,beforeCaptures=captures;
            JSContext *ctx=[JSContext new];assert(execute(ctx,bundle,platform,@"native")&&!ctx.exception);
            assert(decodes==before+4&&live==0&&matches==beforeMatches+1&&captures==beforeCaptures+1&&!liveFrame); // terminal closure, including kept image
            assert([[[ctx evaluateScript:@"keptImage.close()"] toObject][@"value"][@"alreadyClosed"] boolValue]);
            JSContext *helper=[JSContext new];assert(!execute(helper,bundle,@"rootfull",@"helper")&&helper.exception);
            gate=Image::Code::LicenseRequired;
            JSContext *denied=[JSContext new];assert(!execute(denied,bundle,platform,@"native")&&denied.exception);
            gate=Image::Code::OK;assert(live==0);
            NSString *cropBody=@"if(device.image.open('sample.png').code!=='permission_denied')throw Error('asset intent');"
                @"var f=device.screen.capture({ttlMs:5000});if(!f.ok)throw Error(f.code);"
                @"var r={x:0,y:0,width:1,height:2},c=f.value.crop(r);if(!c.ok||c.value.width!==1||c.value.height!==2||c.value.token!==undefined)throw Error('crop');"
                @"var matched=f.value.matchImage(c.value,{region:r,minScorePermille:1000});if(!matched.ok||!matched.value.matched)throw Error('cropped match');"
                @"if(!f.value.close().ok||f.value.crop(r).code!=='expired')throw Error('frame close');this.keptCrop=c.value;";
            const auto beforeCropDecodes=decodes;const unsigned beforeCrops=crops;
            JSContext *cropCtx=[JSContext new];assert(execute(cropCtx,project(root,cropBody,YES,YES),platform,@"native")&&!cropCtx.exception);
            assert(decodes==beforeCropDecodes&&crops==beforeCrops+1&&live==0&&!liveFrame);
            assert([[[cropCtx evaluateScript:@"keptCrop.close()"] toObject][@"value"][@"alreadyClosed"] boolValue]);
            NSString *waitSource=@"var i=device.image.open('sample.png');if(!i.ok)throw Error(i.code);"
                @"var o={region:{x:0,y:0,width:2,height:2},minScorePermille:1000};"
                @"var w=device.wait.image(i.value,o,{timeoutMs:5000,intervalMs:1});"
                @"if(!w.ok||w.value.kind!=='image'||w.value.attempts!==3||w.value.rect!==undefined)throw Error('wait');"
                @"if(device.wait.image({},o).code!=='owner_mismatch'||!i.value.close().ok||device.wait.image(i.value,o).code!=='expired')throw Error('wait identity');";
            auto waiting=project(root,waitSource,YES,NO,YES);
            const unsigned beforeWaitCaptures=captures,beforeWaitMatches=matches,beforeWaitReleases=releases;const size_t beforeWaitDecodes=decodes;
            waitFixture=true;waitMisses=2;JSContext *waitCtx=[JSContext new];assert(execute(waitCtx,waiting,platform,@"native")&&!waitCtx.exception);
            assert(captures==beforeWaitCaptures+3&&matches==beforeWaitMatches+3&&releases==beforeWaitReleases+3&&decodes==beforeWaitDecodes+1&&!liveFrame&&live==0);
            const unsigned afterWait=captures;const size_t afterWaitDecode=decodes;
            for(NSString *missing in @[@"screen.capture",@"frame.matchImage",@"image.open"]){
                JSContext *incomplete=[JSContext new];assert(!execute(incomplete,project(root,waitSource,YES,NO,YES,missing),platform,@"native")&&incomplete.exception);
            }
            JSContext *unsupportedWait=[JSContext new];assert(!execute(unsupportedWait,waiting,@"rootfull",@"helper")&&unsupportedWait.exception);
            gate=Image::Code::LicenseRequired;JSContext *deniedWait=[JSContext new];assert(!execute(deniedWait,waiting,platform,@"native")&&deniedWait.exception);gate=Image::Code::OK;
            assert(captures==afterWait&&decodes==afterWaitDecode);
            // Crop-origin wait requires no asset declaration and may run after source frame close.
            waitFixture=false;
            NSString *cropWait=@"var f=device.screen.capture().value;var o={x:0,y:0,width:1,height:1},i=f.crop(o);"
                @"if(!i.ok||!f.close().ok)throw Error('crop');var w=device.wait.image(i.value,{region:o,minScorePermille:1000},{timeoutMs:0});"
                @"if(!w.ok||w.value.attempts!==1||!i.value.close().ok)throw Error('crop wait');";
            JSContext *cropWaitCtx=[JSContext new];assert(execute(cropWaitCtx,project(root,cropWait,YES,YES,YES),platform,@"native")&&!cropWaitCtx.exception);
            assert(captures==afterWait+2&&decodes==afterWaitDecode&&!liveFrame&&live==0);
            // Native binding refuses origin substitution even when the token is genuine.
            auto images=std::make_shared<Image::Run>(image);auto frames=std::make_shared<Frame::Run>(driver,images);
            const Frame::Stop okay=[] {return Frame::Code::OK;};const auto ff=frames->capture(5000,okay);assert(ff.code==Frame::Code::OK);
            const auto asset=images->open([&](const Image::Driver &,Image::Payload &out,const Image::Stop &){
                auto pixels=std::make_shared<std::vector<uint8_t>>(4);std::copy_n(fixtureFrame.begin(),4,pixels->begin());
                out={1,1,Image::Format::RGBA,pixels,pixels->data(),4,4};return Image::Code::OK;
            },okay);assert(asset.code==Image::Code::OK);
            const auto cc=frames->crop(ff.token,{0,0,1,1},okay);assert(cc.code==Image::Code::OK);
            NSDictionary *options=@{@"region":@{@"x":@0,@"y":@0,@"width":@1,@"height":@1},@"minScorePermille":@1000,@"step":@1};
            assert([Frame::invokeMatch(frames,images,@(ff.token),@(asset.token),options,false,true,okay)[@"code"] isEqual:@"permission_denied"]);
            assert([Frame::invokeMatch(frames,images,@(ff.token),@(cc.token),options,true,false,okay)[@"code"] isEqual:@"permission_denied"]);
            assert([Frame::invokeMatch(frames,images,@(ff.token),@(cc.token),options,false,true,okay)[@"ok"] boolValue]);
            assert(frames->close(ff.token).code==Frame::Code::OK&&!liveFrame);
            waitFixture=true;const unsigned directBefore=captures;
            assert([Frame::invokeWaitImageProbe(frames,images,@(asset.token),options,@0,false,true,okay)[@"code"] isEqual:@"permission_denied"]);
            assert([Frame::invokeWaitImageProbe(frames,images,@(cc.token),options,@0,true,false,okay)[@"code"] isEqual:@"permission_denied"]);
            assert([Frame::invokeWaitImageProbe(frames,images,@(cc.token),options,@(App::nowMs()-1),false,true,okay)[@"code"] isEqual:@"timeout"]);
            assert(captures==directBefore);
            const uint64_t deadlineMs=App::nowMs()+3000;expectedDeadlineNs=deadlineMs*1000000;
            assert([Frame::invokeWaitImageProbe(frames,images,@(cc.token),options,@(deadlineMs),false,true,okay)[@"value"] boolValue]);
            expectedDeadlineNs=0;assert(captures==directBefore+1&&!liveFrame);
            const unsigned beforeCancelMatches=matches,beforeCancelReleases=releases;
            cancelAfterCapture=std::make_shared<TLinkNativeCancellation>();
            {auto parent=std::make_shared<TLinkNativeBudget>(cancelAfterCapture,TLinkNativeDeadline(5),512);TLinkNativeBudgetScope scope(parent);
                assert([Frame::invokeWaitImageProbe(frames,images,@(cc.token),options,@0,false,true,okay)[@"code"] isEqual:@"cancelled"]);}
            cancelAfterCapture.reset();assert(captures==directBefore+2&&matches==beforeCancelMatches&&releases==beforeCancelReleases+1&&!liveFrame);
            waitFixture=false;frames->closeAll();images->closeAll();assert(live==0&&!liveFrame);
            NSString *external=[root stringByAppendingPathComponent:NSUUID.UUID.UUIDString];put(external,png());
            NSString *symlinkPath=[assets stringByAppendingPathComponent:@"symlink.png"];
            NSString *hardPath=[assets stringByAppendingPathComponent:@"hard.png"];
            NSString *fifoPath=[assets stringByAppendingPathComponent:@"fifo.png"];
            assert(symlink(external.fileSystemRepresentation,symlinkPath.fileSystemRepresentation)==0);
            assert(link(external.fileSystemRepresentation,hardPath.fileSystemRepresentation)==0);
            assert(mkfifo(fifoPath.fileSystemRepresentation,0600)==0);
            for(NSString *path in @[@"symlink.png",@"hard.png",@"fifo.png",@"../manifest.json",@"missing.png"]){
                NSError *error=nil;assert(![bundle imageAssetAtRelativePath:path stop:^NSString *{return nil;} error:&error]&&error);
            }
            NSError *error=nil;assert(![bundle imageAssetAtRelativePath:@"sample.png" stop:^NSString *{return @"cancelled";} error:&error]);
            assert([error.userInfo[@"code"] isEqual:@"cancelled"]);
            auto undeclared=project(root,@"",NO);
            assert(![undeclared imageAssetAtRelativePath:@"sample.png" stop:^NSString *{return nil;} error:&error]);
            assert([error.userInfo[@"code"] isEqual:@"permission_denied"]);
        }
    }@finally{assert([[NSFileManager defaultManager] removeItemAtPath:root error:nil]);}
    assert(live==0);
    std::puts("SDK Apple actual Foundation descriptor/ImageIO metadata/decode/JSCore opaque handle and cleanup PASS (controlled native drivers).");
}}
