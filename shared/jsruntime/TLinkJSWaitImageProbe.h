#pragma once
#include "TLinkJSFrameCore.h"

namespace TLinkJSSDK { namespace Frame {
struct ImageProbeResult {Code code=Code::BackendUnavailable;bool matched=false;};
struct ImageProbeDeadline {Code code=Code::BackendUnavailable;uint64_t ceilingNs=0;};
// Exact absolute steady-clock epoch (JS milliseconds, native nanoseconds).
// Zero is the one-probe sentinel; individual native stage ceilings still apply.
inline ImageProbeDeadline imageProbeDeadline(uint64_t deadlineMs,uint64_t nowNs){
    const uint64_t limit=uint64_t(INT64_MAX);
    if(nowNs>=limit)return {Code::BackendUnavailable,0};
    uint64_t ceiling=nowNs+std::min(uint64_t(8000000000ULL),limit-nowNs);
    if(deadlineMs){
        if(deadlineMs>limit/1000000)return {Code::InvalidArgument,0};
        const uint64_t absolute=deadlineMs*1000000;
        if(absolute<=nowNs)return {Code::Timeout,0};
        if(absolute-nowNs>uint64_t(MaxWaitDurationMs)*1000000)return {Code::InvalidArgument,0};
        ceiling=std::min(ceiling,absolute);
    }
    return {Code::OK,ceiling};
}
// Shared, private single observation. Stage callbacks install the existing
// capture/match child budgets; no public token, pixel or coordinate is returned.
// Exact frame retirement is attempted before every normal/error/exceptional exit.
// A failed close cannot publish success; terminal cleanup retains its lease.
template<class Capture,class Match>
inline ImageProbeResult probeImage(Run &run,const Image::Lease &image,const ImagePlan &plan,const Stop &stop,
    Capture capture,Match match){
    try{
        Code code=run.admitImageProbe(image,plan,stop);if(code!=Code::OK)return {code,false};
        const auto frame=capture();
        if(frame.code!=Code::OK)return {frame.code,false}; // Run::capture retires failed publications.
        if(!frame.token)return {Code::BackendUnavailable,false};
        struct Guard{
            Run &run;uint64_t token;bool attempted=false;
            ~Guard(){if(!attempted)run.close(token);}
            CloseResult close(){attempted=true;return run.close(token);}
        } guard{run,frame.token,false};
        code=run.admitImageProbe(image,plan,stop);
        ImageResult observed;
        if(code==Code::OK)observed=match(frame.token);
        else observed.code=code;
        const auto cleanup=guard.close();
        // Do not mask the original capture/match error with cleanup failure.
        // On failed close the run retains its native lease for terminal cleanup.
        if(observed.code!=Code::OK)return {observed.code,false};
        if(cleanup.code!=Code::OK)return {cleanup.code,false};
        code=run.admitImageProbe(image,plan,stop);
        return code==Code::OK?ImageProbeResult{Code::OK,observed.value.matched}:ImageProbeResult{code,false};
    }catch(...){return {Code::BackendUnavailable,false};}
}
}}
