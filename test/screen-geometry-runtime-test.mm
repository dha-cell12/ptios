#include "../shared/TLinkScreenGeometryNative.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>

// Provider double only; compile/execute the actual sampler, parser, codec and
// dispatch/budget scopes. Actual UIKit orientation remains device qualification.
static TLinkNativeBudgetPtr expectedBudget;
static unsigned screenReads=0;
static bool throwScreen=false;
@interface GeometrySpace:NSObject <TLinkGeometryCoordinateSpace>
@property(nonatomic,assign) CGRect bounds;
@end
@implementation GeometrySpace
@end
@interface UIScreen:NSObject <TLinkGeometryScreen>
@property(nonatomic,assign) CGRect bounds,nativeBounds;
@property(nonatomic,assign) CGFloat scale,nativeScale;
@property(nonatomic,strong) GeometrySpace *fixedCoordinateSpace;
@end
@implementation UIScreen
+ (instancetype)mainScreen{
    assert([NSThread isMainThread]);assert(TLinkCurrentNativeBudget()==expectedBudget);++screenReads;
    if(throwScreen)[NSException raise:@"InjectedScreenFailure" format:@"sample"];
    static UIScreen *screen;static dispatch_once_t once;dispatch_once(&once,^{
        screen=[UIScreen new];screen.bounds=CGRectMake(0,0,390,844);screen.scale=2;screen.nativeScale=3;
        screen.nativeBounds=CGRectMake(0,0,1170,2532);screen.fixedCoordinateSpace=[GeometrySpace new];screen.fixedCoordinateSpace.bounds=screen.bounds;
    });return screen;
}
@end
static void codecCases(){
    TLinkGeometryQuery query;
    assert(TLinkGeometryReadBody(TLinkGeometryBody(@{}),query));
    for(id invalid in @[@[],@1,@{@"frameId":@YES},@{@"frameId":@0},@{@"frameId":@1.1},@{@"frameId":@4294967296ULL},
        @{@"override":@{}},@{@"maxAgeMs":@1},@{@"frameId":@1,@"maxAgeMs":@5001},@{@"frameId":@1,@"maxAgeMs":@"1"},
        @{@"frameId":@1,@"convert":@{@"from":@"normalized",@"to":@"capture_pixels",@"point":@[@1,@2],@"clamp":@1}},
        @{@"frameId":@1,@"convert":@{@"from":@"pixel",@"to":@"capture_pixels",@"point":@[@1,@2]}},
        @{@"frameId":@1,@"convert":@{@"from":@"normalized",@"to":@"capture_pixels",@"point":@[@1,@2,@3]}},
        @{@"frameId":@1,@"convert":@{@"from":@"normalized",@"to":@"capture_pixels",@"point":@[@1,@2],@"rect":@[@0,@0,@1,@1]}}])
        assert(!TLinkGeometryBody(invalid));
    for(NSString *invalid in @[@"geometry_v2;;",@"geometry_v2;;e30=;;",@"geometry_v2;;e30=\n",@"geometry_v2;;W10=",@"geometry_v2;;eyJmcmFtZUlkIjoxLjV9"])
        assert(!TLinkGeometryReadBody(invalid,query));
    assert(![TLinkGeometryDecodeResult(@{@"ok":@YES,@"raw":@"0;;e30="})[@"ok"] boolValue]);
    NSDictionary *failed=@{@"ok":@NO,@"raw":@"1;;frame_not_found"};assert([TLinkGeometryDecodeResult(failed)[@"error"] isEqual:@"frame_not_found"]);
}
static void samplerCases(){
    using namespace TLinkScreenGeometry;
    auto first=TLinkGeometryObserve(),second=TLinkGeometryObserve();assert(first.sample.valid&&first.generation==second.generation);
    auto frame=captured(first,second,TLinkScreenGeometry::Size{780,1688});assert(frame.captured&&frame.contextStable&&!frame.uiMappingVerified);
    TLinkGeometryQuery query;query.frameId=1;NSString *error=nil;
    NSString *encoded=TLinkGeometryEncode(frame,query,@"fixture",&error);assert(encoded&&!error);
    NSDictionary *decoded=TLinkGeometryDecodeResult(@{@"ok":@YES,@"raw":[@"0;;" stringByAppendingString:encoded]});
    NSDictionary *geometry=decoded[@"geometry"];assert([geometry[@"scale"] intValue]==2&&[geometry[@"nativeScale"] intValue]==3);
    assert([geometry[@"orientation"] isEqual:@"unknown"]&&![geometry[@"verified"] boolValue]);
    UIScreen *screen=[UIScreen mainScreen];screen.bounds=CGRectMake(0,0,844,390);screen.scale=3;
    auto rotated=TLinkGeometryObserve();assert(rotated.generation>frame.generation&&frame.sample.scale==2);
    assert(!captured(first,rotated,TLinkScreenGeometry::Size{780,1688}).contextStable);
    query.conversion=true;query.from=Space::CapturePoints;query.to=Space::Pixels;query.point=TLinkScreenGeometry::Point{10,20};
    encoded=TLinkGeometryEncode(frame,query,@"fixture",&error);assert(encoded);
    decoded=TLinkGeometryDecodeResult(@{@"ok":@YES,@"raw":[@"0;;" stringByAppendingString:encoded]});
    assert([decoded[@"geometry"][@"converted"][0] intValue]==20&&[decoded[@"geometry"][@"converted"][1] intValue]==40);
    query.to=Space::UIPoints;error=nil;assert(!TLinkGeometryEncode(frame,query,@"fixture",&error)&&[error isEqual:@"geometry_transform_unsupported"]);
    throwScreen=true;auto unavailable=TLinkGeometryObserve();throwScreen=false;assert(!unavailable.sample.valid);
    screen.scale=NAN;assert(!TLinkGeometryObserve().sample.valid);screen.scale=2;
    // Scoped conversion input cannot relabel actual provider measurements.
    auto synthetic=frame;synthetic.sample.scale=8;{Scope scope(&synthetic);assert(TLinkGeometryObserve().sample.scale==2);}assert(!context());
}
int main(){
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED,0),^{@autoreleasepool{
        auto budget=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(10),16384);
        TLinkNativeBudgetScope scope(budget);expectedBudget=budget;
        // Off-main entry exercises the actual production main-queue transfer.
        auto observed=TLinkGeometryObserve();assert(observed.sample.valid);
        TLinkNativeDispatchSync(dispatch_get_main_queue(),^{@autoreleasepool{codecCases();samplerCases();}});
        const auto reads=screenReads;auto cancelled=std::make_shared<TLinkNativeCancellation>();cancelled->cancel();
        {TLinkNativeBudgetScope stopped(std::make_shared<TLinkNativeBudget>(cancelled,0,32));assert(!TLinkGeometryObserve().sample.valid);}
        assert(screenReads==reads&&TLinkCurrentNativeBudget()==budget);
        puts("G1 Foundation passed: actual sampler/strict codec, main-thread parent scope, provider faults, immutable stored scale, unknown UI mapping and cancellation. UIKit/device NOT qualified.");
    }std::exit(0);});dispatch_main();
}
