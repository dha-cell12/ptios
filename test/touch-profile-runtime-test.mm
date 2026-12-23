#import <Foundation/Foundation.h>
#import <JavaScriptCore/JavaScriptCore.h>
#import <CoreGraphics/CoreGraphics.h>
#include "../shared/TLinkTouchProfilePrelude.h"
#include "../pccontrol/TLinkTaskContext.h"
#include <cassert>
#include <cstdio>
#include <stdexcept>
static const int TOUCH_DOWN=0,TOUCH_MOVE=1,TOUCH_UP=2;
@interface Screen:NSObject
+(CGFloat)getScreenWidth;+(CGFloat)getScreenHeight;
@end
@implementation Screen
+(CGFloat)getScreenWidth{return 1000;}+(CGFloat)getScreenHeight{return 2000;}
@end
static unsigned gates=0,downs=0,ups=0,moves=0,fault=0;
static bool allowed=true,stopOnGate=false;
static TLinkCancellationToken *token;
static bool TLinkRootfullLicenseTaskAllowed(int task,NSString **error){assert(task>=62&&task<=65);++gates;if(stopOnGate)[token cancel];if(!allowed&&error)*error=@"-1;;license_required\r\n";return allowed;}
static NSDictionary *zx_typedTouchFailure(NSString *code){return @{@"ok":@(false),@"error":code};}
static NSDictionary *zx_typedTouchStopped(const TLinkNativeBudgetPtr &budget){(void)budget;return zx_typedTouchFailure(@"stopped");}
static NSDictionary *zx_typedTouchReply(NSString *raw,const TLinkNativeBudgetPtr &budget){return budget->stopped()?zx_typedTouchStopped(budget):@{@"ok":@([raw isEqualToString:@"0\r\n"]),@"raw":raw};}
static void zx_performSingleTouch(int action,int finger,CGFloat x,CGFloat y){
    assert(finger>=0&&finger<20&&x>=0&&x<1000&&y>=0&&y<2000);
    if(action==TOUCH_UP){++ups;return;}if(action==TOUCH_DOWN)++downs;else ++moves;
    if(fault==1){fault=0;[NSException raise:@"ProfileFixture" format:@"emit"];}if(fault==2){fault=0;throw std::runtime_error("emit");}
    if(fault==3){fault=0;[token cancel];}
}
static void zx_performTouchFrame(int action,int base,const CGPoint *points,int count){for(int n=0;n<count;++n)zx_performSingleTouch(action,base+n,points[n].x,points[n].y);}
#include "../pccontrol/TouchProfileTask.inc"
#include "../shared/TLinkVPNHelperChild.h"
#include "../shared/TLinkHelperRPCReplay.h"
#import "../pccontrol/jsruntime/TLinkJSNativeRequest.h"
#include "ProfileHelperPolicyUnderTest.inc"
@interface UIScreen:NSObject
+(instancetype)mainScreen;
@property(nonatomic,readonly)CGFloat scale;
@property(nonatomic,readonly)CGRect bounds;
@end
@implementation UIScreen
+(instancetype)mainScreen{static UIScreen *screen=[UIScreen new];return screen;}
-(CGFloat)scale{return 1;}
-(CGRect)bounds{return CGRectMake(0,0,1000,2000);}
@end
static const int POC_TOUCH_DOWN=TOUCH_DOWN,POC_TOUCH_MOVE=TOUCH_MOVE,POC_TOUCH_UP=TOUCH_UP;
static const TLinkVPNHelperChild::Stop *sTLinkScriptHelperStop=nullptr;
static NSData *TLinkError(NSString *code){return [[@"-1;;" stringByAppendingString:code] dataUsingEncoding:NSUTF8StringEncoding];}
static NSData *TLinkSuccess(NSString *text){(void)text;return [@"0\r\n" dataUsingEncoding:NSUTF8StringEncoding];}
static void TLinkPerformSingleTouch(int action,int finger,CGFloat x,CGFloat y){zx_performSingleTouch(action,finger,x,y);}
static void TLinkPerformTouchFrame(int action,int base,const CGPoint *points,int count){zx_performTouchFrame(action,base,points,count);}
#include "../stream-app/streamd/TouchProfileTask.inc"
@protocol ProfileExport<JSExport>
-(NSDictionary *)getScreenSize;
JSExportAs(tap,-(NSDictionary *)tap:(double)x y:(double)y);
JSExportAs(swipe,-(NSDictionary *)swipe:(double)x y:(double)y x2:(double)x2 y2:(double)y2 duration:(double)duration);
@end
@interface ProfileHost:NSObject<ProfileExport>
@property(nonatomic)unsigned originalCalls;
@end
@implementation ProfileHost
-(NSDictionary *)getScreenSize{return @{@"ok":@(true),@"width":@1000,@"height":@2000};}
-(NSDictionary *)tap:(double)x y:(double)y{(void)x;(void)y;++self.originalCalls;return @{@"ok":@(true),@"raw":@"legacy"};}
-(NSDictionary *)swipe:(double)x y:(double)y x2:(double)x2 y2:(double)y2 duration:(double)duration{(void)x;(void)y;(void)x2;(void)y2;(void)duration;++self.originalCalls;return @{@"ok":@(true),@"raw":@"legacy"};}
@end
static TLinkTaskExecutionContext *context(){TLinkTaskExecutionContext *value=[TLinkTaskExecutionContext new];value.cancellationToken=[TLinkCancellationToken new];value.defaultTimeoutSeconds=30;value.defaultMaxOutputBytes=4096;token=value.cancellationToken;return value;}
static NSDictionary *envelope(int task,int count=1){NSMutableArray *rows=[NSMutableArray array];
    for(int n=0;n<count;++n)[rows addObject:@{@"task":@(task),@"durationMs":@0,@"finger":@0,@"fingerCount":@1,@"zoom":@(false),@"frames":task==62?@[@[@[@100,@200]]]:@[@[@[@100,@200]],@[@[@200,@300]]]}];
    return @{@"v":@1,@"plans":rows};}
static void trollCases(){
    auto body=[](NSDictionary *value){NSData *data=[NSJSONSerialization dataWithJSONObject:value options:0 error:nil];return [@"__touch_profile_v1:" stringByAppendingString:[data base64EncodedStringWithOptions:0]];};
    NSString *wire=body(envelope(62));const unsigned before=downs;
    assert(![TLinkHandleProfiledTouch(62,wire) isEqual:TLinkSuccess(@"")]&&downs==before);
    const TLinkVPNHelperChild::Stop owner(nullptr,[](void *)->bool{return [token isCancelled];});
    sTLinkScriptHelperStop=&owner;
    for(unsigned kind=0;kind<4;++kind){context();fault=kind;const unsigned oldDown=downs,oldUp=ups;
        NSData *reply=TLinkHandleProfiledTouch(62,wire);
        assert([reply isEqual:TLinkSuccess(@"")]==(kind==0)&&downs==oldDown+1&&ups==oldUp+1);
    }
    context();[token cancel];const unsigned pre=downs;
    assert(![TLinkHandleProfiledTouch(62,wire) isEqual:TLinkSuccess(@"")]&&downs==pre);
    context();assert(![TLinkHandleProfiledTouch(63,wire) isEqual:TLinkSuccess(@"")]&&downs==pre);
    assert(![TLinkHandleProfiledTouch(62,@"short") isEqual:TLinkSuccess(@"")]);
    for(unsigned n=0;n<128;++n){context();assert([TLinkHandleProfiledTouch(65,body(envelope(62,2))) isEqual:TLinkSuccess(@"")]);}
    sTLinkScriptHelperStop=nullptr;
}
static void replayCases(){
    using D=TLinkHelperRPCReplay::Decision;TLinkHelperRPCReplay replay;D decision;TLinkTaskExecutionContext *parent=context();
    NSArray *arguments=@[@100,@200,@{@"__tlinkTouchProfileV1":envelope(62)}];
    const unsigned before=downs;
    NSDictionary *(^execute)(void)=^NSDictionary *{return TLinkExecuteProfiledTouch(62,arguments.lastObject[@"__tlinkTouchProfileV1"],parent);};
    NSDictionary *first=TLinkHelperRPCDispatch(replay,@"profile-retry",@"tap",arguments,execute,decision);
    assert(decision==D::Execute&&[first[@"ok"] boolValue]&&downs==before+1);
    NSDictionary *second=TLinkHelperRPCDispatch(replay,@"profile-retry",@"tap",arguments,execute,decision);
    assert(decision==D::Replay&&[first isEqual:second]&&downs==before+1);
    NSArray *changed=@[@101,@200,@{@"__tlinkTouchProfileV1":envelope(62)}];
    NSDictionary *collision=TLinkHelperRPCDispatch(replay,@"profile-retry",@"tap",changed,execute,decision);
    assert(decision==D::Collision&&![collision[@"ok"] boolValue]&&downs==before+1);
}
static void helperPolicyCases(){
    for(NSString *kind in @[@"tap",@"swipe",@"gesture",@"TAP"]){
        NSDictionary *reply=TLinkautoJSHelperRPCPolicy(@"batch",@[@[@{@"type":kind}]],nil);
        assert([reply[@"allowed"] boolValue]&&![reply[@"admin"] boolValue]);
    }
    for(id commands in @[@[@"10raw"],@[@{@"type":@"runTask"}],@[@42],@[@{}],[NSNull null]]){
        assert(![TLinkautoJSHelperRPCPolicy(@"batch",@[commands],nil)[@"allowed"] boolValue]);
    }
    NSMutableArray *large=[NSMutableArray array];for(unsigned n=0;n<257;++n)[large addObject:@{@"type":@"tap"}];
    assert(![TLinkautoJSHelperRPCPolicy(@"batch",@[large],nil)[@"allowed"] boolValue]);
    assert(![TLinkautoJSHelperRPCPolicy(TLinkJSNativeMethodRawTask,@[@"10raw"],nil)[@"allowed"] boolValue]);
}
int main(){@autoreleasepool{
    JSContext *js=[JSContext new];ProfileHost *host=[ProfileHost new];js[@"device"]=host;
    TLinkTaskExecutionContext *parent=context();__block unsigned nativeCalls=0;
    TLinkInstallTouchProfile(js,@"root",^NSDictionary *(NSString *method,NSArray *arguments){++nativeCalls;return TLinkExecuteProfiledTouch(TLinkTouchProfileTask(method),arguments.lastObject[@"__tlinkTouchProfileV1"],parent);});
    assert(!js.exception);
    [js evaluateScript:@"device.tap(100,200); device.setTouchProfile({preset:'natural-light',seed:9}); device.tap(100,200); device.tap(100,200,{touchProfile:'exact'}); device.setTouchProfile('exact'); device.tap(100,200);"];
    if(js.exception)fprintf(stderr,"JavaScriptCore profile error: %s\n",js.exception.toString.UTF8String);
    assert(!js.exception&&nativeCalls==1&&host.originalCalls==3&&downs==1&&ups==1&&gates==1);
    for(unsigned kind=0;kind<4;++kind){parent=context();allowed=kind!=0;stopOnGate=kind==1;fault=kind==2?1:kind==3?2:0;
        const unsigned before=ups;NSDictionary *reply=TLinkExecuteProfiledTouch(62,envelope(62),parent);
        assert(![reply[@"ok"] boolValue]);if(kind>=2)assert(ups==before+1);else assert(ups==before);}
    allowed=true;stopOnGate=false;parent=context();fault=3;const unsigned before=ups;
    assert(![TLinkExecuteProfiledTouch(62,envelope(62),parent)[@"ok"] boolValue]&&ups==before+1);
    parent=context();const unsigned beforeGates=gates;assert(![TLinkExecuteProfiledTouch(63,envelope(62),parent)[@"ok"] boolValue]&&gates==beforeGates);
    NSMutableDictionary *invalid=[envelope(62,2) mutableCopy];NSMutableArray *rows=[invalid[@"plans"] mutableCopy];rows[1]=@{};invalid[@"plans"]=rows;
    const unsigned beforeInvalid=downs;assert(![TLinkExecuteProfiledTouch(65,invalid,parent)[@"ok"] boolValue]&&downs==beforeInvalid&&gates==beforeGates);
    parent=context();parent.defaultTimeoutSeconds=0.001;[NSThread sleepForTimeInterval:0.002];
    auto expired=std::make_shared<TLinkNativeBudget>([token nativeCancellation],TLinkNativeNowNs()-1,4096);[parent setNativeBudget:expired];
    assert(![TLinkExecuteProfiledTouch(62,envelope(62),parent)[@"ok"] boolValue]&&downs==beforeInvalid);
    for(unsigned n=0;n<128;++n){parent=context();assert([TLinkExecuteProfiledTouch(65,envelope(62,2),parent)[@"ok"] boolValue]);}
    helperPolicyCases();replayCases();trollCases();
    assert(downs==ups&&!TLinkCurrentNativeBudget());
    puts("Touch profile Foundation/JSCore passed: actual JSExport opt-in/exact calls, root/TrollStore entries, plan preflight, original gate, stop/deadline/NS/C++ cleanup, real RPC replay/collision and 256 batch lifecycles. HID is controlled; device qualification pending.");
}return 0;}
