#pragma once
#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>
#include "TLinkJSCoordinateBasisCore.h"
#include "../TLinkNativeDispatch.h"
#include "../TLinkSystemStatus.h"
#include <functional>

// Public UIKit selector shapes without importing UIKit on the macOS stand-in.
@protocol TLinkBasisSpace <NSObject>
- (CGRect)bounds;
- (CGPoint)convertPoint:(CGPoint)point toCoordinateSpace:(id<TLinkBasisSpace>)space;
@end
@protocol TLinkBasisScreen <NSObject>
+ (id)mainScreen;
- (id<TLinkBasisSpace>)coordinateSpace;
- (id<TLinkBasisSpace>)fixedCoordinateSpace;
@end

namespace TLinkJSSDK { namespace CoordinateBasis {
using Stop=std::function<NSString *()>;
inline bool coordinateBasisSupported(Class factory=NSClassFromString(@"UIScreen")){
    @try{
        return factory&&[factory respondsToSelector:@selector(mainScreen)]&&
            [factory instancesRespondToSelector:@selector(coordinateSpace)]&&
            [factory instancesRespondToSelector:@selector(fixedCoordinateSpace)];
    }@catch(__unused NSException *exception){return false;}
}
inline bool extent(CGRect rect,Extent &out){
    if(rect.origin.x!=0||rect.origin.y!=0)return false;
    const Extent value{double(rect.size.width),double(rect.size.height)};
    if(!Coordinate::valid(value))return false;
    out=value;return true;
}
inline bool readSample(id<TLinkBasisSpace> ui,id<TLinkBasisSpace> fixed,Sample &out){
    if(!ui||!fixed||![ui respondsToSelector:@selector(bounds)]||![fixed respondsToSelector:@selector(bounds)]||
        ![ui respondsToSelector:@selector(convertPoint:toCoordinateSpace:)]||
        ![fixed respondsToSelector:@selector(convertPoint:toCoordinateSpace:)])return false;
    Sample sample;
    if(!extent([ui bounds],sample.ui)||!extent([fixed bounds],sample.fixed))return false;
    const auto first=probes(sample.ui),second=probes(sample.fixed);
    for(size_t i=0;i<first.size();++i){
        if(TLinkNativeStopped())return false;
        const CGPoint a=[ui convertPoint:CGPointMake(first[i].x,first[i].y) toCoordinateSpace:fixed];
        const CGPoint b=[fixed convertPoint:CGPointMake(second[i].x,second[i].y) toCoordinateSpace:ui];
        sample.forward[i]={double(a.x),double(a.y)};sample.reverse[i]={double(b.x),double(b.y)};
    }
    Extent lastUI,lastFixed;
    if(!extent([ui bounds],lastUI)||!extent([fixed bounds],lastFixed)||
        !Coordinate::same(lastUI,sample.ui)||!Coordinate::same(lastFixed,sample.fixed))return false;
    out=sample;return true;
}
inline Tracker &basisTracker(){static Tracker tracker;return tracker;}
inline NSDictionary *failure(NSString *code){
    return @{@"ok":@NO,@"code":code,@"error":@"Screen coordinate basis unavailable",@"retryable":@NO};
}
inline NSDictionary *invokeCoordinateBasis(id arguments,const Stop &stop,Class factory=NSClassFromString(@"UIScreen")){
    @try{try{
        if(![arguments isKindOfClass:NSArray.class]||[arguments count]!=0)return failure(@"invalid_argument");
        if(!stop)return failure(@"cancelled");
        if(NSString *code=stop())return failure(code);
        if(!coordinateBasisSupported(factory))return failure(@"unsupported");
        const auto parent=TLinkCurrentNativeBudget();
        const auto budget=parent?std::make_shared<TLinkNativeBudget>(TLinkNativeDeadline(2),parent):
            std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(2),2048);
        TLinkNativeBudgetScope scope(budget);
        const auto check=[&]()->NSString *{
            if(NSString *code=stop())return code;
            switch(budget->reason()){
                case TLinkNativeStop::Cancelled:return @"cancelled";
                case TLinkNativeStop::Deadline:return @"timeout";
                case TLinkNativeStop::OutputLimit:return @"output_limit";
                case TLinkNativeStop::None:return nil;
            }return @"cancelled";
        };
        if(NSString *code=check())return failure(code);
        TLinkSystemStatus::Admission admission;if(!admission)return failure(@"busy");
        __block Basis basis;
        __block bool observed=false;
        const uint64_t started=TLinkNativeNowNs()/1000000;
        const dispatch_block_t read=^{
            // Serialize tracker publications with the actual main-thread
            // observations, not with caller-thread return scheduling.
            struct InvalidatesOnFailure{
                bool &success;
                ~InvalidatesOnFailure(){if(!success)basisTracker().invalidate();}
            } invalidates{observed};
            @try{try{
                if(TLinkNativeStopped())return;
                Class<TLinkBasisScreen> screenClass=(Class<TLinkBasisScreen>)factory;
                id<TLinkBasisScreen> screen=[screenClass mainScreen];
                id<TLinkBasisSpace> ui=[screen coordinateSpace],fixed=[screen fixedCoordinateSpace];
                Sample first,second;
                if(!readSample(ui,fixed,first)||TLinkNativeStopped())return;
                id<TLinkBasisScreen> lastScreen=[screenClass mainScreen];
                id<TLinkBasisSpace> lastUI=[lastScreen coordinateSpace],lastFixed=[lastScreen fixedCoordinateSpace];
                // Do not trust two different display/coordinate-space identities.
                if(screen!=lastScreen||ui!=lastUI||fixed!=lastFixed||!readSample(lastUI,lastFixed,second)||TLinkNativeStopped())return;
                if([screenClass mainScreen]!=screen||[screen coordinateSpace]!=ui||[screen fixedCoordinateSpace]!=fixed)return;
                observed=coherent(first,second,basis)&&basisTracker().publish(basis);
            }catch(...){observed=false;}}
            @catch(__unused NSException *exception){observed=false;}
        };
        // Existing cooperative main-queue convention: expired queued work
        // is skipped, but a synchronous caller cannot preempt prior opaque
        // main-queue work. This is a budget gate, not a hard latency promise.
        if([NSThread isMainThread])read();else TLinkNativeDispatchSync(dispatch_get_main_queue(),read);
        if(NSString *code=check())return failure(code);
        if(!observed)return failure(@"backend_unavailable");
        const uint64_t ended=TLinkNativeNowNs()/1000000;
        constexpr uint64_t exact=9007199254740991ULL;
        if(started>exact||ended>exact||ended<started)return failure(@"backend_unavailable");
        NSDictionary *reply=@{@"ok":@YES,@"code":@"ok",@"value":@{
            @"schema":@"screen_coordinate_basis_v2",@"source":@"UIKit.coordinateSpace_conversion",
            @"status":@"observed",@"uiPoints":@{@"width":@(basis.ui.width),@"height":@(basis.ui.height)},
            @"fixedPoints":@{@"width":@(basis.fixed.width),@"height":@(basis.fixed.height)},
            @"uiToFixedQuarterTurnsClockwise":@(static_cast<unsigned>(basis.turn)),
            @"coordinateConvention":@"continuous_edges",@"generation":@(basis.generation),@"generationSource":@"observed_basis_only",
            @"startedMonoMs":@(started),@"completedMonoMs":@(ended),@"atomic":@NO,@"rotationContinuouslyTracked":@NO,
            @"captureMappingVerified":@NO,@"touchMappingVerified":@NO,@"physicalMappingVerified":@NO,@"deviceQualified":@NO}};
        NSData *encoded=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];
        if(!encoded||encoded.length>2048||!budget->outputAllowed(encoded.length))return failure(@"output_limit");
        if(NSString *code=check())return failure(code);
        return reply;
    }catch(...){return failure(@"backend_unavailable");}}
    @catch(__unused NSException *exception){return failure(@"backend_unavailable");}
}
}}
