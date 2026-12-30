#import <Foundation/Foundation.h>
#import <JavaScriptCore/JavaScriptCore.h>
#import "../shared/jsruntime/TLinkJSSDKBootstrap.h"
#include "../shared/jsruntime/TLinkJSFrameGeometryBindings.h"
#include <cassert>
#include <cstdio>
#include <limits>
#include <sys/stat.h>

namespace F=TLinkJSSDK::Frame;
namespace G=TLinkScreenGeometry;
namespace A=TLinkJSSDK::App;
static NSString *child(NSString *p,NSString *n){return [p stringByAppendingPathComponent:n];}
static void directory(NSString *path){
    assert([[NSFileManager defaultManager] createDirectoryAtPath:path withIntermediateDirectories:YES attributes:nil error:nil]);
    assert(chmod(path.fileSystemRepresentation,0700)==0);
}
static TLinkJSManifest *project(NSString *root,NSArray *required,NSString *source){
    NSString *path=child(root,[NSUUID.UUID.UUIDString stringByAppendingString:@".tl"]);directory(path);
    NSDictionary *manifest=@{@"name":@"FrameGeometry fixture",@"runtime":@"javascriptcore",@"apiVersion":@2,
        @"entry":@"main.js",@"coordinateSpace":@"native-pixels",@"execution":@"native",@"profile":@"rich",
        @"requiredCapabilities":required,@"optionalCapabilities":@[]};
    assert([[NSJSONSerialization dataWithJSONObject:manifest options:0 error:nil] writeToFile:child(path,@"manifest.json") atomically:YES]);
    assert([source writeToFile:child(path,@"main.js") atomically:YES encoding:NSUTF8StringEncoding error:nil]);
    TLinkJSManifest *value=[TLinkJSManifest openBundle:path underRoot:root error:nil];assert(value);return value;
}
static BOOL execute(JSContext *ctx,TLinkJSManifest *bundle,NSString *platform){
    return TLinkJSSDKRun(ctx,bundle,platform,@"native",NSUUID.UUID.UUIDString,^NSString *{return nil;},
        ^(NSString *level,NSString *message){(void)level;(void)message;},^BOOL{return YES;});
}
struct Fixture {
    enum Mode {Normal,Absent,ChangeSecond,EvictSecond,RevokeSecond,Malformed} mode=Normal;
    F::Code auth=F::Code::OK;
    unsigned captures=0,reads=0,readsInRun=0,releases=0,releaseCalls=0,pixels=0;
    uint32_t live=0;
    F::Platform platform=F::Platform::Rootfull;
    G::Snapshot snapshot;
    std::shared_ptr<F::Driver> driver(){
        auto d=std::make_shared<F::Driver>();d->platform=platform;
        d->authorize=[] {return F::Code::OK;};d->authorizeDescribe=[&]{return auth;};
        d->capture=[&](uint32_t ttl,F::NativeValue &out,const F::Stop &stop){
            const auto code=stop();if(code!=F::Code::OK)return code;
            assert(TLinkCurrentNativeBudget()&&ttl==5000&&!live);
            live=++captures;readsInRun=0;
            out={live,120,80,platform==F::Platform::Rootfull?F::Format::BGRA:F::Format::RGBA};
            snapshot={};snapshot.captured=true;snapshot.pixels={120,80};snapshot.generation=31;
            snapshot.observedMs=A::nowMs();
            if(mode!=Absent){
                snapshot.sample.valid=true;snapshot.contextStable=true;snapshot.sample.ui={40,20};
                snapshot.sample.fixed={20,40};snapshot.sample.nativePixels={100,80};snapshot.sample.scale=3;snapshot.sample.nativeScale=2.5;
            }
            if(mode==Malformed)snapshot.sample.scale=std::numeric_limits<double>::quiet_NaN();
            return F::Code::OK;
        };
        d->release=[&](uint32_t id){++releaseCalls;if(id!=live)return 0;live=0;++releases;return 1;};
        d->authorizePick=[&]{++pixels;return F::Code::BackendUnavailable;};
        d->pick=[&](const F::NativeValue &,const std::vector<F::Point> &,std::vector<F::Color> &,const F::Stop &){
            ++pixels;return F::Code::BackendUnavailable;
        };
        d->describeGeometry=[&](const F::NativeValue &frame,G::Snapshot &out,const F::Stop &stop){
            const auto code=stop();if(code!=F::Code::OK)return code;
            const auto budget=TLinkCurrentNativeBudget();assert(budget&&budget->deadline()<=TLinkNativeNowNs()+2000000000ULL);
            if(auth!=F::Code::OK)return auth;
            if(frame.id!=live)return F::Code::Expired;
            assert(frame.width==120&&frame.height==80&&
                frame.format==(platform==F::Platform::Rootfull?F::Format::BGRA:F::Format::RGBA));
            ++reads;++readsInRun;
            if(readsInRun==2){
                if(mode==ChangeSecond)++snapshot.generation;
                if(mode==EvictSecond){live=0;return F::Code::Expired;}
                if(mode==RevokeSecond){auth=F::Code::LicenseRequired;return auth;}
            }
            out=snapshot;return stop();
        };
        return d;
    }
};
int main(){@autoreleasepool{
    NSString *root=child(NSTemporaryDirectory(),NSUUID.UUID.UUIDString);directory(root);
    // Each lane owns its authorization/failure state for the full fixture
    // lifetime. The intentionally denied Root case must not taint TrollStore.
    Fixture rootLane,trollLane;
    @try{
        for(NSString *platform in @[@"rootfull",@"trollstore"]){
            const bool rootPlatform=[platform isEqual:@"rootfull"];
            Fixture &f=rootPlatform?rootLane:trollLane;
            assert(f.auth==F::Code::OK&&f.mode==Fixture::Normal&&!f.live&&!f.captures&&!f.reads);
            f.platform=rootPlatform?F::Platform::Rootfull:F::Platform::TrollStore;
            auto d=f.driver();F::Endpoint endpoint;endpoint.platform=d->platform;
            endpoint.authorize=d->authorize;endpoint.authorizeDescribe=d->authorizeDescribe;
            endpoint.makeRun=[d](const std::string &){return d;};F::installEndpoint(std::move(endpoint));
            NSDictionary *feature=TLinkJSSDKCapabilities(platform,@"native")[@"features"][@"frame.geometry"];
            const BOOL available=[feature[@"authorized"] boolValue]&&feature[@"touchMappingVerified"]&&feature[@"captureMappingVerified"]&&
                ![feature[@"touchMappingVerified"] boolValue]&&![feature[@"captureMappingVerified"] boolValue];
            if(!available)std::fprintf(stderr,"FrameGeometry fixture lane=%s authorization=%s authorized=%d\n",
                platform.UTF8String?:"unknown",[feature[@"authorizationCode"] UTF8String]?:"missing",[feature[@"authorized"] boolValue]);
            assert(available);
            NSArray *required=@[@"screen.capture",@"frame.close",@"frame.geometry"];
            NSString *source=@"var cap=device.screen.capture({format:'native',ttlMs:5000});this.captured=cap.ok;"
                @"if(!cap.ok)throw Error(cap.code);var frame=cap.value;this.noToken=typeof frame.token==='undefined';"
                @"this.g=frame.geometry();this.hasValue=Object.prototype.hasOwnProperty.call(this.g,'value');"
                @"this.bad=frame.geometry(1);this.closed=frame.close();this.late=frame.geometry();";
            for(auto mode:{Fixture::Normal,Fixture::Absent,Fixture::ChangeSecond,Fixture::EvictSecond,Fixture::RevokeSecond,Fixture::Malformed}){
                f.mode=mode;f.auth=F::Code::OK;
                const auto before=f.captures,reads=f.reads,released=f.releaseCalls;
                JSContext *ctx=[JSContext new];assert(execute(ctx,project(root,required,source),platform)&&!ctx.exception);
                assert([ctx[@"captured"] toBool]&&[ctx[@"noToken"] toBool]&&[ctx[@"closed"][@"ok"] toBool]);
                assert([[ctx[@"bad"][@"code"] toString] isEqual:@"invalid_argument"]);
                assert(f.captures==before+1&&f.releaseCalls==released+1&&!f.live&&!f.pixels);
                if(mode==Fixture::Normal||mode==Fixture::Absent){
                    assert([ctx[@"g"][@"ok"] toBool]&&[ctx[@"hasValue"] toBool]&&f.reads==reads+2);
                    NSDictionary *v=[ctx[@"g"][@"value"] toDictionary];
                    assert([v[@"schema"] isEqual:@"frame_geometry_v2"]&&[v[@"source"] isEqual:@"stored_capture_snapshot"]);
                    assert([v[@"coordinateSpace"] isEqual:@"frame-pixels"]&&[v[@"origin"] isEqual:@"top_left"]);
                    assert([v[@"capturePixels"][@"width"] intValue]==120&&[v[@"capturePixels"][@"height"] intValue]==80);
                    assert([v[@"pixelFormat"] isEqual:(f.platform==F::Platform::Rootfull?@"BGRA":@"RGBA")]);
                    assert(v[@"token"]==nil&&v[@"frameId"]==nil&&v[@"id"]==nil);
                    assert([v[@"geometryGeneration"] unsignedLongLongValue]==31&&[v[@"observedMonoMs"] unsignedLongLongValue]==f.snapshot.observedMs);
                    assert([v[@"orientation"] isEqual:@"unknown"]&&[v[@"uiMapping"] isEqual:@"unsupported"]);
                    for(NSString *key in @[@"pixelsVerified",@"verified",@"rotationTracked",@"touchMappingVerified",@"captureMappingVerified",@"atomic",@"deviceQualified"])
                        assert(v[key]&&![v[key] boolValue]);
                    if(mode==Fixture::Normal){
                        assert([v[@"sampleAvailable"] boolValue]&&[v[@"captureEndpointSamplesEqual"] boolValue]);
                        assert([v[@"nativeDisplayPixels"][@"width"] intValue]==100&&[v[@"uiPoints"][@"width"] intValue]==40);
                        assert([v[@"referencePoints"][@"height"] intValue]==40&&[v[@"scale"] doubleValue]==3&&[v[@"nativeScale"] doubleValue]==2.5);
                    }else{
                        assert(![v[@"sampleAvailable"] boolValue]&&![v[@"captureEndpointSamplesEqual"] boolValue]);
                        for(NSString *key in @[@"uiPoints",@"referencePoints",@"nativeDisplayPixels",@"scale",@"nativeScale"])assert(v[key]==NSNull.null);
                    }
                    assert([[ctx[@"late"][@"code"] toString] isEqual:@"expired"]);
                }else{
                    NSString *expected=mode==Fixture::ChangeSecond?@"context_changed":mode==Fixture::EvictSecond?@"expired":
                        mode==Fixture::RevokeSecond?@"license_required":@"backend_unavailable";
                    assert(![ctx[@"g"][@"ok"] toBool]&&![ctx[@"hasValue"] toBool]&&[[ctx[@"g"][@"code"] toString] isEqual:expected]);
                    assert(f.reads==reads+(mode==Fixture::Malformed?1u:2u));
                }
            }
            f.auth=F::Code::OK;f.mode=Fixture::Normal;
            const auto before=f.reads,captured=f.captures;
            JSContext *omitted=[JSContext new];
            assert(execute(omitted,project(root,@[@"screen.capture",@"frame.close"],source),platform)&&!omitted.exception);
            assert([[omitted[@"g"][@"code"] toString] isEqual:@"permission_denied"]&&![omitted[@"g"][@"ok"] toBool]);
            assert(f.reads==before&&f.captures==captured+1&&!f.live);
            f.auth=F::Code::Unsupported;
            NSDictionary *blocked=TLinkJSSDKCapabilities(platform,@"native")[@"features"][@"frame.geometry"];
            assert(![blocked[@"authorized"] boolValue]&&![blocked[@"backendAvailable"] boolValue]&&
                [blocked[@"authorizationCode"] isEqual:@"unsupported"]&&blocked[@"touchMappingVerified"]&&
                blocked[@"captureMappingVerified"]&&![blocked[@"touchMappingVerified"] boolValue]&&
                ![blocked[@"captureMappingVerified"] boolValue]);
            JSContext *denied=[JSContext new];
            assert(!execute(denied,project(root,required,source),platform)&&f.reads==before&&f.captures==captured+1);
        }
    }@finally{
        assert([[NSFileManager defaultManager] removeItemAtPath:root error:nil]);
    }
    puts("SDK v2 FrameGeometry JSC PASS: Root/Troll controlled owned metadata, strict unavailable sample, exact store rejoin, no recapture/pixels/id, manifest and closed handle refusal.");
}}
