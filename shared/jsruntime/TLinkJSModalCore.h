#pragma once
#include "TLinkJSFeedbackCore.h"
#include <array>
#include <vector>

namespace TLinkJSSDK { namespace Modal {
using Code=Touch::Code;
using Platform=Feedback::Platform;
using Owner=Feedback::Owner;
using Stop=Feedback::Stop;
using Clock=Feedback::Clock;
constexpr size_t MaxChoiceScalars=32,MaxChoiceBytes=128,MaxChoices=2;
// P5b3: physical service supports at most three ordinary buttons. A separate
// explicit Cancel is mandatory; a third choice is refused before any effect.
constexpr uint32_t PresentationContractVersion=2;
constexpr uint32_t MinTimeoutMs=1000,MaxTimeoutMs=30000,DefaultTimeoutMs=10000,MaxAttempts=Feedback::MaxAttempts;
enum class Kind {Alert,Dialog};
enum class Decision {None,Confirmed,Cancelled,Selected};
// CFUserNotification ordinary response flags are 0 (default), 1 (alternate),
// 2 (other), 3 (system cancellation/expiry). No text/checkbox/other flags are
// admitted. Only explicitly installed buttons count as operator decisions.
inline bool decodeServiceButton(Kind kind,size_t choices,uint64_t flags,Decision &decision,uint32_t &index){
    if(kind==Kind::Alert&&choices==0){
        if(flags==0){decision=Decision::Confirmed;index=0;return true;}
        if(flags==1){decision=Decision::Cancelled;index=0;return true;}
    }else if(kind==Kind::Dialog&&choices>=1&&choices<=MaxChoices){
        if(flags<choices){decision=Decision::Selected;index=static_cast<uint32_t>(flags);return true;}
        if(flags==choices){decision=Decision::Cancelled;index=0;return true;}
    }
    return false;
}
struct Plan {
    Kind kind=Kind::Alert;
    std::string text;
    std::vector<std::string> choices;
    uint32_t timeoutMs=DefaultTimeoutMs;
};
inline bool validKind(Kind kind){return kind==Kind::Alert||kind==Kind::Dialog;}
inline size_t index(Kind kind){return kind==Kind::Alert?0:1;}
inline bool validText(const std::string &text,size_t maxScalars=Feedback::MaxTextScalars,size_t maxBytes=Feedback::MaxTextBytes){
    if(text.size()>maxBytes||!Feedback::validText(text))return false;
    size_t scalars=0;
    for(size_t i=0;i<text.size();){
        const auto first=static_cast<unsigned char>(text[i++]);
        uint32_t cp=first;unsigned following=0;
        if(first>=0xf0){cp=first&7;following=3;}
        else if(first>=0xe0){cp=first&15;following=2;}
        else if(first>=0xc0){cp=first&31;following=1;}
        // Feedback::validText already proved canonical complete Unicode.
        while(following--){cp=(cp<<6)|(static_cast<unsigned char>(text[i++])&63);}
        if(++scalars>maxScalars||cp==0x061c||cp==0x200e||cp==0x200f||
            (cp>=0x202a&&cp<=0x202e)||(cp>=0x2066&&cp<=0x2069))return false;
    }
    return true;
}
inline bool valid(const Plan &plan){
    if(!validKind(plan.kind)||!Modal::validText(plan.text)||plan.timeoutMs<MinTimeoutMs||plan.timeoutMs>MaxTimeoutMs)return false;
    if(plan.kind==Kind::Alert)return plan.choices.empty();
    if(plan.choices.empty()||plan.choices.size()>MaxChoices)return false;
    for(size_t i=0;i<plan.choices.size();++i){
        if(!Modal::validText(plan.choices[i],MaxChoiceScalars,MaxChoiceBytes))return false;
        for(size_t j=0;j<i;++j){if(plan.choices[j]==plan.choices[i])return false;}
    }
    return true;
}
struct Response {
    Code code=Code::BackendUnavailable;
    bool accepted=false;
    Decision decision=Decision::None;
    uint32_t choiceIndex=0;
    // True only after the exact owned presentation is closed. It is neither
    // a rendered-pixel assertion nor permission to dismiss any other UI.
    bool closed=false;
};
inline bool validDecision(const Plan &plan,const Response &reply){
    if(reply.decision==Decision::Cancelled)return reply.choiceIndex==0;
    if(plan.kind==Kind::Alert)return reply.decision==Decision::Confirmed&&reply.choiceIndex==0;
    return reply.decision==Decision::Selected&&reply.choiceIndex<plan.choices.size();
}
struct Endpoint {
    Platform platform=Platform::None;
    Stop support,authorize;
    std::function<Response(const Owner &,const Plan &,const Stop &)> present;
};
using EndpointPtr=std::shared_ptr<const Endpoint>;
inline std::mutex &endpointMutex(){static std::mutex mutex;return mutex;}
inline std::array<EndpointPtr,2> &endpointSlots(){static std::array<EndpointPtr,2> slots;return slots;}
inline void installEndpoint(Kind kind,Endpoint endpoint){
    if(!validKind(kind))return;
    auto value=std::make_shared<const Endpoint>(std::move(endpoint));
    std::lock_guard<std::mutex> lock(endpointMutex());endpointSlots()[index(kind)]=std::move(value);
}
inline EndpointPtr endpointSnapshot(Kind kind){
    if(!validKind(kind))return {};
    std::lock_guard<std::mutex> lock(endpointMutex());return endpointSlots()[index(kind)];
}
inline EndpointPtr nativeEndpoint(Kind kind,const std::string &platform,const std::string &execution){
    // Only Root's in-process UI owner is admitted in P5b. Do not accidentally
    // admit a helper or a TrollStore legacy unauthenticated service endpoint.
    if(platform!="rootfull"||execution!="native")return {};
    auto value=endpointSnapshot(kind);
    return value&&value->platform==Platform::Rootfull?value:EndpointPtr{};
}
inline Code endpointAvailability(Kind kind,const EndpointPtr &endpoint){
    if(!validKind(kind)||!endpoint||!endpoint->support||!endpoint->authorize||!endpoint->present)return Code::Unsupported;
    try{
        if(endpointSnapshot(kind)!=endpoint)return Code::ContextChanged;
        Code code=endpoint->support();
        if(code==Code::OK)code=endpoint->authorize();
        return endpointSnapshot(kind)==endpoint?code:Code::ContextChanged;
    }catch(...){return Code::BackendUnavailable;}
}
inline Code availability(Kind kind,const std::string &platform,const std::string &execution){
    return endpointAvailability(kind,nativeEndpoint(kind,platform,execution));
}
class Admission {
    Kind kind_;
    EndpointPtr endpoint_;
    std::shared_ptr<std::atomic<bool>> closed_;
    Stop caller_;Clock clock_;
    const uint64_t start_,deadline_;
    std::atomic<Code> latched_{Code::OK};
    Code current(){
        if(closed_->load(std::memory_order_acquire))return Code::Cancelled;
        const Code code=caller_();if(code!=Code::OK)return code;
        const uint64_t now=clock_();
        if(now<start_)return Code::BackendUnavailable;
        return now>=deadline_?Code::Timeout:Code::OK;
    }
public:
    Admission(Kind kind,EndpointPtr endpoint,std::shared_ptr<std::atomic<bool>> closed,
        Stop caller,Clock clock,uint64_t start,uint32_t timeout):
        kind_(kind),endpoint_(std::move(endpoint)),closed_(std::move(closed)),caller_(std::move(caller)),clock_(std::move(clock)),
        start_(start),deadline_(start+timeout){}
    Code check(){
        Code prior=latched_.load(std::memory_order_acquire);if(prior!=Code::OK)return prior;
        Code code=Code::BackendUnavailable;
        try{
            code=current();if(code==Code::OK)code=endpointAvailability(kind_,endpoint_);
            if(code==Code::OK)code=current();
        }catch(...){code=Code::BackendUnavailable;}
        if(code!=Code::OK){Code expected=Code::OK;latched_.compare_exchange_strong(expected,code,std::memory_order_acq_rel);}
        return latched_.load(std::memory_order_acquire);
    }
};
class Provider {
    std::array<EndpointPtr,2> endpoints_;
    std::string run_;
    std::shared_ptr<std::atomic<bool>> closed_=std::make_shared<std::atomic<bool>>(false);
    std::mutex mutex_;
    uint32_t attempts_=0;
public:
    Provider(EndpointPtr alert,EndpointPtr dialog,std::string run):
        endpoints_{{std::move(alert),std::move(dialog)}},run_(std::move(run)){}
    ~Provider(){close();}
    void close(){closed_->store(true,std::memory_order_release);}
    bool ownerValid()const{return Feedback::validRun(run_);}
    Code availability(Kind kind)const{
        if(closed_->load(std::memory_order_acquire))return Code::Cancelled;
        return validKind(kind)?endpointAvailability(kind,endpoints_[index(kind)]):Code::InvalidArgument;
    }
    Response invoke(const Plan &plan,const Stop &caller,const Clock &clock=Feedback::nowMs){
        if(!Modal::valid(plan))return {Code::InvalidArgument};
        if(!caller)return {Code::Cancelled};
        if(!clock)return {Code::BackendUnavailable};
        if(!ownerValid())return {Code::OwnerMismatch};
        std::unique_lock<std::mutex> lock(mutex_,std::try_to_lock);if(!lock)return {Code::Busy};
        if(closed_->load(std::memory_order_acquire))return {Code::Cancelled};
        if(attempts_>=MaxAttempts)return {Code::OutputLimit};
        try{
            const auto endpoint=endpoints_[index(plan.kind)];
            const Code initial=caller();if(initial!=Code::OK)return {initial};
            const uint64_t start=clock();if(start>UINT64_MAX-plan.timeoutMs)return {Code::BackendUnavailable};
            auto admission=std::make_shared<Admission>(plan.kind,endpoint,closed_,caller,clock,start,plan.timeoutMs);
            const Stop check=[admission]{return admission->check();};
            const Code ready=check();if(ready!=Code::OK)return {ready};
            const Owner owner{run_,++attempts_};
            Response reply;
            try{reply=endpoint->present(owner,plan,check);}
            catch(...){return {Code::OutcomeUncertain,true};}
            const Code after=check();
            if(reply.code==Code::OK){
                if(reply.accepted&&reply.closed&&after==Code::OK&&validDecision(plan,reply))return reply;
                return {Code::OutcomeUncertain,true};
            }
            if(reply.code==Code::OutcomeUncertain)return {Code::OutcomeUncertain,true};
            if(reply.decision!=Decision::None||reply.choiceIndex!=0)return {Code::OutcomeUncertain,true};
            if(reply.accepted){
                if(!reply.closed)return {Code::OutcomeUncertain,true};
                // Confirmed cleanup permits truthful timeout/stop error. A
                // failed call does not expose a choice or imply no visible UI.
                return {after==Code::OK?reply.code:after,true,Decision::None,0,true};
            }
            if(reply.closed)return {Code::OutcomeUncertain,true};
            return {after==Code::OK?reply.code:after};
        }catch(...){return {Code::BackendUnavailable};}
    }
};
using ProviderPtr=std::shared_ptr<Provider>;
inline ProviderPtr nativeProvider(const std::string &platform,const std::string &execution,const std::string &run){
    auto alert=nativeEndpoint(Kind::Alert,platform,execution),dialog=nativeEndpoint(Kind::Dialog,platform,execution);
    return alert||dialog?std::make_shared<Provider>(std::move(alert),std::move(dialog),run):ProviderPtr{};
}
}}
