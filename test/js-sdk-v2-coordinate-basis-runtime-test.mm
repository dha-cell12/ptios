#import <Foundation/Foundation.h>
#import <JavaScriptCore/JavaScriptCore.h>
#import "../shared/jsruntime/TLinkJSSDKBootstrap.h"
#import "../shared/jsruntime/TLinkJSManifest.h"
#include "../shared/jsruntime/TLinkJSDeviceCore.h"
#include "../shared/jsruntime/TLinkJSCoordinateBasisDarwin.h"
#include "apple-fixture-main-run-loop.h"
#include <cassert>
#include <cstdio>

namespace B=TLinkJSSDK::CoordinateBasis;
static B::QuarterTurn turn=B::QuarterTurn::Identity;
static bool translated=false,mirror=false,drift=false;
static unsigned calls=0;
@interface BasisSpace : NSObject<TLinkBasisSpace>
@property(nonatomic) BOOL fixed;
@end
@implementation BasisSpace
- (CGRect)bounds {
    assert([NSThread isMainThread]&&TLinkCurrentNativeBudget());
    const bool swapped=turn==B::QuarterTurn::Clockwise90||turn==B::QuarterTurn::Clockwise270;
    return CGRectMake(translated?1:0,0,self.fixed&&swapped?736:414,self.fixed&&swapped?414:736);
}
- (CGPoint)convertPoint:(CGPoint)p toCoordinateSpace:(id<TLinkBasisSpace>)space {
    assert([NSThread isMainThread]&&[(BasisSpace *)space fixed]!=self.fixed);
    ++calls;
    const CGRect b=[self bounds];
    // Independently modeled continuous-edge UIKit rotation.
    const unsigned angle=(static_cast<unsigned>(turn)*(self.fixed?3u:1u))%4u;
    CGPoint out=p;
    if(angle==1)out=CGPointMake(b.size.height-p.y,p.x);
    if(angle==2)out=CGPointMake(b.size.width-p.x,b.size.height-p.y);
    if(angle==3)out=CGPointMake(p.y,b.size.width-p.x);
    if(mirror)out.x=-out.x;
    if(drift&&calls==12)out.y+=1;
    return out;
}
@end
@interface UIScreen : NSObject<TLinkBasisScreen>
@end
static UIScreen *screen;
static BasisSpace *ui,*fixed;
@implementation UIScreen
+ (id)mainScreen {assert([NSThread isMainThread]);return screen;}
- (id<TLinkBasisSpace>)coordinateSpace {return ui;}
- (id<TLinkBasisSpace>)fixedCoordinateSpace {return fixed;}
@end
static NSDictionary *invoke(){
    return B::invokeCoordinateBasis(@[],[]{return (NSString *)nil;},UIScreen.class);
}
static bool code(NSDictionary *reply,NSString *expected){return [reply[@"code"] isEqual:expected];}
int main(){@autoreleasepool{
    screen=[UIScreen new];ui=[BasisSpace new];fixed=[BasisSpace new];fixed.fixed=YES;
    assert(B::coordinateBasisSupported(UIScreen.class)&&!B::coordinateBasisSupported(NSObject.class));
    assert(code(B::invokeCoordinateBasis(@[@1],[]{return (NSString *)nil;},UIScreen.class),@"invalid_argument"));
    assert(code(B::invokeCoordinateBasis(@[],[]{return @"license_required";},UIScreen.class),@"license_required"));
    assert(calls==0);
    uint64_t generation=0;
    for(unsigned i=0;i<4;++i){
        turn=static_cast<B::QuarterTurn>(i);calls=0;
        NSDictionary *result=invoke();assert(code(result,@"ok")&&calls==20);
        NSDictionary *value=result[@"value"];
        assert([value[@"schema"] isEqual:@"screen_coordinate_basis_v2"]&&
            [value[@"uiToFixedQuarterTurnsClockwise"] unsignedIntValue]==i&&
            [value[@"uiPoints"][@"width"] isEqual:@414]&&
            [value[@"fixedPoints"][@"width"] isEqual:((i%2)?@736:@414)]&&
            [value[@"coordinateConvention"] isEqual:@"continuous_edges"]&&
            [value[@"touchMappingVerified"] isEqual:@NO]&&[value[@"captureMappingVerified"] isEqual:@NO]&&
            [value[@"physicalMappingVerified"] isEqual:@NO]&&[value[@"rotationContinuouslyTracked"] isEqual:@NO]&&
            [value[@"atomic"] isEqual:@NO]&&[value[@"deviceQualified"] isEqual:@NO]);
        uint64_t next=[value[@"generation"] unsignedLongLongValue];assert(next>generation);generation=next;
        assert([invoke()[@"value"][@"generation"] unsignedLongLongValue]==generation);
    }
    translated=true;calls=0;assert(code(invoke(),@"backend_unavailable")&&calls==0);translated=false;
    mirror=true;assert(code(invoke(),@"backend_unavailable"));mirror=false;
    calls=0;drift=true;assert(code(invoke(),@"backend_unavailable"));drift=false;
    assert([invoke()[@"value"][@"generation"] unsignedLongLongValue]>generation);
    unsigned stopChecks=0;calls=0;
    assert(code(B::invokeCoordinateBasis(@[],[&]{return ++stopChecks==3?@"cancelled":nil;},UIScreen.class),@"cancelled"));
    assert(calls==20);
    {
        TLinkSystemStatus::Admission a,b,c,d;assert(a&&b&&c&&d);
        assert(code(invoke(),@"busy"));
    }
    {
        auto parent=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(2),16);
        TLinkNativeBudgetScope budget(parent);
        assert(code(invoke(),@"output_limit"));
    }
    // The real worker entry must transfer onto the process main thread with
    // its child budget; a dispatch_main stand-in is not UIKit thread identity.
    calls=0;
    TLinkAppleFixtureMainLoop::runWorker([]{
        auto parent=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(5),2048);
        TLinkNativeBudgetScope budget(parent);
        assert(code(invoke(),@"ok")&&TLinkCurrentNativeBudget()==parent);
    });
    assert(calls==20);
    // Exercise the actual shared SDK registration/manifest/JS host, with the
    // same public selector-shaped provider, not a fabricated device endpoint.
    NSString *root=[NSTemporaryDirectory() stringByAppendingPathComponent:NSUUID.UUID.UUIDString];
    NSFileManager *fm=NSFileManager.defaultManager;
    assert([fm createDirectoryAtPath:root withIntermediateDirectories:NO attributes:nil error:nullptr]);
    @try{
        root=[root stringByResolvingSymlinksInPath];
        for(NSString *platform in @[@"rootfull",@"trollstore"]){
            using namespace TLinkJSSDK::Device;
            Endpoint endpoint;endpoint.platform=[platform isEqual:@"rootfull"]?Platform::Rootfull:Platform::TrollStore;
            endpoint.authorize=[](){return Code::OK;};endpoint.screenSupport=[](){return Code::OK;};
            endpoint.screen=[](Screen &,const std::function<bool()> &){return Code::Unsupported;};
            installEndpoint(std::move(endpoint));
            for(NSNumber *declare in @[@YES,@NO]){
                NSString *project=[root stringByAppendingPathComponent:[NSUUID.UUID.UUIDString stringByAppendingString:@".tl"]];
                assert([fm createDirectoryAtPath:project withIntermediateDirectories:NO attributes:nil error:nullptr]);
                NSDictionary *manifest=@{@"name":@"Basis fixture",@"runtime":@"javascriptcore",@"apiVersion":@2,@"entry":@"main.js",
                    @"coordinateSpace":@"native-pixels",@"execution":@"native",@"profile":@"rich",@"requiredCapabilities":@[@"runtime.info"],
                    @"optionalCapabilities":[declare boolValue]?@[@"screen.coordinateBasis"]:@[]};
                NSData *data=[NSJSONSerialization dataWithJSONObject:manifest options:0 error:nil];assert(data);
                assert([data writeToFile:[project stringByAppendingPathComponent:@"manifest.json"] atomically:YES]);
                assert([@"this.basis=device.screen.coordinateBasis();this.bad=device.screen.coordinateBasis(1);"
                    writeToFile:[project stringByAppendingPathComponent:@"main.js"] atomically:YES encoding:NSUTF8StringEncoding error:nullptr]);
                NSError *error=nil;TLinkJSManifest *bundle=[TLinkJSManifest openBundle:project error:&error];assert(bundle);
                JSContext *ctx=[JSContext new];calls=0;
                assert(TLinkJSSDKRun(ctx,bundle,platform,@"native",@"basis-fixture",^NSString *{return nil;},
                    ^(NSString *level,NSString *message){(void)level;(void)message;},^BOOL{return YES;}));
                assert([[ctx[@"bad"][@"code"] toString] isEqual:@"invalid_argument"]);
                if([declare boolValue]){
                    assert([ctx[@"basis"][@"ok"] toBool]&&calls==20);
                    assert([[ctx[@"basis"][@"value"][@"schema"] toString] isEqual:@"screen_coordinate_basis_v2"]&&
                        ![ctx[@"basis"][@"value"][@"touchMappingVerified"] toBool]);
                }else assert([[ctx[@"basis"][@"code"] toString] isEqual:@"permission_denied"]&&calls==0);
            }
        }
    }@finally{[fm removeItemAtPath:root error:nullptr];}
    puts("SDK v2 Apple coordinate basis: main-thread public selector observations, four rotations, inverse/drift/stop/budget and actual Root/Troll JSC manifest routing; no device/HID proof.");
}return 0;}
