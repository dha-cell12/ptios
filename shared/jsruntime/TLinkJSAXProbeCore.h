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
struct Result {Code code=Code::BackendUnavailable;Read read=Read::InvalidReply;};
using Context=std::function<Code(const std::string &,Identity &)>;
using Request=std::function<Read(const Identity &)>;
inline Result probe(const std::string &target,const App::Stop &stop,const Context &context,const Request &request){
    try{
        if(!supportedTarget(target))return {Code::InvalidArgument,Read::InvalidReply};
        if(!stop||!context||!request)return {};
        Code code=stop();if(code!=Code::OK)return {code,Read::InvalidReply};
        Identity before,after;
        code=context(target,before);if(code!=Code::OK)return {code,Read::InvalidReply};
        if(!before.valid())return {};
        code=stop();if(code!=Code::OK)return {code,Read::InvalidReply};
        const Read observed=request(before);
        code=stop();if(code!=Code::OK)return {code,Read::InvalidReply};
        code=context(target,after);if(code!=Code::OK)return {code,Read::InvalidReply};
        if(!equal(before,after))return {Code::ContextChanged,Read::InvalidReply};
        code=stop();if(code!=Code::OK)return {code,Read::InvalidReply};
        return {Code::OK,observed};
    }catch(...){return {};}
}
}}
