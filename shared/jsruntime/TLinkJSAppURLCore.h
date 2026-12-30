#pragma once
#include "TLinkJSAppCore.h"
#include <atomic>
#include <memory>
#include <mutex>
#include <string>

namespace TLinkJSSDK { namespace AppURL {
using App::Code;
using App::Platform;
using App::Stop;
using App::Clock;
constexpr uint32_t ObservationCeilingMs=500;
constexpr size_t MaxReferenceBytes=33,MaxReplyBytes=512;
struct Plan {std::string reference;};
inline bool referenceSyntax(const std::string &text){
    if(text.size()<2||text.size()>MaxReferenceBytes||text.back()!=':'||
        !TLinkAppQueries::alpha(static_cast<unsigned char>(text.front())))return false;
    for(size_t i=1;i+1<text.size();++i){
        const auto c=static_cast<unsigned char>(text[i]);
        if(!(TLinkAppQueries::alpha(c)||TLinkAppQueries::digit(c)||c=='+'||c=='.'||c=='-'))return false;
    }
    return true;
}
// The only strings that may ever reach the platform adapter are immutable
// standalone scheme constants. Never convert or propagate an input payload.
inline const char *canonical(const Plan &plan){
    for(const char *allowed:{"http:","https:","mailto:","tel:","sms:"}){
        if(plan.reference==allowed)return allowed;
    }
    return nullptr;
}
inline Code parse(const std::string &text,Plan &out){
    if(!referenceSyntax(text))return Code::InvalidArgument;
    Plan plan{text};
    if(!canonical(plan))return Code::Unsupported;
    out=std::move(plan);return Code::OK;
}
struct Owner {
    std::string runId;
    bool valid()const{
        if(runId.empty()||runId.size()>96)return false;
        for(unsigned char c:runId){
            if(!(TLinkAppQueries::alpha(c)||TLinkAppQueries::digit(c)||c=='.'||c=='_'||c=='-'))return false;
        }
        return true;
    }
};
// A successful false observation is unknown, never a negative capability or
// proof of launchability. Only a positive platform reply exposes true.
struct Result {Code code=Code::BackendUnavailable;bool observedPositive=false;};
struct Endpoint {
    Platform platform=Platform::None;
    Stop support,authorize;
    std::function<Result(const Owner &,const Plan &,const Stop &)> observe;
};
using EndpointPtr=std::shared_ptr<const Endpoint>;
inline std::mutex &endpointMutex(){static std::mutex value;return value;}
inline EndpointPtr &endpointSlot(){static EndpointPtr value;return value;}
inline void installEndpoint(Endpoint endpoint){
    auto value=std::make_shared<const Endpoint>(std::move(endpoint));
    std::lock_guard<std::mutex> lock(endpointMutex());endpointSlot()=std::move(value);
}
inline EndpointPtr endpointSnapshot(){
    std::lock_guard<std::mutex> lock(endpointMutex());return endpointSlot();
}
inline EndpointPtr nativeEndpoint(const std::string &platform,const std::string &execution){
    if(platform!="rootfull"||execution!="native")return {};
    const auto endpoint=endpointSnapshot();
    return endpoint&&endpoint->platform==Platform::Rootfull?endpoint:EndpointPtr{};
}
inline Code endpointAvailability(const EndpointPtr &endpoint){
    if(!endpoint||endpoint->platform!=Platform::Rootfull||!endpoint->support||!endpoint->authorize||!endpoint->observe)
        return Code::Unsupported;
    try{
        if(endpointSnapshot()!=endpoint)return Code::ContextChanged;
        Code code=endpoint->support();if(code==Code::OK)code=endpoint->authorize();
        return endpointSnapshot()==endpoint?code:Code::ContextChanged;
    }catch(...){return Code::BackendUnavailable;}
}
inline Code availability(const std::string &platform,const std::string &execution){
    return endpointAvailability(nativeEndpoint(platform,execution));
}
class Admission {
    EndpointPtr endpoint_;
    std::shared_ptr<std::atomic<bool>> closed_;
    Stop caller_;Clock clock_;
    const uint64_t start_,end_;
public:
    Admission(EndpointPtr endpoint,std::shared_ptr<std::atomic<bool>> closed,Stop caller,Clock clock,uint64_t start):
        endpoint_(std::move(endpoint)),closed_(std::move(closed)),caller_(std::move(caller)),clock_(std::move(clock)),
        start_(start),end_(start+ObservationCeilingMs){}
    Code current()const{
        try{
            if(closed_->load(std::memory_order_acquire))return Code::Cancelled;
            const Code code=caller_();if(code!=Code::OK)return code;
            const uint64_t now=clock_();if(now<start_)return Code::BackendUnavailable;
            if(now>=end_)return Code::Timeout;
            if(closed_->load(std::memory_order_acquire))return Code::Cancelled;
            return endpointSnapshot()==endpoint_?Code::OK:Code::ContextChanged;
        }catch(...){return Code::BackendUnavailable;}
    }
    Code check()const{
        Code code=current();if(code==Code::OK)code=endpointAvailability(endpoint_);
        return code==Code::OK?current():code;
    }
};
class Provider {
    EndpointPtr endpoint_;
    Owner owner_;
    std::shared_ptr<std::atomic<bool>> closed_=std::make_shared<std::atomic<bool>>(false);
    std::mutex mutex_;
public:
    Provider(EndpointPtr endpoint,const std::string &run):endpoint_(std::move(endpoint)),owner_{run}{}
    ~Provider(){close();}
    void close(){closed_->store(true,std::memory_order_release);}
    bool ownerValid()const{return owner_.valid();}
    Code availability()const{
        if(closed_->load(std::memory_order_acquire))return Code::Cancelled;
        if(!ownerValid())return Code::OwnerMismatch;
        const Code code=endpointAvailability(endpoint_);
        return closed_->load(std::memory_order_acquire)?Code::Cancelled:code;
    }
    // Final post-serialization check, on the original caller thread only.
    Code publication(const Stop &stop)const{
        if(!stop)return Code::Cancelled;
        try{
            Code code=stop();if(code!=Code::OK)return code;
            code=availability();if(code!=Code::OK)return code;
            code=stop();if(code!=Code::OK)return code;
            if(closed_->load(std::memory_order_acquire))return Code::Cancelled;
            return endpointSnapshot()==endpoint_?Code::OK:Code::ContextChanged;
        }catch(...){return Code::BackendUnavailable;}
    }
    Result invoke(const Plan &plan,const Stop &stop,const Clock &clock=App::nowMs){
        if(!referenceSyntax(plan.reference))return {Code::InvalidArgument,false};
        if(!canonical(plan))return {Code::Unsupported,false};
        if(!ownerValid())return {Code::OwnerMismatch,false};
        if(!stop)return {Code::Cancelled,false};
        if(!clock)return {Code::BackendUnavailable,false};
        std::unique_lock<std::mutex> lock(mutex_,std::try_to_lock);
        if(!lock)return {Code::Busy,false};
        try{
            const uint64_t start=clock();
            if(start>UINT64_MAX-ObservationCeilingMs)return {Code::BackendUnavailable,false};
            auto admission=std::make_shared<Admission>(endpoint_,closed_,stop,clock,start);
            Code code=admission->check();if(code!=Code::OK)return {code,false};
            // This callback checks the exact caller/owner/endpoint/deadline;
            // full policy discovery stays at the surrounding caller gates.
            const Stop current=[admission]{return admission->current();};
            const auto result=endpoint_->observe(owner_,plan,current);
            if(result.code!=Code::OK)return {result.code,false};
            code=admission->check();
            return code==Code::OK?result:Result{code,false};
        }catch(...){return {Code::BackendUnavailable,false};}
    }
};
using ProviderPtr=std::shared_ptr<Provider>;
inline ProviderPtr nativeProvider(const std::string &platform,const std::string &execution,const std::string &run){
    auto endpoint=nativeEndpoint(platform,execution);
    return endpoint?std::make_shared<Provider>(std::move(endpoint),run):ProviderPtr{};
}
inline Code availability(const ProviderPtr &provider){return provider?provider->availability():Code::Unsupported;}
}}
