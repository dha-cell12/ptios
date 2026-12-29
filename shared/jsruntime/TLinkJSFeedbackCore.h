#pragma once
#include "TLinkJSAppCore.h"
#include "TLinkJSTouchCore.h"
#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <utility>

namespace TLinkJSSDK { namespace Feedback {
using Code=Touch::Code;
using Platform=App::Platform;
using Stop=std::function<Code()>;
using Clock=std::function<uint64_t()>;
constexpr size_t MaxTextBytes=512,MaxTextScalars=128;
constexpr uint32_t MaxAttempts=8,MinDurationMs=250,MaxDurationMs=5000,DispatchCeilingMs=5000;
enum class Style {Message,Success,Warning,Error};
enum class Placement {Top,Bottom};
struct Plan {
    std::string text;
    Style style=Style::Message;
    Placement placement=Placement::Top;
    uint32_t durationMs=2000,fontSize=0;
};
inline bool validText(const std::string &text){
    if(text.empty()||text.size()>MaxTextBytes)return false;
    size_t scalars=0;
    for(size_t i=0;i<text.size();){
        const uint8_t first=static_cast<uint8_t>(text[i++]);
        uint32_t cp=0,min=0;unsigned following=0;
        if(first<=0x7f)cp=first;
        else if(first>=0xc2&&first<=0xdf){cp=first&0x1f;min=0x80;following=1;}
        else if(first>=0xe0&&first<=0xef){cp=first&0x0f;min=0x800;following=2;}
        else if(first>=0xf0&&first<=0xf4){cp=first&0x07;min=0x10000;following=3;}
        else return false;
        if(following>text.size()-i)return false;
        for(unsigned j=0;j<following;++j){
            const uint8_t c=static_cast<uint8_t>(text[i++]);if((c&0xc0)!=0x80)return false;
            cp=(cp<<6)|(c&0x3f);
        }
        if(cp<min||cp>0x10ffff||(cp>=0xd800&&cp<=0xdfff)||cp<0x20||(cp>=0x7f&&cp<=0x9f)||++scalars>MaxTextScalars)return false;
    }
    return true;
}
inline bool valid(const Plan &plan){
    const bool style=plan.style==Style::Message||plan.style==Style::Success||plan.style==Style::Warning||plan.style==Style::Error;
    const bool placement=plan.placement==Placement::Top||plan.placement==Placement::Bottom;
    return style&&placement&&validText(plan.text)&&plan.durationMs>=MinDurationMs&&plan.durationMs<=MaxDurationMs&&
        (plan.fontSize==0||(plan.fontSize>=12&&plan.fontSize<=32));
}
inline bool validRun(const std::string &run){
    if(run.empty()||run.size()>96)return false;
    for(unsigned char c:run)if(!((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='.'||c=='_'||c=='-'))return false;
    return true;
}
struct Owner {
    std::string runId;
    uint32_t sequence=0;
    bool valid()const{return validRun(runId)&&sequence>=1&&sequence<=MaxAttempts;}
};
// Accepted denotes an effect crossed (or may have crossed) the platform commit
// point. It is not proof of pixels displayed. All accepted failures are uncertain.
struct DispatchResult {Code code=Code::BackendUnavailable;bool accepted=false;};
struct Endpoint {
    Platform platform=Platform::None;
    Stop support,authorize;
    std::function<DispatchResult(const Owner &,const Plan &,const Stop &)> enqueue;
};
using EndpointPtr=std::shared_ptr<const Endpoint>;
inline std::mutex &endpointMutex(){static std::mutex mutex;return mutex;}
inline EndpointPtr &endpointSlot(){static EndpointPtr value;return value;}
inline void installEndpoint(Endpoint endpoint){
    auto value=std::make_shared<const Endpoint>(std::move(endpoint));
    std::lock_guard<std::mutex> guard(endpointMutex());endpointSlot()=std::move(value);
}
inline EndpointPtr endpointSnapshot(){std::lock_guard<std::mutex> guard(endpointMutex());return endpointSlot();}
inline EndpointPtr nativeEndpoint(const std::string &platform,const std::string &execution){
    if(execution!="native")return {};
    auto endpoint=endpointSnapshot();
    if(!endpoint||!((platform=="rootfull"&&endpoint->platform==Platform::Rootfull)||
        (platform=="trollstore"&&endpoint->platform==Platform::TrollStore)))return {};
    return endpoint;
}
inline Code endpointAvailability(const EndpointPtr &endpoint){
    if(!endpoint||!endpoint->support||!endpoint->authorize||!endpoint->enqueue)return Code::Unsupported;
    try{
        if(endpointSnapshot()!=endpoint)return Code::ContextChanged;
        Code code=endpoint->support();if(code==Code::OK)code=endpoint->authorize();
        return endpointSnapshot()==endpoint?code:Code::ContextChanged;
    }catch(...){return Code::BackendUnavailable;}
}
inline Code availability(const std::string &platform,const std::string &execution){return endpointAvailability(nativeEndpoint(platform,execution));}
inline uint64_t nowMs(){return App::nowMs();}

// Copyable stop closure owns all state and never captures stack references.
// An async native host may continue unwinding after a bounded caller returns.
class Admission {
    EndpointPtr endpoint_;
    std::shared_ptr<std::atomic<bool>> closed_;
    Stop caller_;Clock clock_;
    const uint64_t start_,deadline_;
    std::atomic<Code> latched_{Code::OK};
    Code retain(Code code){
        if(code!=Code::OK){Code old=Code::OK;latched_.compare_exchange_strong(old,code,std::memory_order_acq_rel);}
        return latched_.load(std::memory_order_acquire);
    }
    Code current(){
        if(closed_->load(std::memory_order_acquire))return Code::Cancelled;
        Code code=caller_();if(code!=Code::OK)return code;
        const uint64_t now=clock_();if(now<start_)return Code::BackendUnavailable;
        if(now>=deadline_)return Code::Timeout;
        return Code::OK;
    }
public:
    Admission(EndpointPtr endpoint,std::shared_ptr<std::atomic<bool>> closed,Stop caller,Clock clock,uint64_t start):
        endpoint_(std::move(endpoint)),closed_(std::move(closed)),caller_(std::move(caller)),clock_(std::move(clock)),
        start_(start),deadline_(start+DispatchCeilingMs){}
    Code check(){
        const Code latched=latched_.load(std::memory_order_acquire);if(latched!=Code::OK)return latched;
        try{
            Code code=current();if(code==Code::OK)code=endpointAvailability(endpoint_);
            if(code==Code::OK)code=current();
            return retain(code);
        }catch(...){return retain(Code::BackendUnavailable);}
    }
};
class Provider {
    EndpointPtr endpoint_;
    std::string run_;
    std::shared_ptr<std::atomic<bool>> closed_=std::make_shared<std::atomic<bool>>(false);
    std::mutex mutex_;
    uint32_t attempts_=0;
public:
    Provider(EndpointPtr endpoint,std::string run):endpoint_(std::move(endpoint)),run_(std::move(run)){}
    ~Provider(){close();}
    // Closing a run stops pending admission only. A successfully queued toast may
    // finish its bounded lifetime; never hide a different owner's legacy UI.
    void close(){closed_->store(true,std::memory_order_release);}
    bool ownerValid()const{return validRun(run_);}
    Code availability()const{return closed_->load(std::memory_order_acquire)?Code::Cancelled:endpointAvailability(endpoint_);}
    DispatchResult invoke(const Plan &plan,const Stop &caller,const Clock &clock=nowMs){
        if(!valid(plan))return {Code::InvalidArgument,false};
        if(!caller)return {Code::Cancelled,false};
        if(!clock)return {Code::BackendUnavailable,false};
        if(!ownerValid())return {Code::OwnerMismatch,false};
        std::unique_lock<std::mutex> lock(mutex_,std::try_to_lock);if(!lock)return {Code::Busy,false};
        if(closed_->load(std::memory_order_acquire))return {Code::Cancelled,false};
        if(attempts_>=MaxAttempts)return {Code::OutputLimit,false};
        try{
            const Code initial=caller();if(initial!=Code::OK)return {initial,false};
            const uint64_t start=clock();
            if(start>UINT64_MAX-DispatchCeilingMs)return {Code::BackendUnavailable,false};
            auto admission=std::make_shared<Admission>(endpoint_,closed_,caller,clock,start);
            const Stop check=[admission]{return admission->check();};
            const Code ready=check();if(ready!=Code::OK)return {ready,false};
            const Owner owner{run_,++attempts_};
            DispatchResult dispatched;
            // From this point an unexpected native throw is uncertain. Never
            // infer no effect or retry when the presenter might have committed.
            try{dispatched=endpoint_->enqueue(owner,plan,check);}
            catch(...){return {Code::OutcomeUncertain,true};}
            const Code after=check();
            if(dispatched.accepted||dispatched.code==Code::OK||dispatched.code==Code::OutcomeUncertain){
                if(dispatched.accepted&&dispatched.code==Code::OK&&after==Code::OK)return {Code::OK,true};
                return {Code::OutcomeUncertain,true};
            }
            return {dispatched.code,false};
        }catch(...){return {Code::BackendUnavailable,false};}
    }
};
using ProviderPtr=std::shared_ptr<Provider>;
inline ProviderPtr nativeProvider(const std::string &platform,const std::string &execution,const std::string &run){
    auto endpoint=nativeEndpoint(platform,execution);return endpoint?std::make_shared<Provider>(std::move(endpoint),run):ProviderPtr{};
}
}}

