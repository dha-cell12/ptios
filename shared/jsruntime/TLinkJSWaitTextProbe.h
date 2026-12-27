#pragma once
#include "TLinkJSWaitImageProbe.h" // Reuse the exact absolute steady-clock deadline conversion.

namespace TLinkJSSDK { namespace Frame {
constexpr size_t MaxWaitTextBytes=512;
enum class TextMatchMode {Contains,Equals};
enum class TextCaseMode {Exact,ASCIIInsensitive};
struct TextPlan {std::string expected;TextMatchMode mode=TextMatchMode::Contains;TextCaseMode casing=TextCaseMode::Exact;int minConfidence=-1;};
struct TextProbeResult {Code code=Code::BackendUnavailable;bool matched=false;};
inline bool validTextPlan(const TextPlan &plan){
    return !plan.expected.empty()&&validOCRString(plan.expected,MaxWaitTextBytes)&&
        (plan.mode==TextMatchMode::Contains||plan.mode==TextMatchMode::Equals)&&
        (plan.casing==TextCaseMode::Exact||plan.casing==TextCaseMode::ASCIIInsensitive)&&
        plan.minConfidence>=-1&&plan.minConfidence<=100;
}
inline uint8_t textByte(char value,TextCaseMode mode){
    const auto c=static_cast<uint8_t>(value);
    return mode==TextCaseMode::ASCIIInsensitive&&c>='A'&&c<='Z'?uint8_t(c+('a'-'A')):c;
}
// Strict UTF-8 is checked first. A UTF-8 substring cannot match across a scalar
// boundary because the needle starts with a valid lead byte. ASCII folding does
// not alter multibyte sequences. A linear KMP scan avoids regex/backtracking.
inline TextProbeResult matchOCRText(const OCRValue &value,const TextPlan &plan,const Stop &stop){
    if(!stop)return {Code::Cancelled,false};
    if(!validTextPlan(plan))return {Code::InvalidArgument,false};
    if(value.text.size()>MaxOCRTextBytes)return {Code::OutputLimit,false};
    if(!validOCRValue(value))return {Code::BackendUnavailable,false};
    Code code=stop();if(code!=Code::OK)return {code,false};
    if(plan.minConfidence>=0&&(value.confidence<0||value.confidence<plan.minConfidence))return {Code::OK,false};
    const auto &needle=plan.expected;const auto &haystack=value.text;
    if(needle.size()>haystack.size()||(plan.mode==TextMatchMode::Equals&&needle.size()!=haystack.size()))return {Code::OK,false};
    std::array<size_t,MaxWaitTextBytes> prefix{};
    const auto at=[&](size_t i){return textByte(needle[i],plan.casing);};
    for(size_t i=1,j=0;i<needle.size();++i){
        if((i&255)==0){code=stop();if(code!=Code::OK)return {code,false};}
        while(j&&at(i)!=at(j))j=prefix[j-1];
        if(at(i)==at(j))++j;
        prefix[i]=j;
    }
    for(size_t i=0,j=0;i<haystack.size();++i){
        if((i&255)==0){code=stop();if(code!=Code::OK)return {code,false};}
        const auto c=textByte(haystack[i],plan.casing);
        while(j&&c!=at(j))j=prefix[j-1];
        if(c==at(j))++j;
        if(j==needle.size()){
            code=stop();return code==Code::OK?TextProbeResult{Code::OK,true}:TextProbeResult{code,false};
        }
    }
    code=stop();return {code,false};
}
inline TextProbeResult observeOCRText(Run &run,uint64_t token,const OCRPlan &plan,const TextPlan &search,const Stop &stop,
    const Clock &clock=App::nowMs){
    const auto recognized=run.ocr(token,plan,stop,clock);if(recognized.code!=Code::OK)return {recognized.code,false};
    if(!TLinkNativeOutputAllowed(recognized.value.text.size()))return {Code::OutputLimit,false};
    const auto result=matchOCRText(recognized.value,search,stop);if(result.code!=Code::OK)return result;
    // Do the live-store join while the lease still exists, after the bounded match.
    const auto code=run.admitOCRPublication(token,stop,clock);
    return code==Code::OK?result:TextProbeResult{code,false};
}
// Every admitted observation creates at most one temporary frame. Failed capture
// publication is retired by Run::capture. Guard attempts exact release even when
// matching/unwinding throws; failed cleanup never yields a successful observation.
template<class Capture,class Observe>
inline TextProbeResult probeText(Run &run,const OCRPlan &plan,const TextPlan &search,const Stop &stop,Capture capture,Observe observe){
    try{
        if(!validTextPlan(search))return {Code::InvalidArgument,false};
        Code code=run.admitOCRProbe(plan,stop);if(code!=Code::OK)return {code,false};
        const auto frame=capture();if(frame.code!=Code::OK)return {frame.code,false};
        if(!frame.token)return {Code::BackendUnavailable,false};
        struct Guard{
            Run &run;uint64_t token;bool attempted=false;
            ~Guard(){if(!attempted)run.close(token);}
            CloseResult close(){attempted=true;return run.close(token);}
        } guard{run,frame.token,false};
        code=run.admitOCRProbe(plan,stop);
        const auto result=code==Code::OK?observe(frame.token):TextProbeResult{code,false};
        const auto cleanup=guard.close();
        if(result.code!=Code::OK)return result;
        if(cleanup.code!=Code::OK)return {cleanup.code,false};
        // After retirement only run/provider authority and the caller budget remain.
        code=run.admitOCRProbe(plan,stop);
        return code==Code::OK?result:TextProbeResult{code,false};
    }catch(...){return {Code::BackendUnavailable,false};}
}
}}
