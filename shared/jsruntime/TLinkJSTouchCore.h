#pragma once
#include "TLinkJSContract.h"
#include "TLinkJSCoordinate.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>
#include <memory>
#include <utility>

namespace TLinkJSSDK { namespace Touch {
constexpr size_t MaxCommands=256, MaxPointsPerGesture=512, MaxBatchPoints=8192;
struct Point {double x=0,y=0;Coordinate::Space space=Coordinate::Space::TouchPixels;};
using Pair=std::array<Point,2>;
struct Command {
    Operation operation=Operation::TouchTap;
    uint32_t durationMs=50;
    unsigned finger=0;
    std::vector<Point> points;
};
struct Plan {
    std::vector<Command> commands;
    uint32_t durationMs=0;
    uint32_t fingers=0;
    double width=0,height=0;
};
enum class Code {OK,InvalidArgument,Unsupported,PermissionDenied,LicenseRequired,Busy,Cancelled,Timeout,
    OwnerMismatch,ContextChanged,OutputLimit,BackendUnavailable,OutcomeUncertain,GeometryTransformUnsupported};
inline const char *name(Code code){
    switch(code){
        case Code::OK:return "ok";case Code::InvalidArgument:return "invalid_argument";
        case Code::Unsupported:return "unsupported";case Code::PermissionDenied:return "permission_denied";
        case Code::LicenseRequired:return "license_required";case Code::Busy:return "busy";
        case Code::Cancelled:return "cancelled";case Code::Timeout:return "timeout";
        case Code::OwnerMismatch:return "owner_mismatch";case Code::ContextChanged:return "context_changed";
        case Code::OutputLimit:return "output_limit";case Code::BackendUnavailable:return "backend_unavailable";
        case Code::OutcomeUncertain:return "outcome_uncertain";
        case Code::GeometryTransformUnsupported:return "geometry_transform_unsupported";
    }return "backend_unavailable";
}
inline bool operation(Operation value){return value==Operation::TouchTap || value==Operation::TouchLongPress ||
    value==Operation::TouchSwipe || value==Operation::TouchGesture || value==Operation::TouchBatch;}
inline Code prepare(const std::vector<Command> &commands,double width,double height,Plan &out){
    if(commands.empty()||commands.size()>MaxCommands||!std::isfinite(width)||!std::isfinite(height)||width<=0||height<=0)
        return Code::InvalidArgument;
    Plan plan;plan.width=width;plan.height=height;
    size_t points=0;
    for(const auto &cmd:commands){
        const bool tap=cmd.operation==Operation::TouchTap||cmd.operation==Operation::TouchLongPress;
        const bool swipe=cmd.operation==Operation::TouchSwipe,gesture=cmd.operation==Operation::TouchGesture;
        if((!tap&&!swipe&&!gesture)||cmd.durationMs<1||cmd.durationMs>MaxTouchDurationMs||cmd.finger>9||
           (!gesture&&cmd.finger!=0)||(tap&&cmd.points.size()!=1)||(swipe&&cmd.points.size()!=2)||
           (gesture&&(cmd.points.size()<2||cmd.points.size()>MaxPointsPerGesture)))return Code::InvalidArgument;
        if(cmd.points.size()>MaxBatchPoints-points)return Code::OutputLimit;
        points+=cmd.points.size();
        if(cmd.durationMs>MaxWaitDurationMs-plan.durationMs)return Code::InvalidArgument;
        plan.durationMs+=cmd.durationMs;plan.fingers|=uint32_t(1)<<cmd.finger;
        for(const auto &p:cmd.points){
            // Existing HID injectors take integer pixels. Reject unsupported
            // precision instead of silently rounding an input coordinate.
            if(p.space!=Coordinate::Space::TouchPixels||!std::isfinite(p.x)||!std::isfinite(p.y)||p.x<0||p.y<0||p.x>=width||p.y>=height||
                p.x>9999||p.y>9999||std::floor(p.x)!=p.x||std::floor(p.y)!=p.y)return Code::InvalidArgument;
        }
        plan.commands.push_back(cmd);
    }
    out=std::move(plan);return Code::OK;
}
// Convert every user point exactly once before preparing a driver-only plan.
// No effect or lease is acquired until the whole batch passes. Frame/physical/UI
// mapping cannot be established merely from the driver dimensions.
inline Code prepareCoordinates(const std::vector<Command> &commands,double width,double height,Plan &out){
    if(commands.empty()||commands.size()>MaxCommands)return Code::InvalidArgument;
    Coordinate::Geometry geometry;geometry.touchPixels={width,height};
    std::vector<Command> converted;converted.reserve(commands.size());size_t count=0;
    for(const auto &command:commands){
        if(command.points.size()>MaxBatchPoints-count)return Code::OutputLimit;
        count+=command.points.size();
        Command value=command;
        for(auto &point:value.points){
            Coordinate::Point target;
            const auto code=Coordinate::toTouch({point.x,point.y,point.space},geometry,target);
            if(code!=Coordinate::Code::OK)return code==Coordinate::Code::InvalidArgument?
                Code::InvalidArgument:Code::GeometryTransformUnsupported;
            point={target.x,target.y,Coordinate::Space::TouchPixels};
        }
        converted.push_back(std::move(value));
    }
    return prepare(converted,width,height,out);
}
struct Owner {uint64_t session=0,run=0,generation=0;bool valid()const{return session&&run&&generation;}};
inline bool same(const Owner &a,const Owner &b){return a.session==b.session&&a.run==b.run&&a.generation==b.generation;}
enum class Phase {Down,Move,Up};
enum class Delivery {Accepted,Rejected,Uncertain};
struct Result {
    Code code=Code::OK;
    size_t completed=0,frames=0;
    bool started=false,cleanupComplete=true;
};
// Local broker/executor only. A helper must proxy an entire operation/batch to
// its native owner; implementing emit() as one RPC per frame is not permitted.
class Driver {
public:
    virtual ~Driver()=default;
    virtual Code availability()=0; // Read-only admission snapshot; no effect probe.
    virtual Code beginOperation(Operation){return availability();}
    virtual void endOperation(){}
    virtual void close(){}
    virtual Code rejectedCode(){return Code::BackendUnavailable;}
    virtual bool remoteOperations(){return false;}
    virtual Result invokeRemote(Operation,const Plan &){Result result;result.code=Code::Unsupported;return result;}
    virtual Owner owner()=0;
    virtual bool geometry(double &width,double &height)=0;
    // Registration/config identity, not a verified physical orientation epoch.
    virtual uint64_t geometryGeneration(){return 0;}
    virtual Code check(const Owner &,double width,double height)=0;
    virtual Code acquire(const Owner &,uint32_t fingers,uint64_t &lease)=0;
    virtual Delivery emit(const Owner &,uint64_t lease,Phase,unsigned finger,const Point &,bool cleanup)=0;
    // Local native atomic pair frame only; helper/legacy drivers fail closed.
    virtual bool atomicPairs(){return false;}
    virtual Delivery emitPair(const Owner &,uint64_t,Phase,const Pair &,bool){return Delivery::Rejected;}
    virtual Code waitUntil(const Owner &,uint64_t lease,uint64_t absoluteNs)=0;
    virtual bool release(const Owner &,uint64_t lease)=0;
    virtual uint64_t now()=0;
};
using DriverPtr=std::shared_ptr<Driver>;
// Backend contract: acquire reserves only idle fingers against ALL native input
// producers and returns a nonzero opaque lease. emit/release validate that lease
// and owner generation, including cleanup after cancellation/revocation. These
// hooks are mandatory; a local SDK-only mutex is not an ownership broker.
// check/waitUntil enforce native authorization, cancellation and the caller's
// absolute deadline (never extended by the planned duration). acquire must not
// leave a reservation behind on failure/exception without publishing its lease.
// now returns monotonic nanoseconds; waitUntil is bounded/cancellable.
template<class Backend> Result execute(const Plan &input,const Owner &owner,Backend &backend){
    Result result;
    Plan plan;
    result.code=prepare(input.commands,input.width,input.height,plan);
    if(result.code!=Code::OK)return result;
    if(!owner.valid()){result.code=Code::OwnerMismatch;return result;}
    uint64_t lease=0;
    bool down=false;
    unsigned finger=0;
    Point last;
    auto closeDown=[&]{
        if(!down)return true;
        down=false; // At most one owned UP attempt, even if the callback throws.
        try{
            if(backend.emit(owner,lease,Phase::Up,finger,last,true)==Delivery::Accepted){++result.frames;return true;}
        }catch(...){}
        result.cleanupComplete=false;return false;
    };
    auto finish=[&]{
        if(!lease)return;
        // Never try a global UP or release-all; reject an old lease rather than
        // releasing a replacement owner's input.
        closeDown();
        try{if(!backend.release(owner,lease))result.cleanupComplete=false;}catch(...){result.cleanupComplete=false;}
        lease=0;
        if(!result.cleanupComplete)result.code=Code::OutcomeUncertain;
    };
    try{
        result.code=backend.check(owner,plan.width,plan.height);
        if(result.code!=Code::OK)return result;
        result.code=backend.acquire(owner,plan.fingers,lease);
        if(result.code!=Code::OK || !lease){
            if(result.code==Code::OK)result.code=Code::BackendUnavailable;
            // A failed admission is not allowed to publish a lease.
            if(lease)finish();
            return result;
        }
        for(const auto &cmd:plan.commands){
            result.code=backend.check(owner,plan.width,plan.height);
            if(result.code!=Code::OK)break;
            finger=cmd.finger;last=cmd.points.front();
            uint64_t started=backend.now();
            const uint64_t duration=uint64_t(cmd.durationMs)*1000000;
            if(UINT64_MAX-started<duration){result.code=Code::InvalidArgument;break;}
            // Mark DOWN before the call: a throwing/uncertain emitter might have
            // committed it. Cleanup remains guarded by this exact lease.
            down=true;result.started=true;
            const Delivery initial=backend.emit(owner,lease,Phase::Down,finger,last,false);
            if(initial!=Delivery::Accepted){
                if(initial==Delivery::Rejected){down=false;if(!result.frames)result.started=false;result.code=backend.rejectedCode();}
                else result.code=Code::OutcomeUncertain;
                break;
            }
            ++result.frames;
            const bool swipe=cmd.operation==Operation::TouchSwipe;
            const size_t intervals=swipe?size_t(std::max<uint32_t>(2,std::min<uint32_t>(120,cmd.durationMs/16))):
                (cmd.points.size()>1?cmd.points.size()-1:1);
            for(size_t n=1;n<=intervals;++n){
                const uint64_t offset=duration/intervals*n+(duration%intervals)*n/intervals;
                result.code=backend.waitUntil(owner,lease,started+offset);
                if(result.code!=Code::OK)break;
                result.code=backend.check(owner,plan.width,plan.height);
                if(result.code!=Code::OK)break;
                if(cmd.points.size()>1){
                    Point next;
                    if(swipe){
                        const double t=double(n)/double(intervals);
                        // Only generated interpolation points are rasterized.
                        next.x=std::round(cmd.points[0].x+(cmd.points[1].x-cmd.points[0].x)*t);
                        next.y=std::round(cmd.points[0].y+(cmd.points[1].y-cmd.points[0].y)*t);
                    }else next=cmd.points[n];
                    // Cleanup uses the last attempted point if dispatch throws.
                    last=next;
                    const Delivery moved=backend.emit(owner,lease,Phase::Move,finger,last,false);
                    if(moved!=Delivery::Accepted){result.code=moved==Delivery::Rejected?backend.rejectedCode():Code::OutcomeUncertain;break;}
                    ++result.frames;
                }
            }
            if(result.code!=Code::OK)break;
            if(!closeDown()){result.code=Code::OutcomeUncertain;break;}
            ++result.completed;
        }
    }catch(...){result.code=Code::OutcomeUncertain;}
    finish();return result;
}
}}
