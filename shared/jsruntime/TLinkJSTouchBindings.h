#pragma once
#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#include "TLinkJSTouchCore.h"
#include <stdexcept>

namespace TLinkJSSDK { namespace Touch {
// Translate native exceptions at every driver boundary so the C++ engine can
// always run its lease/UP cleanup, including a partially committed DOWN.
class SafeDriver : public Driver {
    Driver &target_;
public:
    explicit SafeDriver(Driver &target):target_(target){}
#define TLINK_TOUCH_SAFE(expression) @try{return (expression);}@catch(__unused NSException *exception){throw std::runtime_error("native_touch_exception");}
    Code availability()override{TLINK_TOUCH_SAFE(target_.availability())}
    Code beginOperation(Operation op)override{TLINK_TOUCH_SAFE(target_.beginOperation(op))}
    void endOperation()override{TLINK_TOUCH_SAFE(target_.endOperation())}
    void close()override{TLINK_TOUCH_SAFE(target_.close())}
    Code rejectedCode()override{TLINK_TOUCH_SAFE(target_.rejectedCode())}
    bool remoteOperations()override{TLINK_TOUCH_SAFE(target_.remoteOperations())}
    Result invokeRemote(Operation op,const Plan &plan)override{TLINK_TOUCH_SAFE(target_.invokeRemote(op,plan))}
    Owner owner()override{TLINK_TOUCH_SAFE(target_.owner())}
    bool geometry(double &w,double &h)override{TLINK_TOUCH_SAFE(target_.geometry(w,h))}
    uint64_t geometryGeneration()override{TLINK_TOUCH_SAFE(target_.geometryGeneration())}
    Code check(const Owner &o,double w,double h)override{TLINK_TOUCH_SAFE(target_.check(o,w,h))}
    Code acquire(const Owner &o,uint32_t fingers,uint64_t &lease)override{TLINK_TOUCH_SAFE(target_.acquire(o,fingers,lease))}
    Delivery emit(const Owner &o,uint64_t lease,Phase p,unsigned finger,const Point &point,bool cleanup)override{
        TLINK_TOUCH_SAFE(target_.emit(o,lease,p,finger,point,cleanup))
    }
    bool atomicPairs()override{TLINK_TOUCH_SAFE(target_.atomicPairs())}
    Delivery emitPair(const Owner &o,uint64_t lease,Phase p,const Pair &points,bool cleanup)override{
        TLINK_TOUCH_SAFE(target_.emitPair(o,lease,p,points,cleanup))
    }
    Code waitUntil(const Owner &o,uint64_t lease,uint64_t ns)override{TLINK_TOUCH_SAFE(target_.waitUntil(o,lease,ns))}
    bool release(const Owner &o,uint64_t lease)override{TLINK_TOUCH_SAFE(target_.release(o,lease))}
    uint64_t now()override{TLINK_TOUCH_SAFE(target_.now())}
#undef TLINK_TOUCH_SAFE
};
inline bool number(id value,double &out){
    if(![value isKindOfClass:NSNumber.class] || CFGetTypeID((__bridge CFTypeRef)value)==CFBooleanGetTypeID())return false;
    out=[value doubleValue];return std::isfinite(out);
}
inline bool fields(id value,NSArray<NSString *> *allowed){
    if(![value isKindOfClass:NSDictionary.class])return false;
    for(id key in value)if(![key isKindOfClass:NSString.class]||![allowed containsObject:key])return false;
    return true;
}
// Exact integer input from a native/JSON decimal must not pass solely because
// doubleValue rounded it to the nearest accepted driver index or generation.
inline bool exactWhole(id value,double n){
    if(n<0||n>9007199254740991.0||std::floor(n)!=n)return false;
    if([value isKindOfClass:NSDecimalNumber.class]){
        const NSDecimal actual=[(NSDecimalNumber *)value decimalValue];
        const NSDecimal expected=[[NSDecimalNumber decimalNumberWithMantissa:uint64_t(n) exponent:0 isNegative:NO] decimalValue];
        if(NSDecimalIsNotANumber(&actual)||NSDecimalCompare(&actual,&expected)!=NSOrderedSame)return false;
    }
    return true;
}
inline bool integer(id value,uint32_t minimum,uint32_t maximum,uint32_t &out){
    double n=0;if(!number(value,n)||n<minimum||n>maximum||!exactWhole(value,n))return false;
    out=uint32_t(n);return true;
}
inline bool point(id value,Point &out){
    if(!fields(value,@[@"x",@"y",@"space"])||[value count]!=3||![value[@"space"] isKindOfClass:NSString.class])return false;
    NSString *space=value[@"space"];
    if([space isEqual:@"touch-pixels"])out.space=Coordinate::Space::TouchPixels;
    else if([space isEqual:@"normalized"])out.space=Coordinate::Space::Normalized;
    else if([space isEqual:@"native-pixels"])out.space=Coordinate::Space::NativePixels;
    else if([space isEqual:@"render-pixels"])out.space=Coordinate::Space::RenderPixels;
    else if([space isEqual:@"frame-pixels"])out.space=Coordinate::Space::FramePixels;
    else if([space isEqual:@"ui-points"])out.space=Coordinate::Space::UIPoints;
    else return false;
    if(!number(value[@"x"],out.x)||!number(value[@"y"],out.y)||out.x<0||out.y<0||out.x>2147483647.0||out.y>2147483647.0)return false;
    if(out.space==Coordinate::Space::Normalized)return out.x<1&&out.y<1;
    return out.space==Coordinate::Space::UIPoints||(exactWhole(value[@"x"],out.x)&&exactWhole(value[@"y"],out.y));
}
inline Operation kind(NSString *type){
    if([type isEqual:@"tap"])return Operation::TouchTap;
    if([type isEqual:@"swipe"])return Operation::TouchSwipe;
    if([type isEqual:@"longPress"])return Operation::TouchLongPress;
    if([type isEqual:@"gesture"])return Operation::TouchGesture;
    return Operation(0);
}
inline Code decode(Operation op,id value,std::vector<Command> &out){
    if(!operation(op))return Code::InvalidArgument;
    NSArray *list=nil;
    if(op==Operation::TouchBatch){if(![value isKindOfClass:NSArray.class])return Code::InvalidArgument;list=value;}
    else {if(![value isKindOfClass:NSDictionary.class])return Code::InvalidArgument;list=@[value];}
    if(!list.count||list.count>MaxCommands)return Code::InvalidArgument;
    std::vector<Command> commands;commands.reserve(list.count);size_t totalPoints=0;
    for(id raw in list){
        if(![raw isKindOfClass:NSDictionary.class]||![raw[@"type"] isKindOfClass:NSString.class])return Code::InvalidArgument;
        Command command;command.operation=kind(raw[@"type"]);
        if(!operation(command.operation)||(op!=Operation::TouchBatch&&op!=command.operation)||
            !integer(raw[@"durationMs"],1,MaxTouchDurationMs,command.durationMs))return Code::InvalidArgument;
        if(command.operation==Operation::TouchTap||command.operation==Operation::TouchLongPress){
            if(!fields(raw,@[@"type",@"x",@"y",@"space",@"durationMs"]))return Code::InvalidArgument;
            Point p;if(!point(@{@"x":raw[@"x"]?:NSNull.null,@"y":raw[@"y"]?:NSNull.null,@"space":raw[@"space"]?:NSNull.null},p))return Code::InvalidArgument;
            command.points.push_back(p);
        }else if(command.operation==Operation::TouchSwipe){
            if(!fields(raw,@[@"type",@"from",@"to",@"durationMs"]))return Code::InvalidArgument;
            Point a,b;if(!point(raw[@"from"],a)||!point(raw[@"to"],b))return Code::InvalidArgument;
            command.points.push_back(a);command.points.push_back(b);
        }else if(command.operation==Operation::TouchGesture){
            if(!fields(raw,@[@"type",@"points",@"durationMs",@"finger"])||![raw[@"points"] isKindOfClass:NSArray.class])return Code::InvalidArgument;
            uint32_t finger=0;if(raw[@"finger"]&&!integer(raw[@"finger"],0,9,finger))return Code::InvalidArgument;
            command.finger=finger;NSArray *points=raw[@"points"];
            if(points.count<2||points.count>MaxPointsPerGesture)return Code::InvalidArgument;
            if(points.count>MaxBatchPoints-totalPoints)return Code::OutputLimit;
            for(id p in points){Point q;if(!point(p,q))return Code::InvalidArgument;command.points.push_back(q);}
        }else return Code::InvalidArgument;
        if(command.points.size()>MaxBatchPoints-totalPoints)return Code::OutputLimit;
        totalPoints+=command.points.size();commands.push_back(std::move(command));
    }
    out=std::move(commands);return Code::OK;
}
inline NSDictionary *reply(const Result &result){
    NSDictionary *progress=@{@"completedCommands":@(result.completed),@"injectedFrames":@(result.frames),
        @"effect":result.started?(result.code==Code::OK?@"injected":@"partial_or_uncertain"):@"none",
        @"cleanupComplete":@(result.cleanupComplete),@"physicalCompletionVerified":@NO};
    if(result.code==Code::OK)return @{@"ok":@YES,@"code":@"ok",@"value":progress};
    NSString *code=[NSString stringWithUTF8String:name(result.code)];
    return @{@"ok":@NO,@"code":code,@"error":code,@"retryable":@NO,@"progress":progress};
}
inline NSDictionary *invoke(Operation op,id value,const DriverPtr &driver){
    Result result;
    @try{try{
        std::vector<Command> commands;
        result.code=decode(op,value,commands);if(result.code!=Code::OK)return reply(result);
        if(!driver){result.code=Code::Unsupported;return reply(result);}
        SafeDriver safe(*driver);
        result.code=safe.beginOperation(op);if(result.code!=Code::OK)return reply(result);
        struct OperationScope {SafeDriver &driver;~OperationScope(){try{driver.endOperation();}catch(...){}}} operationScope{safe};
        double width=0,height=0;
        if(!safe.geometry(width,height)){
            result.code=safe.availability();if(result.code==Code::OK)result.code=Code::BackendUnavailable;return reply(result);
        }
        Plan plan;result.code=prepareCoordinates(commands,width,height,plan);if(result.code!=Code::OK)return reply(result);
        result=safe.remoteOperations()?safe.invokeRemote(op,plan):execute(plan,safe.owner(),safe);return reply(result);
    }catch(...){result.code=Code::OutcomeUncertain;return reply(result);}}
    @catch(__unused NSException *exception){result.code=Code::OutcomeUncertain;return reply(result);}
}
}}
