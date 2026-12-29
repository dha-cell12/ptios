#pragma once
#include "TLinkJSTouchCore.h"
#include <algorithm>
#include <cstdint>
#include <vector>

namespace TLinkJSSDK { namespace Zoom {
using Touch::Code;
using Touch::Point;
using Touch::Pair;
using Touch::Result;
using Touch::Driver;
using Touch::DriverPtr;
using Touch::Owner;
using Touch::Phase;
using Touch::Delivery;

constexpr uint32_t MinDurationMs=50,MaxDurationMs=5000,DefaultDurationMs=400;
constexpr size_t MinFrames=2,MaxFrames=120;
struct Request {
    Pair from{},to{};
    uint32_t durationMs=DefaultDurationMs;
};
struct Prepared {
    std::vector<Pair> frames;
    double width=0,height=0;
    uint32_t durationMs=0;
};

namespace detail {
inline bool point(const Point &p,double width,double height){
    return p.space==Coordinate::Space::TouchPixels&&p.x<=9999&&p.y<=9999&&
        Coordinate::pointBounds({p.x,p.y,p.space},{width,height},true);
}
inline bool equal(const Point &a,const Point &b){return a.x==b.x&&a.y==b.y&&a.space==b.space;}
inline bool equal(const Pair &a,const Pair &b){return equal(a[0],b[0])&&equal(a[1],b[1]);}
inline int64_t x(const Point &p){return static_cast<int64_t>(p.x);}
inline int64_t y(const Point &p){return static_cast<int64_t>(p.y);}
struct Axis {int64_t x,y;};
inline Axis axis(const Pair &p){return {x(p[1])-x(p[0]),y(p[1])-y(p[0])};}
inline int64_t dot(Axis a,Axis b){return a.x*b.x+a.y*b.y;}
inline int64_t cross(Axis a,Axis b){return a.x*b.y-a.y*b.x;}
// Positive pixel coordinates and bounded intervals permit exact integer
// round-half-up without floating-point interpolation or cumulative rounding.
inline int64_t raster(int64_t a,int64_t b,int64_t step,int64_t intervals){
    return (a*(intervals-step)+b*step+intervals/2)/intervals;
}
inline Code generate(const Pair &from,const Pair &to,double width,double height,uint32_t durationMs,Prepared &out){
    if(durationMs<MinDurationMs||durationMs>MaxDurationMs||
        !Coordinate::validTouchPixels({width,height}))return Code::InvalidArgument;
    for(const auto &p:from)if(!point(p,width,height))return Code::InvalidArgument;
    for(const auto &p:to)if(!point(p,width,height))return Code::InvalidArgument;
    const int64_t sumX=x(from[0])+x(from[1]),sumY=y(from[0])+y(from[1]);
    if(sumX!=x(to[0])+x(to[1])||sumY!=y(to[0])+y(to[1]))return Code::InvalidArgument;
    const Axis first=axis(from),last=axis(to);
    if(dot(first,last)<=0||cross(first,last)!=0||
        (first.x==last.x&&first.y==last.y))return Code::InvalidArgument;
    Prepared plan;plan.width=width;plan.height=height;plan.durationMs=durationMs;
    const size_t count=std::max(MinFrames,std::min(MaxFrames,size_t(durationMs/16)+1));
    const int64_t intervals=static_cast<int64_t>(count-1);
    plan.frames.reserve(count);
    for(int64_t i=0;i<=intervals;++i){
        const int64_t fx=raster(x(from[0]),x(to[0]),i,intervals);
        const int64_t fy=raster(y(from[0]),y(to[0]),i,intervals);
        const Pair frame{{{double(fx),double(fy),Coordinate::Space::TouchPixels},
            {double(sumX-fx),double(sumY-fy),Coordinate::Space::TouchPixels}}};
        // A collision or crossing introduced by rasterization is invalid even
        // when the unrounded mathematical segment was otherwise well formed.
        if(!point(frame[0],width,height)||!point(frame[1],width,height)||
            dot(first,axis(frame))<=0)return Code::InvalidArgument;
        plan.frames.push_back(frame);
    }
    if(!equal(plan.frames.front(),from)||!equal(plan.frames.back(),to))return Code::InvalidArgument;
    out=std::move(plan);return Code::OK;
}
inline Code revalidate(const Prepared &input,Prepared &out){
    if(input.frames.size()<MinFrames||input.frames.size()>MaxFrames)return Code::InvalidArgument;
    Prepared canonical;
    const Code code=generate(input.frames.front(),input.frames.back(),input.width,input.height,input.durationMs,canonical);
    if(code!=Code::OK)return code;
    if(canonical.frames.size()!=input.frames.size())return Code::InvalidArgument;
    for(size_t i=0;i<canonical.frames.size();++i){
        if(!equal(canonical.frames[i],input.frames[i]))return Code::InvalidArgument;
    }
    out=std::move(canonical);return Code::OK;
}
inline Code rejected(Driver &backend){
    const Code code=backend.rejectedCode();
    return code==Code::OK?Code::BackendUnavailable:code;
}
}

inline Code prepare(const Request &request,double width,double height,Prepared &out){
    if(request.durationMs<MinDurationMs||request.durationMs>MaxDurationMs)return Code::InvalidArgument;
    const auto space=request.from[0].space;
    if(space!=Coordinate::Space::TouchPixels&&space!=Coordinate::Space::Normalized)
        return Coordinate::name(space)?Code::GeometryTransformUnsupported:Code::InvalidArgument;
    Coordinate::Geometry geometry;geometry.touchPixels={width,height};
    Pair from{},to{};
    for(size_t i=0;i<from.size();++i){
        if(request.from[i].space!=space||request.to[i].space!=space)return Code::InvalidArgument;
        Coordinate::Point a,b;
        const auto first=Coordinate::toTouch({request.from[i].x,request.from[i].y,space},geometry,a);
        if(first!=Coordinate::Code::OK)return first==Coordinate::Code::InvalidArgument?
            Code::InvalidArgument:Code::GeometryTransformUnsupported;
        const auto last=Coordinate::toTouch({request.to[i].x,request.to[i].y,space},geometry,b);
        if(last!=Coordinate::Code::OK)return last==Coordinate::Code::InvalidArgument?
            Code::InvalidArgument:Code::GeometryTransformUnsupported;
        from[i]={a.x,a.y,a.space};to[i]={b.x,b.y,b.space};
    }
    // Enforce unchanged center, collinear same-side axes and different
    // distances in the actual integer raster, not the continuous input.
    return detail::generate(from,to,width,height,request.durationMs,out);
}

inline Code availability(const DriverPtr &driver){
    if(!driver)return Code::Unsupported;
    try{
        if(driver->remoteOperations()||!driver->atomicPairs())return Code::Unsupported;
        if(!driver->owner().valid())return Code::OwnerMismatch;
        return driver->availability();
    }catch(...){return Code::BackendUnavailable;}
}

inline Result execute(const Prepared &input,const Owner &owner,Driver &backend){
    Result result;
    Prepared plan;
    try{result.code=detail::revalidate(input,plan);}
    catch(...){result.code=Code::BackendUnavailable;}
    if(result.code!=Code::OK)return result;
    if(!owner.valid()){result.code=Code::OwnerMismatch;return result;}
    uint64_t lease=0;
    bool down=false;
    Pair last{};
    const auto closeDown=[&]{
        if(!down)return true;
        down=false; // Exactly one owned UP attempt, including fault/uncertainty.
        try{
            if(backend.emitPair(owner,lease,Phase::Up,last,true)==Delivery::Accepted){
                ++result.frames;return true;
            }
        }catch(...){}
        result.cleanupComplete=false;return false;
    };
    const auto finish=[&]{
        if(!lease)return;
        closeDown();
        try{if(!backend.release(owner,lease))result.cleanupComplete=false;}
        catch(...){result.cleanupComplete=false;}
        lease=0;
        if(!result.cleanupComplete)result.code=Code::OutcomeUncertain;
    };
    try{
        if(backend.remoteOperations()||!backend.atomicPairs()){result.code=Code::Unsupported;return result;}
        if(!Touch::same(owner,backend.owner())){result.code=Code::OwnerMismatch;return result;}
        result.code=backend.check(owner,plan.width,plan.height);
        if(result.code!=Code::OK)return result;
        result.code=backend.acquire(owner,3u,lease); // One two-contact lease (fingers 0,1).
        if(result.code!=Code::OK||!lease){
            if(result.code==Code::OK)result.code=Code::BackendUnavailable;
            if(lease)finish();
            return result;
        }
        result.code=backend.check(owner,plan.width,plan.height);
        if(result.code==Code::OK){
            const uint64_t started=backend.now(),duration=uint64_t(plan.durationMs)*1000000;
            if(UINT64_MAX-started<duration)result.code=Code::InvalidArgument;
            else{
                last=plan.frames.front();
                // If dispatch throws or its acceptance is uncertain, a pair
                // may be down. Mark ownership before calling the injector.
                down=true;result.started=true;
                const Delivery first=backend.emitPair(owner,lease,Phase::Down,last,false);
                if(first==Delivery::Rejected){
                    down=false;result.started=false;result.code=detail::rejected(backend);
                }else if(first!=Delivery::Accepted)result.code=Code::OutcomeUncertain;
                else{
                    ++result.frames;
                    const size_t intervals=plan.frames.size()-1;
                    for(size_t i=1;i<=intervals;++i){
                        const uint64_t offset=duration/intervals*i+(duration%intervals)*i/intervals;
                        const uint64_t at=started+offset;
                        result.code=backend.waitUntil(owner,lease,at);
                        if(result.code!=Code::OK)break;
                        if(backend.now()<at){result.code=Code::BackendUnavailable;break;}
                        result.code=backend.check(owner,plan.width,plan.height);
                        if(result.code!=Code::OK)break;
                        last=plan.frames[i];
                        const Delivery delivered=backend.emitPair(owner,lease,Phase::Move,last,false);
                        if(delivered!=Delivery::Accepted){
                            result.code=delivered==Delivery::Rejected?detail::rejected(backend):Code::OutcomeUncertain;
                            break;
                        }
                        ++result.frames;
                    }
                    // Rejoin once after final dispatch before reporting success;
                    // an owned cleanup UP is still mandatory after revocation.
                    if(result.code==Code::OK)result.code=backend.check(owner,plan.width,plan.height);
                }
            }
        }
    }catch(...){result.code=result.started?Code::OutcomeUncertain:Code::BackendUnavailable;}
    finish();
    if(result.code==Code::OK&&result.started&&result.cleanupComplete){
        // Cleanup deliberately bypasses stop/revocation for the exact owned
        // contacts. Rejoin after both UP and lease retirement before success.
        try{result.code=backend.check(owner,plan.width,plan.height);}
        catch(...){result.code=Code::OutcomeUncertain;}
        if(result.code==Code::OK)result.completed=1;
    }
    return result;
}

}}
