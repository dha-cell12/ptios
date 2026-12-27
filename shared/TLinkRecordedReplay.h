#pragma once
#include "TLinkTouchInputBroker.h"
#include <array>
#include <climits>
#include <cstring>

namespace TLinkRecordedReplay {
namespace Touch=TLinkJSSDK::Touch;
using Code=Touch::Code;
using Owner=Touch::Owner;
using Result=Touch::Result;
constexpr size_t MaxRawBytes=512*1024,MaxEvents=20000;
constexpr uint64_t MaxDurationUs=3600000000ULL,MaxDelayUs=INT_MAX;
struct Event {uint64_t delayUs=0;uint32_t splitDelays=0;TLinkTouchPoint touch{};};
struct Plan {
    std::vector<Event> events;
    uint32_t fingers=0;
    int width=0,height=0;
    uint64_t durationUs=0;
};
inline bool dimensions(int width,int height){return width>0&&height>0&&width<=9999&&height<=9999;}
inline bool digits(const uint8_t *bytes,size_t count,uint64_t limit,uint64_t &value){
    if(!count)return false;
    value=0;
    for(size_t i=0;i<count;++i){
        if(bytes[i]<'0'||bytes[i]>'9')return false;
        const uint64_t digit=uint64_t(bytes[i]-'0');
        if(digit>limit||value>(limit-digit)/10)return false;
        value=value*10+digit;
    }
    return true;
}
inline bool transition(const TLinkTouchPoint&point,uint32_t&active,uint32_t&used){
    if(!TLinkValidateTouchFrame(&point,1))return false;
    const uint32_t bit=uint32_t(1)<<point.index;
    if(point.type==1){if(active&bit)return false;active|=bit;}
    else {if(!(active&bit))return false;if(point.type==0)active&=~bit;}
    used|=bit;return true;
}
// Strict full-stream validation before constructing any input lease. The
// recorder emits one or more Task18 delays followed by one Task10 touch
// (wire count=1). Only the signed-int overflow encoder may split a delay.
inline Code parse(const uint8_t *bytes,size_t length,int width,int height,size_t eventCount,Plan &out){
    out=Plan{};
    if(!bytes||!length||!eventCount||!dimensions(width,height))return Code::InvalidArgument;
    if(length>MaxRawBytes||eventCount>MaxEvents)return Code::OutputLimit;
    Plan plan;plan.width=width;plan.height=height;
    plan.events.reserve(eventCount);
    uint32_t active=0,splits=0;uint64_t delay=0,previous=0;
    bool pending=false;
    for(size_t at=0;at<length;){
        const size_t start=at;
        while(at<length&&bytes[at]!='\n'){
            if(bytes[at]=='\0'||at-start>=32)return Code::InvalidArgument;
            ++at;
        }
        if(at==length)return Code::InvalidArgument; // A partial final line is never a frame.
        size_t n=at-start;++at;
        if(n&&bytes[start+n-1]=='\r')--n;
        const uint8_t *line=bytes+start;
        if(n>=3&&line[0]=='1'&&line[1]=='8'){
            uint64_t value=0;
            if((n>3&&line[2]=='0')||!digits(line+2,n-2,MaxDelayUs,value))return Code::InvalidArgument;
            if(pending){
                if(previous!=MaxDelayUs||splits==UINT32_MAX)return Code::InvalidArgument;
                ++splits;
            }
            if(value>MaxDurationUs-plan.durationUs||value>MaxDurationUs-delay)return Code::OutputLimit;
            delay+=value;plan.durationUs+=value;previous=value;pending=true;continue;
        }
        if(!pending||(splits&&previous==0)||n!=16||line[0]!='1'||line[1]!='0'||line[2]!='1'||plan.events.size()>=eventCount)return Code::InvalidArgument;
        uint64_t type=0,index=0,x=0,y=0;
        if(!digits(line+3,1,2,type)||!digits(line+4,2,kTLinkTouchMaxFingerCount-1,index)||
           !digits(line+6,5,uint64_t(width)*10,x)||!digits(line+11,5,uint64_t(height)*10,y))return Code::InvalidArgument;
        const TLinkTouchPoint point={static_cast<int>(type),static_cast<int>(index),static_cast<int>(x/10),static_cast<int>(y/10)};
        if(!transition(point,active,plan.fingers))return Code::InvalidArgument;
        plan.events.push_back({delay,splits,point});pending=false;delay=previous=0;splits=0;
    }
    if(pending||plan.events.size()!=eventCount||!plan.fingers)return Code::InvalidArgument;
    out=std::move(plan);return Code::OK;
}
inline Code validPlan(const Plan&plan){
    if(!dimensions(plan.width,plan.height)||plan.events.empty())return Code::InvalidArgument;
    if(plan.events.size()>MaxEvents||plan.durationUs>MaxDurationUs)return Code::OutputLimit;
    uint32_t active=0,used=0;uint64_t total=0;
    for(const auto&e:plan.events){
        const uint64_t prefix=uint64_t(e.splitDelays)*MaxDelayUs;
        if(prefix>e.delayUs||(e.splitDelays&&prefix==e.delayUs)||e.delayUs-prefix>MaxDelayUs||
           e.touch.x>plan.width||e.touch.y>plan.height||!transition(e.touch,active,used))return Code::InvalidArgument;
        if(e.delayUs>MaxDurationUs-total)return Code::OutputLimit;
        total+=e.delayUs;
    }
    return total==plan.durationUs&&used==plan.fingers?Code::OK:Code::InvalidArgument;
}
inline bool speedValid(double speed){return std::isfinite(speed)&&speed>0.0&&speed<=100.0;}
inline bool scaleOneDelay(uint64_t delay,double speed,uint64_t&out){
    out=0;
    if(!speedValid(speed)||delay>MaxDelayUs)return false;
    if(!delay)return true;
    const double scaled=double(delay)/speed;
    // Bound BEFORE llround (including subnormal speed / infinity), with
    // the half-microsecond boundary matching legacy rounding away from zero.
    if(!std::isfinite(scaled)||scaled>=double(MaxDurationUs)+0.5)return false;
    out=static_cast<uint64_t>(std::llround(scaled));return true;
}
inline uint64_t scaledDelayUs(const Event&e,double speed){
    // Match legacy TS llround(requestedUs/speed) per Task18. Consecutive
    // INT_MAX chunks are summed only after independent rounding.
    const uint64_t prefix=uint64_t(e.splitDelays)*MaxDelayUs;
    if(prefix>e.delayUs)return UINT64_MAX;
    uint64_t full=0,tail=0;
    if((e.splitDelays&&!scaleOneDelay(MaxDelayUs,speed,full))||
       !scaleOneDelay(e.delayUs-prefix,speed,tail))return UINT64_MAX;
    if(full&&uint64_t(e.splitDelays)>(MaxDurationUs-tail)/full)return UINT64_MAX;
    return uint64_t(e.splitDelays)*full+tail;
}
inline Code validateSpeed(const Plan&plan,double speed){
    const Code prepared=validPlan(plan);if(prepared!=Code::OK)return prepared;
    if(!speedValid(speed))return Code::InvalidArgument;
    uint64_t total=0;
    for(const auto&e:plan.events){
        const uint64_t scaled=scaledDelayUs(e,speed);
        if(scaled>MaxDurationUs-total)return Code::OutputLimit;
        total+=scaled;
    }
    return Code::OK;
}
struct Callbacks {
    // check runs outside the native input lock (owner/license/stop/geometry).
    // dispatchGate must not call the input broker or lock-dependent geometry.
    // It is rechecked by the actual native injector immediately before HID.
    std::function<Code()> check,dispatchGate;
    std::function<uint64_t()> nowNs;
    std::function<Code(uint64_t)> waitUntil;
    // Actual native typed, single-touch POCPerformTouchFrame callback. No
    // wire/task fallback. Cleanup bypasses ordinary revocation but uses the
    // same exact owner and lease; native broker check remains mandatory.
    std::function<bool(const TLinkTouchPoint&,bool cleanup)> emit;
};
inline Result execute(const Plan&plan,double speed,const Owner&owner,Touch::InputBroker&broker,const Callbacks&callbacks){
    Result result;
    result.code=validateSpeed(plan,speed);
    if(result.code!=Code::OK)return result;
    if(!callbacks.check||!callbacks.dispatchGate||!callbacks.nowNs||!callbacks.waitUntil||!callbacks.emit){
        result.code=Code::InvalidArgument;return result;
    }
    if(!owner.valid()){result.code=Code::OwnerMismatch;return result;}
    uint64_t lease=0,previousNow=0;bool clockObserved=false;
    std::array<bool,kTLinkTouchMaxFingerCount> active{};
    std::array<TLinkTouchPoint,kTLinkTouchMaxFingerCount> last{};
    auto check=[&](){
        const Code code=callbacks.check();if(code!=Code::OK)return code;
        return lease?broker.check(owner,lease):Code::OK;
    };
    auto send=[&](const TLinkTouchPoint&point,bool cleanup,Code&rejected){
        Touch::InputClaimScope claim(broker,owner,lease,cleanup?nullptr:&callbacks.dispatchGate,&rejected);
        return Touch::observeDispatch([&]{return callbacks.emit(point,cleanup);});
    };
    auto finish=[&]{
        if(!lease)return;
        for(size_t finger=0;finger<active.size();++finger){
            if(!active[finger])continue;
            active[finger]=false;
            auto point=last[finger];point.type=0;
            Code rejected=Code::BackendUnavailable;
            // Each owned accepted/possibly delivered finger gets at most
            // one cleanup UP. Rejected cleanup quarantines the broker.
            try{
                if(send(point,true,rejected)==Touch::Delivery::Accepted){++result.frames;continue;}
            }catch(...){}
            result.cleanupComplete=false;
        }
        try{if(!broker.release(owner,lease))result.cleanupComplete=false;}
        catch(...){result.cleanupComplete=false;}
        lease=0;
        if(!result.cleanupComplete)result.code=Code::OutcomeUncertain;
    };
    auto clock=[&](uint64_t&now){
        now=callbacks.nowNs();
        if(clockObserved&&now<previousNow)return false;
        clockObserved=true;previousNow=now;return true;
    };
    try{
        result.code=check();
        if(result.code!=Code::OK)return result;
        result.code=broker.acquireRecording(owner,plan.fingers,lease);
        if(result.code!=Code::OK||!lease){
            if(result.code==Code::OK)result.code=Code::BackendUnavailable;
            finish();return result;
        }
        for(const auto&e:plan.events){
            result.code=check();if(result.code!=Code::OK)break;
            uint64_t started=0;
            if(!clock(started)){result.code=Code::ContextChanged;break;}
            const uint64_t ns=scaledDelayUs(e,speed)*1000;
            if(UINT64_MAX-started<ns){result.code=Code::InvalidArgument;break;}
            if(ns){
                const uint64_t deadline=started+ns;
                result.code=callbacks.waitUntil(deadline);if(result.code!=Code::OK)break;
                uint64_t completed=0;
                if(!clock(completed)||completed<deadline){result.code=Code::ContextChanged;break;}
            }
            result.code=check();if(result.code!=Code::OK)break;
            const auto&point=e.touch;const size_t finger=static_cast<size_t>(point.index);
            Code rejected=Code::BackendUnavailable;Touch::Delivery delivery=Touch::Delivery::Uncertain;
            try{delivery=send(point,false,rejected);}
            catch(...){delivery=Touch::Delivery::Uncertain;}
            if(delivery==Touch::Delivery::Rejected){
                result.code=rejected==Code::OK?Code::BackendUnavailable:rejected;break;
            }
            // Mark even a possibly delivered DOWN/MOVE/UP until an accepted
            // UP proves the finger is no longer ours.
            result.started=true;last[finger]=point;
            active[finger]=delivery==Touch::Delivery::Uncertain||point.type!=0;
            if(delivery==Touch::Delivery::Uncertain){result.code=Code::OutcomeUncertain;break;}
            ++result.frames;++result.completed;
        }
        if(result.code==Code::OK)result.code=check();
    }catch(...){result.code=lease?Code::OutcomeUncertain:Code::BackendUnavailable;}
    finish();return result;
}
}
