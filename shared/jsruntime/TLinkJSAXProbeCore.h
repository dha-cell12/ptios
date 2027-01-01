#pragma once
#include "TLinkJSAppCore.h"
#include <atomic>

namespace TLinkJSSDK { namespace AXProbe {
using App::Code;
struct Identity {
    int64_t pid=0,seconds=0,microseconds=-1;
    bool valid() const {return pid>0&&pid<=INT32_MAX&&seconds>0&&microseconds>=0&&microseconds<1000000;}
};
inline bool equal(const Identity &a,const Identity &b){
    return a.valid()&&b.valid()&&a.pid==b.pid&&a.seconds==b.seconds&&a.microseconds==b.microseconds;
}
// Qualification only: the two public stock apps designated for the lab.
// This does not authorize inspection of arbitrary applications or UI contents.
inline bool supportedTarget(const std::string &bundle){
    return bundle=="com.apple.calculator"||bundle=="com.apple.mobiletimer";
}
enum class Read {NotLoaded,MissingSymbols,Busy,LegacyPrepared,RootUnavailable,Rejected,InvalidReply,Observed};
inline const char *readName(Read value){
    switch(value){
        case Read::NotLoaded:return "framework_not_loaded";
        case Read::MissingSymbols:return "symbols_unavailable";
        case Read::Busy:return "ax_probe_busy";
        case Read::LegacyPrepared:return "legacy_client_prepared";
        case Read::RootUnavailable:return "root_unavailable";
        case Read::Rejected:return "request_rejected";
        case Read::InvalidReply:return "invalid_reply";
        case Read::Observed:return "root_elements_observed";
    }
    return "invalid_reply";
}
enum class Phase {Validation,BeforeContext,BeforeRead,RootRead,AfterRead,AfterContext,Publish};
inline const char *phaseName(Phase phase){
    switch(phase){
        case Phase::Validation:return "validation";
        case Phase::BeforeContext:return "before_context";
        case Phase::BeforeRead:return "before_read";
        case Phase::RootRead:return "root_read";
        case Phase::AfterRead:return "after_read";
        case Phase::AfterContext:return "after_context";
        case Phase::Publish:return "publish";
    }
    return "validation";
}
// Native App providers already check their own operation's authority at
// every original safe point. Re-running BOTH expensive discovery policies
// inside every nested provider stop is redundant and can exhaust its 500ms
// ceiling. Only these providers receive poll(); AX receives checkpoint().
// Each checkpoint revalidates BOTH policies, and every failure is latched.
class Guard {
    App::Stop stop_,authority_;
    Code latched_=Code::OK;
    Code call(const App::Stop &fn){
        if(latched_!=Code::OK)return latched_;
        if(!fn)return latched_=Code::BackendUnavailable;
        try{return latched_=fn();}catch(...){return latched_=Code::BackendUnavailable;}
    }
public:
    Guard(App::Stop stop,App::Stop authority):stop_(std::move(stop)),authority_(std::move(authority)){}
    Code poll(){return call(stop_);}
    Code checkpoint(){
        if(poll()!=Code::OK)return latched_;
        if(call(authority_)!=Code::OK)return latched_;
        return poll();
    }
};
struct Result {Code code=Code::BackendUnavailable;Read read=Read::InvalidReply;Phase phase=Phase::Validation;};
using Context=std::function<Code(const std::string &,Identity &,const App::Stop &)>;
using Request=std::function<Read(const Identity &,const App::Stop &)>;
inline Result probe(const std::string &target,Guard &guard,const Context &context,const Request &request){
    Phase phase=Phase::Validation;
    const auto fail=[&](Code code){return Result{code,Read::InvalidReply,phase};};
    try{
        if(!supportedTarget(target))return fail(Code::InvalidArgument);
        if(!context||!request)return fail(Code::BackendUnavailable);
        const App::Stop poll=[&]{return guard.poll();};
        const App::Stop checkpoint=[&]{return guard.checkpoint();};
        phase=Phase::BeforeContext;
        Code code=checkpoint();if(code!=Code::OK)return fail(code);
        Identity before,after;
        code=context(target,before,poll);if(code!=Code::OK)return fail(code);
        if(!before.valid())return fail(Code::BackendUnavailable);
        phase=Phase::BeforeRead;
        code=checkpoint();if(code!=Code::OK)return fail(code);
        phase=Phase::RootRead;
        const Read observed=request(before,checkpoint);
        // Preserve a denial first observed inside root IPC preparation even
        // if the corresponding backend state later appears healthy.
        code=poll();if(code!=Code::OK)return fail(code);
        phase=Phase::AfterRead;
        code=checkpoint();if(code!=Code::OK)return fail(code);
        phase=Phase::AfterContext;
        code=context(target,after,poll);if(code!=Code::OK)return fail(code);
        if(!equal(before,after))return fail(Code::ContextChanged);
        phase=Phase::Publish;
        code=checkpoint();if(code!=Code::OK)return fail(code);
        return {Code::OK,observed,phase};
    }catch(...){return fail(Code::BackendUnavailable);}
}
}}
