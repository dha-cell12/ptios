#pragma once
#include "TLinkJSAppCore.h"
#include <limits>

namespace TLinkJSSDK { namespace App {
// app.wait's native private probe reuses one A2 observation/admission, never
// exposes the correlated process or foreground sample to the polling script.
enum class WaitAppMode {Running,Foreground};
struct WaitAppResult {Code code=Code::BackendUnavailable;bool matched=false;};
struct WaitAppProbeDeadline {Code code=Code::BackendUnavailable;uint64_t ceilingNs=0;};
constexpr size_t MaxWaitAppProbeReplyBytes=128;
// Both clocks use the native steady epoch. A zero absolute deadline is the
// one-probe sentinel; every actual probe still has the A2 500ms ceiling.
inline WaitAppProbeDeadline appWaitProbeDeadline(uint64_t deadlineMs,uint64_t nowNs){
    const uint64_t limit=uint64_t(INT64_MAX);
    if(nowNs>=limit)return {Code::BackendUnavailable,0};
    uint64_t ceiling=nowNs+std::min(uint64_t(500000000ULL),limit-nowNs);
    if(deadlineMs){
        if(deadlineMs>limit/1000000)return {Code::InvalidArgument,0};
        const uint64_t absolute=deadlineMs*1000000;
        if(absolute<=nowNs)return {Code::Timeout,0};
        if(absolute-nowNs>uint64_t(MaxWaitDurationMs)*1000000)return {Code::InvalidArgument,0};
        ceiling=std::min(ceiling,absolute);
    }
    return {Code::OK,ceiling};
}
inline bool validWaitAppMode(WaitAppMode mode){return mode==WaitAppMode::Running||mode==WaitAppMode::Foreground;}
inline Operation waitAppOperation(WaitAppMode mode){return mode==WaitAppMode::Foreground?Operation::AppFrontmost:Operation::AppState;}
inline WaitAppResult observeWaitAppUnderBinding(Provider &provider,const std::string &requested,WaitAppMode mode,
    const Stop &stop,const TLinkAppQueries::BindingAdmission &binding,const Clock &clock=nowMs){
    try{
        if(!validWaitAppMode(mode)||!TLinkAppQueries::bundle(requested))return {Code::InvalidArgument,false};
        if(!stop)return {Code::Cancelled,false};
        const Code entered=stop();if(entered!=Code::OK)return {entered,false};
        // Foreground never invokes the registration/PID scanning state provider.
        const Result observed=mode==WaitAppMode::Running?provider.stateUnderBinding(requested,stop,clock,binding):
            provider.frontmostUnderBinding(stop,clock,binding);
        if(observed.code!=Code::OK)return {observed.code,false};
        Code code=stop();if(code!=Code::OK)return {code,false};
        code=provider.observationAvailability(waitAppOperation(mode));if(code!=Code::OK)return {code,false};
        code=stop();if(code!=Code::OK)return {code,false};
        if(mode==WaitAppMode::Running){
            if(observed.state.bundleId!=requested)return {Code::ContextChanged,false};
            return {Code::OK,observed.state.runningObserved};
        }
        const auto &sample=observed.foreground.sample;
        return {Code::OK,sample.observed&&sample.bundleId==requested};
    }catch(...){return {Code::BackendUnavailable,false};}
}
}}
