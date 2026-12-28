#pragma once
#include "TLinkJSTouchRPC.h"
#include "TLinkJSTouchBindings.h"
#include "TLinkJSTouchNative.h"
#include "../TLinkHelperRPCIdentity.h"
#include "../TLinkHelperRequestDeadline.h"

namespace TLinkJSSDK { namespace Touch { namespace RPC {
inline NSString *snapshotMethod(){return @"sdkV2.touch.capabilities";}
inline NSString *effectMethod(){return @"sdkV2.touch";}
inline bool method(NSString *value){return [value isEqual:snapshotMethod()]||[value isEqual:effectMethod()];}
inline NSString *contract(){return @"sdk_v2_touch_rpc_2";}
inline bool readCode(id value,Code &out){
    return [value isKindOfClass:NSString.class]&&stableCode([value UTF8String],out)&&
        [value isEqualToString:[NSString stringWithUTF8String:name(out)]];
}
inline bool boolean(id value,bool &out){
    if(![value isKindOfClass:NSNumber.class]||CFGetTypeID((__bridge CFTypeRef)value)!=CFBooleanGetTypeID())return false;
    out=[value boolValue];return true;
}
inline NSDictionary *identity(NSString *helper,NSString *session,NSString *run){return @{@"helper":helper?:@"",@"session":session?:@"",@"run":run?:@""};}
inline bool validIdentity(NSDictionary *value){
    return fields(value,@[@"helper",@"session",@"run"])&&[value count]==3&&
        !TLinkHelperRPCIdentityBytes(value[@"helper"]).empty()&&!TLinkHelperRPCIdentityBytes(value[@"session"]).empty()&&!TLinkHelperRPCIdentityBytes(value[@"run"]).empty();
}
inline NSDictionary *request(NSDictionary *owner,Window window){
    return @{@"contract":contract(),@"owner":owner,@"requestDeadline":@{@"clock":@"mach_continuous_ms_v1",@"issuedMs":@(window.issued),@"expiresMs":@(window.expires)}};
}
// C++ references do not perform ARC's autoreleasing out-parameter writeback.
// All callers retain the validated body in a strong local for the operation.
inline bool readRequest(NSString *methodName,NSArray *arguments,NSDictionary *owner,NSDictionary *__strong &body,Window &window){
    if(!method(methodName)||![arguments isKindOfClass:NSArray.class]||arguments.count!=1||!validIdentity(owner))return false;
    body=arguments[0];const bool effect=[methodName isEqual:effectMethod()];
    if(!fields(body,effect?@[@"contract",@"owner",@"requestDeadline",@"operation",@"value",@"geometry"]:@[@"contract",@"owner",@"requestDeadline"])||
        body.count!=(effect?6:3)||![body[@"contract"] isEqual:contract()]||!validIdentity(body[@"owner"])||![body[@"owner"] isEqual:owner])return false;
    bool present=false;
    return TLinkHelperReadSenderDeadline(body,present,window.issued,window.expires)&&present&&window.valid();
}
inline bool geometry(id value,double &width,double &height,uint64_t &generation){
    double g=0;
    if(!fields(value,@[@"width",@"height",@"space",@"generation"])||[value count]!=4||![value[@"space"] isEqual:@"touch-pixels"]||
        !number(value[@"width"],width)||!number(value[@"height"],height)||!Coordinate::validTouchPixels({width,height})||
        !exactWhole(value[@"width"],width)||!exactWhole(value[@"height"],height)||
        !number(value[@"generation"],g)||g<1||g>double(MaxTime)||!exactWhole(value[@"generation"],g))return false;
    generation=uint64_t(g);return true;
}
inline NSDictionary *pointValue(const Point &p){return @{@"x":@(p.x),@"y":@(p.y),@"space":@"touch-pixels"};}
inline id value(Operation operation,const Plan &plan){
    NSMutableArray *commands=[NSMutableArray arrayWithCapacity:plan.commands.size()];
    for(const auto &command:plan.commands){
        NSMutableDictionary *entry=[@{@"durationMs":@(command.durationMs)} mutableCopy];
        if(command.operation==Operation::TouchTap||command.operation==Operation::TouchLongPress){
            [entry addEntriesFromDictionary:pointValue(command.points[0])];entry[@"type"]=command.operation==Operation::TouchTap?@"tap":@"longPress";
        }else if(command.operation==Operation::TouchSwipe){entry[@"type"]=@"swipe";entry[@"from"]=pointValue(command.points[0]);entry[@"to"]=pointValue(command.points[1]);}
        else {entry[@"type"]=@"gesture";entry[@"finger"]=@(command.finger);NSMutableArray *points=[NSMutableArray array];
            for(const auto &p:command.points)[points addObject:pointValue(p)];entry[@"points"]=points;}
        [commands addObject:entry];
    }
    return operation==Operation::TouchBatch?(id)commands:commands.firstObject;
}
inline Code decodeWire(Operation operation,id value,std::vector<Command> &out){
    std::vector<Command> commands;
    const Code code=decode(operation,value,commands);if(code!=Code::OK)return code;
    // Only fully converted driver-space points belong on this transport.
    // The owner process never interprets arbitrary script coordinate spaces.
    for(const auto &command:commands)for(const auto &point:command.points)
        if(point.space!=Coordinate::Space::TouchPixels)return Code::InvalidArgument;
    out=std::move(commands);return Code::OK;
}
inline size_t frameBudget(const Plan &plan,size_t count){
    size_t frames=0;for(size_t i=0;i<count;++i){const auto &c=plan.commands[i];
        frames+=c.operation==Operation::TouchSwipe?2+std::max<uint32_t>(2,std::min<uint32_t>(120,c.durationMs/16)):
            c.operation==Operation::TouchGesture?c.points.size()+1:2;
    }return frames;
}
inline bool result(id object,const Plan &plan,Result &out){
    const size_t commandCount=plan.commands.size();
    if(![object isKindOfClass:NSDictionary.class])return false;
    bool ok=false,retry=false;if(!boolean(object[@"ok"],ok)||![object[@"code"] isKindOfClass:NSString.class])return false;
    Code code;if(!readCode(object[@"code"],code)||ok!=(code==Code::OK))return false;
    if(!fields(object,ok?@[@"ok",@"code",@"value"]:@[@"ok",@"code",@"error",@"retryable",@"progress"])||
        [object count]!=(ok?3:5)||(!ok&&(![object[@"error"] isKindOfClass:NSString.class]||!boolean(object[@"retryable"],retry)||retry)))return false;
    id progress=object[ok?@"value":@"progress"];
    if(!fields(progress,@[@"completedCommands",@"injectedFrames",@"effect",@"cleanupComplete",@"physicalCompletionVerified"])||[progress count]!=5)return false;
    uint32_t completed=0,frames=0;bool cleaned=false,physical=false;
    if(!integer(progress[@"completedCommands"],0,uint32_t(commandCount),completed)||!integer(progress[@"injectedFrames"],0,131328,frames)||
        !boolean(progress[@"cleanupComplete"],cleaned)||!boolean(progress[@"physicalCompletionVerified"],physical)||physical||
        frames<frameBudget(plan,completed)||frames>frameBudget(plan,commandCount))return false;
    NSString *effect=progress[@"effect"];
    const bool started=[effect isEqual:ok?@"injected":@"partial_or_uncertain"];
    if(!started&&(![effect isEqual:@"none"]||frames||completed||!cleaned))return false;
    if(ok&&(!started||!cleaned||completed!=commandCount||frames!=frameBudget(plan,commandCount)))return false;
    out.code=code;out.completed=completed;out.frames=frames;out.started=started;out.cleanupComplete=cleaned;return true;
}
// Called only after the existing status identity check and replay reservation.
inline NSDictionary *serve(NSString *methodName,NSArray *arguments,NSDictionary *owner,const std::function<Code()> &stop){
    NSDictionary *body=nil;Window window;
    if(!readRequest(methodName,arguments,owner,body,window))return reply(failure(Code::OwnerMismatch));
    const uint64_t now=TLinkHelperIO::nowMs();if(!window.live(now))return reply(failure(Code::Timeout));
    Code stopped=stop?stop():Code::Cancelled;if(stopped!=Code::OK)return reply(failure(stopped));
    auto driver=nativeDriver("rootfull","native",[stop,window]{
        const Code code=stop?stop():Code::Cancelled;if(code!=Code::OK)return code;
        return TLinkHelperIO::nowMs()>=window.executionEnd()?Code::Timeout:Code::OK;
    });
    Code available=Code::Unsupported;double width=0,height=0;uint64_t generation=0;
    if(driver){
        SafeDriver safe(*driver);available=safe.availability();
        if(available==Code::OK&&(!safe.geometry(width,height)||!Coordinate::validTouchPixels({width,height})||
            !(generation=safe.geometryGeneration())||generation>MaxTime)){
            available=safe.availability();if(available==Code::OK)available=Code::BackendUnavailable;
        }
        if(available==Code::OK)available=safe.availability();
    }
    if([methodName isEqual:snapshotMethod()]){
        if((stopped=stop?stop():Code::Cancelled)!=Code::OK)return reply(failure(stopped));
        if(!window.live(TLinkHelperIO::nowMs()))return reply(failure(Code::Timeout));
        return @{@"ok":@YES,@"code":@"ok",@"value":@{
        @"contract":contract(),@"owner":owner,@"status":[NSString stringWithUTF8String:name(available)],
        @"geometry":@{@"width":@(width),@"height":@(height),@"space":@"touch-pixels",@"generation":@(generation)}}};
    }
    uint32_t op=0;if(!integer(body[@"operation"],0,65535,op)||!Touch::operation(Operation(op)))return reply(failure(Code::InvalidArgument));
    std::vector<Command> commands;Code code=decodeWire(Operation(op),body[@"value"],commands);if(code!=Code::OK)return reply(failure(code));
    if(available!=Code::OK)return reply(failure(available));
    double expectedW=0,expectedH=0;uint64_t expectedGeneration=0;
    if(!geometry(body[@"geometry"],expectedW,expectedH,expectedGeneration))return reply(failure(Code::InvalidArgument));
    if(expectedW!=width||expectedH!=height||expectedGeneration!=generation)return reply(failure(Code::ContextChanged));
    Plan plan;code=prepare(commands,width,height,plan);if(code!=Code::OK)return reply(failure(code));
    if(!window.admits(TLinkHelperIO::nowMs(),plan.durationMs))return reply(failure(Code::Timeout));
    // Execute exactly the plan validated against the sender geometry. Reading
    // new geometry in invoke() here would invalidate that admission on rotation.
    SafeDriver safe(*driver);code=safe.beginOperation(Operation(op));if(code!=Code::OK)return reply(failure(code));
    struct OperationScope {SafeDriver &driver;~OperationScope(){try{driver.endOperation();}catch(...){}}} scope{safe};
    return reply(execute(plan,safe.owner(),safe));
}
using Send=std::function<NSDictionary *(NSString *,NSDictionary *)>;
class RemoteDriver : public Driver {
    NSDictionary *owner_;
    Send send_;
    std::function<Code()> stop_;
    const Owner proxy_=newNativeOwner();
    std::atomic<bool> closed_{false};
    Code status_=Code::Unsupported;
    double width_=0,height_=0;uint64_t generation_=0;
public:
    RemoteDriver(NSDictionary *owner,NSDictionary *snapshot,Send send,std::function<Code()> stop):owner_([owner copy]),send_(std::move(send)),stop_(std::move(stop)){
        bool ok=false;
        if(!validIdentity(owner_)||!fields(snapshot,@[@"ok",@"code",@"value"])||snapshot.count!=3||!boolean(snapshot[@"ok"],ok)||!ok||![snapshot[@"code"] isEqual:@"ok"])return;
        id data=snapshot[@"value"];
        if(!fields(data,@[@"contract",@"owner",@"status",@"geometry"])||[data count]!=4||![data[@"contract"] isEqual:contract()]||![data[@"owner"] isEqual:owner_]||![data[@"status"] isKindOfClass:NSString.class])return;
        Code status;if(!readCode(data[@"status"],status))return;
        if(status==Code::OK&&!RPC::geometry(data[@"geometry"],width_,height_,generation_))return;
        status_=status;
    }
    Code availability()override{
        if(closed_.load(std::memory_order_acquire))return Code::Cancelled;
        const Code code=stop_?stop_():Code::Cancelled;return code==Code::OK?status_:code;
    }
    Owner owner()override{return proxy_;}
    bool geometry(double &w,double &h)override{w=width_;h=height_;return availability()==Code::OK;}
    uint64_t geometryGeneration()override{return generation_;}
    bool remoteOperations()override{return true;}
    Result invokeRemote(Operation operation,const Plan &plan)override{
        Code code=availability();if(code!=Code::OK)return failure(code);
        const uint64_t now=TLinkHelperIO::nowMs();Window window{now,TLinkSaturatedTimeAdd(now,WindowMs)};
        if(!window.admits(now,plan.durationMs))return failure(Code::Timeout);
        bool sent=false;
        @try{try{
            NSMutableDictionary *body=[request(owner_,window) mutableCopy];body[@"operation"]=@(static_cast<unsigned>(operation));body[@"value"]=RPC::value(operation,plan);
            body[@"geometry"]=@{@"width":@(plan.width),@"height":@(plan.height),@"space":@"touch-pixels",@"generation":@(generation_)};
            if(!send_)return failure(Code::BackendUnavailable);
            sent=true;NSDictionary *response=send_(effectMethod(),body);Result parsed;
            return RPC::result(response,plan,parsed)?parsed:failure(Code::OutcomeUncertain,true);
        }catch(...){return failure(sent?Code::OutcomeUncertain:Code::BackendUnavailable,sent);}}
        @catch(__unused NSException *exception){return failure(sent?Code::OutcomeUncertain:Code::BackendUnavailable,sent);}
    }
    void close()override{closed_.store(true,std::memory_order_release);}
    Code check(const Owner &,double,double)override{return Code::Unsupported;}
    Code acquire(const Owner &,uint32_t,uint64_t &lease)override{lease=0;return Code::Unsupported;}
    Delivery emit(const Owner &,uint64_t,Phase,unsigned,const Point &,bool)override{return Delivery::Rejected;}
    Code waitUntil(const Owner &,uint64_t,uint64_t)override{return Code::Unsupported;}
    bool release(const Owner &,uint64_t)override{return false;}
    uint64_t now()override{return TLinkHelperIO::nowMs()*1000000;}
};
}}}
