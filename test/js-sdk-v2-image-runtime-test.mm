#import <Foundation/Foundation.h>
#import <JavaScriptCore/JavaScriptCore.h>
#import <CoreGraphics/CoreGraphics.h>
#import "../shared/jsruntime/TLinkJSSDKBootstrap.h"
#include "../shared/jsruntime/TLinkJSFrameCore.h"
#include "../shared/jsruntime/TLinkJSFrameMatch.h"
#include "../shared/jsruntime/TLinkJSImageDarwin.h"
#include "../shared/TLinkNativeBudget.h"
#include <cassert>
#include <cstdio>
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
static NSDictionary *manifest(BOOL authorized=YES){return @{@"name":@"Image fixture",@"runtime":@"javascriptcore",@"apiVersion":@2,@"entry":@"main.js",
    @"coordinateSpace":@"native-pixels",@"execution":@"auto",@"profile":@"core",
    @"requiredCapabilities":authorized?@[@"image.open",@"image.close",@"screen.capture",@"frame.matchImage",@"frame.close"]:@[],@"optionalCapabilities":@[]};}
static void put(NSString *path,NSData *bytes){assert([bytes writeToFile:path atomically:YES]);}
static TLinkJSManifest *project(NSString *root,NSString *source,BOOL declared=YES){
    NSString *path=[root stringByAppendingPathComponent:NSUUID.UUID.UUIDString];
    assert([[NSFileManager defaultManager] createDirectoryAtPath:[path stringByAppendingPathComponent:@"assets"] withIntermediateDirectories:YES attributes:nil error:nil]);
    put([path stringByAppendingPathComponent:@"manifest.json"],[NSJSONSerialization dataWithJSONObject:manifest(declared) options:0 error:nil]);
    put([path stringByAppendingPathComponent:@"main.js"],[source dataUsingEncoding:NSUTF8StringEncoding]);
    put([path stringByAppendingPathComponent:@"assets/sample.png"],png());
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
        out=Image::Payload{int(source.width),int(source.height),Image::Format::RGBA,
            std::shared_ptr<const void>(raster,[&live](const void *value){CGContextRelease(static_cast<CGContextRef>(const_cast<void *>(value)));--live;}),
            static_cast<const uint8_t *>(CGBitmapContextGetData(raster)),source.width*4,source.pixels*4};
        return stop();
    };
    auto driver=std::make_shared<Frame::Driver>();driver->image=image;driver->authorize=[] {return Frame::Code::OK;};
    driver->authorizeMatch=image->authorize;
    uint32_t issued=0,liveFrame=0;unsigned captures=0,matches=0;
    driver->capture=[&](uint32_t,Frame::NativeValue &out,const Frame::Stop &stop){
        auto code=stop();if(code!=Frame::Code::OK)return code;
        liveFrame=++issued;++captures;out={liveFrame,2,2,Frame::Format::RGBA};return Frame::Code::OK;
    };
    driver->release=[&](uint32_t identifier){if(identifier!=liveFrame)return 0;liveFrame=0;return 1;};
    driver->validateMatch=[&](const Frame::NativeValue &value,const Frame::Stop &stop){
        const auto code=stop();return code!=Frame::Code::OK?code:value.id==liveFrame?Frame::Code::OK:Frame::Code::Expired;
    };
    driver->matchImage=[&](const Frame::NativeValue &frame,const Image::Payload &payload,const Frame::ImagePlan &plan,Frame::ImageMatch &out,const Frame::Stop &stop){
        ++matches;if(frame.id!=liveFrame)return Frame::Code::Expired;
        // Controlled fixture frame contains the same known asset pixels. Real Root/TS adapters are tested independently.
        return Frame::matchPixels(frame,payload.bytes,int(payload.stride),payload.length,payload,plan,out,stop);
    };
    @try{
        for(NSString *platform in @[@"rootfull",@"trollstore"]){
            driver->platform=[platform isEqual:@"rootfull"]?Frame::Platform::Rootfull:Frame::Platform::TrollStore;
            Frame::Endpoint endpoint;endpoint.platform=driver->platform;endpoint.authorize=driver->authorize;endpoint.authorizeImage=image->authorize;endpoint.authorizeMatch=image->authorize;
            endpoint.makeRun=[driver](const std::string &){return driver;};Frame::installEndpoint(std::move(endpoint));
            NSString *body=@"var r=device.image.open('sample.png');if(!r.ok||r.value.width!==2||r.value.height!==2||r.value.token!==undefined||!Object.isFrozen(r.value))throw Error('image');"
                @"var h=r.value,f=device.screen.capture({ttlMs:5000});if(!f.ok)throw Error(f.code);"
                @"var opts={region:{x:0,y:0,width:2,height:2},minScorePermille:1000};"
                @"var matched=f.value.matchImage(h,opts);if(!matched.ok||!matched.value.matched||matched.value.scorePermille!==1000||matched.value.rect.width!==2)throw Error('match');"
                @"if(f.value.matchImage({},opts).code!=='owner_mismatch')throw Error('forged');"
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
