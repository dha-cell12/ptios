#import <Foundation/Foundation.h>
#import <JavaScriptCore/JavaScriptCore.h>
#import "../shared/jsruntime/TLinkJSSDKBootstrap.h"
#include "../shared/jsruntime/TLinkJSFrameBindings.h"
#include "../shared/TLinkScreenGeometry.h"
#include <cassert>
#include <cstdio>
#include <map>
using namespace TLinkJSSDK::Frame;
// Capture a fixture record, not a physical screen. Compile the actual Root adapter.
@interface Screen:NSObject
+ (BOOL)isKeeping;
@end
static BOOL kept=NO;
@implementation Screen
+ (BOOL)isKeeping{return kept;}
@end
static BOOL scriptLicensed=YES,automationLicensed=YES,colorLicensed=YES,geometryLicensed=YES;
static NSUInteger captureCalls=0,pickCalls=0,scanCalls=0;
static uint32_t lastId=0;
#include "../shared/TLinkNativeFrameCapture.h"
#include "../shared/TLinkNativeFrameRelease.h"
static std::map<uint32_t,TLinkNativeFrameCaptureRequest> live;
static bool cancelAfter=false;
static std::shared_ptr<TLinkNativeCancellation> cancelToken;
static BOOL TLinkRootfullLicenseTaskAllowed(NSInteger task,NSString **error){(void)error;assert(task==19||task==66||task==69||task==48||task==68||task==91||task==29||task==25);return task==19?scriptLicensed:task==25?geometryLicensed:(task==66||task==48||task==68||task==91||task==29)?automationLicensed:colorLicensed;}
bool captureStoredFrame(const TLinkNativeFrameCaptureRequest &request,uint32_t &publishedId,TLinkNativeFrameCaptureValue &value,NSError **error){
    (void)error;assert(TLinkCurrentNativeBudget()&&request.bgra&&!request.gray&&request.ttlMs>=1&&request.ttlMs<=5000);
    assert(!request.sessionId.empty()&&request.sessionId==request.runId&&request.runtime=="sdk-v2-rootnative");
    ++captureCalls;publishedId=++lastId;live.emplace(publishedId,request);
    value.id=publishedId;value.width=1080;value.height=1920;value.hasBGRA=true;
    if(cancelAfter&&cancelToken){cancelToken->cancel();}
    return true;
}
size_t releaseStoredFrames(const TLinkNativeFrameReleaseRequest &request){
    assert(request.scoped&&!request.all&&request.frameId&&TLinkCurrentNativeBudget()&&TLinkCurrentNativeBudget()->cleanup());
    auto it=live.find(request.frameId);if(it==live.end())return 0;
    assert(request.sessionId==it->second.sessionId&&request.runId==it->second.runId&&request.runtime==it->second.runtime);
    live.erase(it);return 1;
}
Code validateSDKOwnedRootFrame(const TLinkNativeFrameCaptureRequest &owner,const NativeValue &expected,const Stop &stop){
    Code code=stop();if(code!=Code::OK)return code;
    assert(TLinkCurrentNativeBudget()&&expected.width==1080&&expected.height==1920&&expected.format==Format::BGRA);
    auto it=live.find(expected.id);if(it==live.end())return Code::Expired;
    return it->second.sessionId==owner.sessionId&&it->second.runId==owner.runId&&it->second.runtime==owner.runtime?Code::OK:Code::OwnerMismatch;
}
Code readSDKOwnedRootFramePixels(const TLinkNativeFrameCaptureRequest &owner,const NativeValue &expected,
    const std::vector<TLinkJSSDK::Frame::Point> &points,std::vector<Color> &out,const Stop &stop){
    const Code code=validateSDKOwnedRootFrame(owner,expected,stop);if(code!=Code::OK)return code;
    ++pickCalls;std::vector<Color> pixels;
    for(const auto &p:points)pixels.push_back(Color{p.x,p.y,(p.x+p.y)%256,p.y%256,p.x%256});
    out.swap(pixels);return Code::OK;
}
Code findSDKOwnedRootFrameColor(const TLinkNativeFrameCaptureRequest &owner,const NativeValue &expected,const FindPlan &plan,Match &out,const Stop &stop){
    const auto code=validateSDKOwnedRootFrame(owner,expected,stop);if(code!=Code::OK)return code;
    assert(validFindPlan(expected,plan));++scanCalls;Match found;
    for(int y=plan.region.y;y<plan.region.y+plan.region.height;y+=plan.step){
        for(int x=plan.region.x;x<plan.region.x+plan.region.width;x+=plan.step){
            Color p{x,y,(x+y)%256,y%256,x%256};
            if(inTolerance(p.red,plan.color.red,plan.tolerance)&&inTolerance(p.green,plan.color.green,plan.tolerance)&&inTolerance(p.blue,plan.color.blue,plan.tolerance)){
                found.matched=true;found.point=p;out=found;return Code::OK;
            }
        }
    }
    out=found;return Code::OK;
}
Code testSDKOwnedRootFrameColors(const TLinkNativeFrameCaptureRequest &owner,const NativeValue &expected,const ColorsPlan &plan,bool &out,const Stop &stop){
    const auto code=validateSDKOwnedRootFrame(owner,expected,stop);if(code!=Code::OK)return code;
    assert(validColorsPlan(expected,plan));++scanCalls;bool matched=true;
    for(const auto &p:plan.points){if(!inTolerance((p.x+p.y)%256,p.red,plan.tolerance)||!inTolerance(p.y%256,p.green,plan.tolerance)||!inTolerance(p.x%256,p.blue,plan.tolerance)){matched=false;break;}}
    out=matched;return Code::OK;
}
Code findSDKOwnedRootFrameMultiColor(const TLinkNativeFrameCaptureRequest &owner,const NativeValue &expected,const MultiPlan &plan,MultiMatch &out,const Stop &stop){
    const auto code=validateSDKOwnedRootFrame(owner,expected,stop);if(code!=Code::OK)return code;
    assert(validMultiPlan(expected,plan));++scanCalls;MultiMatch found;
    for(int y=plan.region.y;y<plan.region.y+plan.region.height;y+=plan.step){
        for(int x=plan.region.x;x<plan.region.x+plan.region.width;x+=plan.step){
            bool all=true;for(const auto &p:plan.points){const int a=x+p.dx,b=y+p.dy;
                if(!inTolerance((a+b)%256,p.red,plan.tolerance)||!inTolerance(b%256,p.green,plan.tolerance)||!inTolerance(a%256,p.blue,plan.tolerance)){all=false;break;}}
            if(all){found.matched=true;found.point={x,y};out=found;return Code::OK;}
        }
    }
    out=found;return Code::OK;
}
// The image-specific Apple fixture runs a real ImageIO decoder; this frame fixture
// links the actual root registration with a controlled native payload.
TLinkJSSDK::Image::Code decodeSDKOwnedRootImage(const uint8_t *,size_t,TLinkJSSDK::Image::Encoding,
    TLinkJSSDK::Image::Payload &,const TLinkJSSDK::Image::Stop &){return Code::BackendUnavailable;}
Code matchSDKOwnedRootFrameImage(const TLinkNativeFrameCaptureRequest &,const NativeValue &,const TLinkJSSDK::Image::Payload &,
    const ImagePlan &,ImageMatch &,const Stop &){return Code::BackendUnavailable;}
Code cropSDKOwnedRootFrameImage(const TLinkNativeFrameCaptureRequest &,const NativeValue &,const Region &,TLinkJSSDK::Image::Payload &,
    const Stop &){return Code::BackendUnavailable;}
bool TLinkSDKFrameOCRAvailable(){return false;}
Code ocrSDKOwnedRootFrame(const TLinkNativeFrameCaptureRequest &,const NativeValue &,const OCRPlan &,OCRValue &,const Stop &){return Code::Unsupported;}
Code encodeSDKOwnedRootFrameScreenshot(const TLinkNativeFrameCaptureRequest &,const NativeValue &,const ScreenshotPlan &,ScreenshotValue &,const Stop &){return Code::BackendUnavailable;}
Code describeSDKOwnedRootFrameGeometry(const TLinkNativeFrameCaptureRequest &,const NativeValue &,TLinkScreenGeometry::Snapshot &,const Stop &){return Code::BackendUnavailable;}
#include "../pccontrol/jsruntime/TLinkSDKFrameRoot.inc"
static NSDictionary *manifest(){return @{@"name":@"Frame fixture",@"runtime":@"javascriptcore",@"apiVersion":@2,@"entry":@"main.js",
    @"coordinateSpace":@"native-pixels",@"execution":@"auto",@"profile":@"core",
    @"requiredCapabilities":@[@"screen.capture",@"frame.close"],@"optionalCapabilities":@[]};}
static TLinkJSManifest *bundle(NSString *root,NSString *source,NSDictionary *metadata=manifest()){
    NSString *path=[root stringByAppendingPathComponent:NSUUID.UUID.UUIDString];
    assert([[NSFileManager defaultManager] createDirectoryAtPath:path withIntermediateDirectories:YES attributes:nil error:nil]);
    assert([[NSJSONSerialization dataWithJSONObject:metadata options:0 error:nil] writeToFile:[path stringByAppendingPathComponent:@"manifest.json"] atomically:YES]);
    assert([source writeToFile:[path stringByAppendingPathComponent:@"main.js"] atomically:YES encoding:NSUTF8StringEncoding error:nil]);
    return [TLinkJSManifest openBundle:path error:nil];
}
static BOOL run(JSContext *ctx,TLinkJSManifest *project,NSString *platform,NSString *execution){
    return TLinkJSSDKRun(ctx,project,platform,execution,NSUUID.UUID.UUIDString,^NSString *{return nil;},
        ^(NSString *level,NSString *message){(void)level;(void)message;},^BOOL{return YES;});
}
int main(){@autoreleasepool{
    assert(TLinkSDKRootDescribeAuthority()==Code::OK);
    geometryLicensed=NO;assert(TLinkSDKRootDescribeAuthority()==Code::LicenseRequired);geometryLicensed=YES;
    automationLicensed=NO;assert(TLinkSDKRootDescribeAuthority()==Code::LicenseRequired);automationLicensed=YES;
    scriptLicensed=NO;assert(TLinkSDKRootDescribeAuthority()==Code::LicenseRequired);scriptLicensed=YES;
    assert(TLinkSDKRootScreenshotAuthority()==Code::OK);
    automationLicensed=NO;assert(TLinkSDKRootScreenshotAuthority()==Code::LicenseRequired);automationLicensed=YES;
    scriptLicensed=NO;assert(TLinkSDKRootScreenshotAuthority()==Code::LicenseRequired);scriptLicensed=YES;
    NSString *root=[NSTemporaryDirectory() stringByAppendingPathComponent:NSUUID.UUID.UUIDString];
    assert([[NSFileManager defaultManager] createDirectoryAtPath:root withIntermediateDirectories:YES attributes:nil error:nil]);
    @try{
        TLinkRegisterSDKRootFrame();
        NSDictionary *caps=TLinkJSSDKCapabilities(@"rootfull",@"native");
        assert([caps[@"features"][@"screen.capture"][@"authorized"] boolValue]);
        assert(![TLinkJSSDKCapabilities(@"rootfull",@"helper")[@"features"][@"screen.capture"][@"backendAvailable"] boolValue]);
        NSString *source=@"var a=device.screen.capture(),b=device.screen.capture({ttlMs:5000}),c=device.screen.capture();"
        @"if(!a.ok||!b.ok||!c.ok||a.value.pixelFormat!=='BGRA'||a.value.width!==1080||a.value.token!==undefined||a.value.id!==undefined||"
        @"a.value.coordinateSpace!=='frame-pixels'||!Object.isFrozen(a.value)||device.screen.capture().code!=='busy')throw Error('capture');"
        @"if(a.value.close(1).code!=='invalid_argument'||!a.value.close().ok||!a.value.close().value.alreadyClosed)throw Error('close');"
        @"this.late=b.value; this.done=true;";
        TLinkJSManifest *project=bundle(root,source);assert(project);
        JSContext *ctx=[JSContext new];assert(run(ctx,project,@"rootfull",@"native")&&[ctx[@"done"] toBool]&&live.empty()&&captureCalls==3);
        JSValue *closedLate=[ctx[@"late"] invokeMethod:@"close" withArguments:@[]];assert([closedLate[@"ok"] toBool]);
        JSContext *helper=[JSContext new];assert(!run(helper,project,@"rootfull",@"helper")&&helper.exception&&captureCalls==3);
        TLinkJSManifest *one=bundle(root,@"this.result=device.screen.capture();");
        NSMutableDictionary *noIntent=[manifest() mutableCopy];noIntent[@"requiredCapabilities"]=@[];
        JSContext *undeclared=[JSContext new];assert(run(undeclared,bundle(root,@"this.result=device.screen.capture();",noIntent),@"rootfull",@"native")&&
            [[undeclared[@"result"][@"code"] toString] isEqual:@"permission_denied"]&&captureCalls==3);
        kept=YES;JSContext *cached=[JSContext new];assert(run(cached,one,@"rootfull",@"native")&&[[cached[@"result"][@"code"] toString] isEqual:@"context_changed"]&&captureCalls==3);kept=NO;
        automationLicensed=NO;JSContext *denied=[JSContext new];assert(!run(denied,one,@"rootfull",@"native")&&denied.exception&&captureCalls==3);automationLicensed=YES;
        cancelAfter=true;cancelToken=std::make_shared<TLinkNativeCancellation>();
        {auto parent=std::make_shared<TLinkNativeBudget>(cancelToken,TLinkNativeDeadline(10),4096);TLinkNativeBudgetScope budget(parent);
            JSContext *cancel=[JSContext new];assert(!run(cancel,one,@"rootfull",@"native")&&live.empty()&&captureCalls==4);}
        cancelAfter=false;cancelToken.reset();
        JSContext *exception=[JSContext new];assert(!run(exception,bundle(root,@"if(!device.screen.capture().ok)throw Error('capture');throw Error('after');"),@"rootfull",@"native")&&live.empty()&&captureCalls==5);
        // The real JSC wrapper uses the actual Root license/owner driver, controlled numeric pixel store.
        NSMutableDictionary *colorManifest=[manifest() mutableCopy];colorManifest[@"requiredCapabilities"]=@[@"screen.capture",@"frame.close",@"frame.pickColor",@"frame.pickColors"];
        NSString *colorSource=@"var f=device.screen.capture().value; var p={x:2,y:3,space:'frame-pixels'};"
        @"var a=f.pickColor(p),b=f.pickColors([p,{x:1,y:1},p]);if(!a.ok||!b.ok||a.value.red!==5||b.value.length!==3||b.value[2].blue!==2)throw Error('pick');"
        @"if(f.pickColor({x:1.5,y:0}).code!=='invalid_argument'||f.pickColor({x:1080,y:0}).code!=='invalid_argument')throw Error('bounds');"
        @"if(!f.close().ok||f.pickColor(p).code!=='expired')throw Error('expiry');this.done=true;";
        TLinkJSManifest *colored=bundle(root,colorSource,colorManifest);assert(colored);
        JSContext *rgb=[JSContext new];assert(run(rgb,colored,@"rootfull",@"native")&&[rgb[@"done"] toBool]&&live.empty()&&captureCalls==6&&pickCalls==2);
        colorLicensed=NO;JSContext *noLicense=[JSContext new];assert(!run(noLicense,colored,@"rootfull",@"native")&&noLicense.exception&&captureCalls==6&&pickCalls==2);colorLicensed=YES;
        JSContext *noReadIntent=[JSContext new];assert(run(noReadIntent,bundle(root,@"var f=device.screen.capture().value;this.result=f.pickColor({x:0,y:0});"),@"rootfull",@"native")&&
            [[noReadIntent[@"result"][@"code"] toString] isEqual:@"permission_denied"]&&pickCalls==2&&live.empty());
        NSMutableDictionary *scanManifest=[manifest() mutableCopy];scanManifest[@"requiredCapabilities"]=@[@"screen.capture",@"frame.close",@"frame.findColor",@"frame.isColors"];
        const NSUInteger beforeScan=captureCalls;
        NSString *scanSource=@"var f=device.screen.capture().value;var o={region:{x:1,y:1,width:5,height:5},color:{red:4,green:2,blue:2},step:2,tolerance:1};"
        @"var a=f.findColor(o);if(!a.ok||!a.value.matched||a.value.point.x!==3||a.value.point.y!==1)throw Error('find');"
        @"o.color={red:255,green:255,blue:255};o.tolerance=0;var b=f.findColor(o);if(!b.ok||b.value.matched||b.value.point!==null)throw Error('no-match');"
        @"var p=[{x:3,y:1,red:4,green:1,blue:3}];if(f.isColors(p).value!==true)throw Error('true');"
        @"p[0].red=255;if(f.isColors(p).value!==false)throw Error('false');p.push({x:1080,y:0,red:0,green:0,blue:0});if(f.isColors(p).code!=='invalid_argument')throw Error('bounds');"
        @"f.close();if(f.findColor(o).code!=='expired')throw Error('expire');this.done=true;";
        TLinkJSManifest *scanning=bundle(root,scanSource,scanManifest);assert(scanning);
        JSContext *scan=[JSContext new];assert(run(scan,scanning,@"rootfull",@"native")&&[scan[@"done"] toBool]&&live.empty()&&captureCalls==beforeScan+1&&scanCalls==4);
        colorLicensed=NO;JSContext *scanDenied=[JSContext new];assert(!run(scanDenied,scanning,@"rootfull",@"native")&&scanDenied.exception&&captureCalls==beforeScan+1&&scanCalls==4);colorLicensed=YES;
        NSMutableDictionary *waitManifest=[manifest() mutableCopy];
        waitManifest[@"requiredCapabilities"]=@[@"wait.color",@"screen.capture",@"frame.findColor"];
        NSString *waitSource=@"this.result=device.wait.color({region:{x:1,y:1,width:5,height:5},color:{red:4,green:2,blue:2},step:2,tolerance:1},{timeoutMs:0});";
        const NSUInteger beforeWait=captureCalls,beforeWaitScan=scanCalls;
        TLinkJSManifest *waiting=bundle(root,waitSource,waitManifest);assert(waiting);
        JSContext *wait=[JSContext new];assert(run(wait,waiting,@"rootfull",@"native")&&[wait[@"result"][@"ok"] toBool]&&live.empty());
        assert(captureCalls==beforeWait+1&&scanCalls==beforeWaitScan+1);
        JSValue *lateScan=[wait evaluateScript:@"({region:{x:0,y:0,width:1,height:1},color:{red:0,green:0,blue:0}})"];
        JSValue *lateWait=[wait[@"device"][@"wait"] invokeMethod:@"color" withArguments:@[lateScan]];
        assert([[lateWait[@"code"] toString] isEqual:@"cancelled"]&&captureCalls==beforeWait+1);
        for(NSString *missing in @[@"screen.capture",@"frame.findColor"]){
            NSMutableDictionary *incomplete=[waitManifest mutableCopy];NSMutableArray *required=[waitManifest[@"requiredCapabilities"] mutableCopy];
            [required removeObject:missing];incomplete[@"requiredCapabilities"]=required;JSContext *deniedWait=[JSContext new];
            assert(!run(deniedWait,bundle(root,waitSource,incomplete),@"rootfull",@"native")&&deniedWait.exception&&captureCalls==beforeWait+1);
        }
        colorLicensed=NO;JSContext *waitDenied=[JSContext new];
        assert(!run(waitDenied,waiting,@"rootfull",@"native")&&waitDenied.exception&&captureCalls==beforeWait+1);colorLicensed=YES;
        JSContext *helperWait=[JSContext new];assert(!run(helperWait,waiting,@"rootfull",@"helper")&&helperWait.exception&&captureCalls==beforeWait+1);
        NSMutableDictionary *multiManifest=[manifest() mutableCopy];multiManifest[@"requiredCapabilities"]=@[@"screen.capture",@"frame.findMultiColor"];
        NSString *multiSource=@"var f=device.screen.capture().value;var p={region:{x:2,y:2,width:3,height:3},points:[{dx:0,dy:0,red:4,green:2,blue:2},{dx:-1,dy:1,red:4,green:3,blue:1}]};"
        @"var a=f.findMultiColor(p);if(!a.ok||!a.value.matched||a.value.point.x!==2||a.value.point.y!==2||a.value.point.red!==undefined)throw Error('multi');"
        @"p.points[1].red=255;var b=f.findMultiColor(p);if(!b.ok||b.value.matched||b.value.point!==null)throw Error('multi-miss');"
        @"p.points[1].dx=-3;if(f.findMultiColor(p).code!=='invalid_argument')throw Error('multi-bounds');f.close();this.done=true;";
        const NSUInteger capturesBeforeMulti=captureCalls;JSContext *multi=[JSContext new];
        assert(run(multi,bundle(root,multiSource,multiManifest),@"rootfull",@"native")&&[multi[@"done"] toBool]&&live.empty()&&captureCalls==capturesBeforeMulti+1);
        {auto driver=TLinkSDKRootFrameDriver("native-multi-validation");auto nativeRun=std::make_shared<Run>(driver);
            assert(!TLinkCurrentNativeBudget());
            const NSUInteger capturesBefore=captureCalls,scansBefore=scanCalls;
            // The Root adapter requires the budget installed by the typed binding.
            // Exercise that entry point here, as the JSCore cases above do.
            NSDictionary *captured=invokeCapture(nativeRun,@{@"format":@"native",@"ttlMs":@5000},[]{return Code::OK;});
            assert([captured[@"ok"] boolValue]&&captureCalls==capturesBefore+1&&live.size()==1&&!TLinkCurrentNativeBudget());
            NSNumber *token=captured[@"value"][@"token"];assert([token isKindOfClass:NSNumber.class]);
            NSDictionary *point=@{@"dx":@0,@"dy":@0,@"red":@4,@"green":@2,@"blue":@2};
            NSDictionary *valid=@{@"region":@{@"x":@2,@"y":@2,@"width":@3,@"height":@3},@"points":@[point],@"tolerance":@0,@"step":@1};
            for(id badPoint in @[@{@"dx":@YES,@"dy":@0,@"red":@4,@"green":@2,@"blue":@2},
                @{@"dx":@0.5,@"dy":@0,@"red":@4,@"green":@2,@"blue":@2},NSNull.null]){
                NSMutableDictionary *invalid=[valid mutableCopy];invalid[@"points"]=@[point,badPoint];
                assert([invokeMulti(nativeRun,token,invalid,[]{return Code::OK;})[@"code"] isEqual:@"invalid_argument"]);
                assert(scanCalls==scansBefore&&!TLinkCurrentNativeBudget());
            }
            assert([invokeMulti(nativeRun,token,valid,[]{return Code::OK;})[@"ok"] boolValue]);
            assert(scanCalls==scansBefore+1&&!TLinkCurrentNativeBudget());
            assert(nativeRun->close([token unsignedLongLongValue]).code==Code::OK&&live.empty()&&!TLinkCurrentNativeBudget());}
        // Simulated TrollStore identity uses a bound driver, not the Root registration.
        auto troll=std::make_shared<Driver>();troll->platform=Platform::TrollStore;troll->authorize=[]{return Code::OK;};
        unsigned used=0;bool released=false;
        troll->capture=[&](uint32_t,NativeValue &out,const Stop &){++used;out.id=8;out.width=10;out.height=20;out.format=Format::RGBA;return Code::OK;};
        troll->release=[&](uint32_t id){assert(id==8&&!released);released=true;return 1;};
        Endpoint endpoint;endpoint.platform=Platform::TrollStore;endpoint.authorize=troll->authorize;installEndpoint(std::move(endpoint));
        JSContext *unbound=[JSContext new];assert(!run(unbound,one,@"trollstore",@"native")&&unbound.exception&&!used);
        {DriverScope scope(troll);JSContext *t=[JSContext new];assert(run(t,one,@"trollstore",@"native")&&[[t[@"result"][@"value"][@"pixelFormat"] toString] isEqual:@"RGBA"]);}
        assert(used==1&&released);
        // A controlled TrollStore driver exercises real shared JSCore polling:
        // all native leases must be gone before the following capture starts.
        auto visual=std::make_shared<Driver>();visual->platform=Platform::TrollStore;visual->authorize=[]{return Code::OK;};
        visual->authorizePick=visual->authorize;visual->authorizeScan=visual->authorize;
        unsigned captured=0,queried=0,retired=0;std::map<uint32_t,NativeValue> observed;Code visualCode=Code::OK;
        visual->capture=[&](uint32_t,NativeValue &out,const Stop &check){assert(observed.empty()&&check()==Code::OK);
            out.id=++captured;out.width=8;out.height=8;out.format=Format::RGBA;observed[out.id]=out;return Code::OK;};
        visual->release=[&](uint32_t id){++retired;return int(observed.erase(id));};
        visual->pick=[](const NativeValue &,const std::vector<TLinkJSSDK::Frame::Point> &,std::vector<Color> &,const Stop &){return Code::Unsupported;};
        visual->validatePick=[&](const NativeValue &v,const Stop &check){const auto code=check();return code!=Code::OK?code:observed.count(v.id)?Code::OK:Code::Expired;};
        visual->find=[&](const NativeValue &,const FindPlan &plan,Match &out,const Stop &check){++queried;const auto code=check();if(code!=Code::OK)return code;
            if(visualCode!=Code::OK)return visualCode;
            if(queried==3){out.matched=true;out.point={plan.region.x,plan.region.y,plan.color.red,plan.color.green,plan.color.blue};}return Code::OK;};
        Endpoint visualEndpoint;visualEndpoint.platform=Platform::TrollStore;visualEndpoint.authorize=visual->authorize;
        visualEndpoint.authorizePick=visual->authorize;visualEndpoint.authorizeScan=visual->authorize;installEndpoint(std::move(visualEndpoint));
        NSString *repeatSource=@"this.result=device.wait.color({region:{x:0,y:0,width:8,height:8},color:{red:4,green:2,blue:2}},{timeoutMs:1000,intervalMs:1});";
        {DriverScope scope(visual);JSContext *ctx=[JSContext new];assert(run(ctx,bundle(root,repeatSource,waitManifest),@"trollstore",@"native"));
            assert([ctx[@"result"][@"ok"] toBool]&&[ctx[@"result"][@"value"][@"attempts"] toInt32]==3);}
        assert(captured==3&&retired==3&&observed.empty());visualCode=Code::Expired;
        {DriverScope scope(visual);JSContext *ctx=[JSContext new];assert(run(ctx,bundle(root,repeatSource,waitManifest),@"trollstore",@"native"));
            assert([[ctx[@"result"][@"code"] toString] isEqual:@"expired"]);}
        assert(captured==4&&retired==4&&observed.empty());
    }@finally{[[NSFileManager defaultManager] removeItemAtPath:root error:nil];}
    std::puts("SDK v2 Foundation/JSCore owned frame fixture PASS (synthetic capture, not physical qualification).");
}}
