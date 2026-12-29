#pragma once
#include "TLinkJSAppCore.h"
#include "TLinkJSTouchCore.h"
#include "../TLinkNativeBudget.h"
#include <atomic>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <utility>

namespace TLinkJSSDK { namespace AppOpen {
using Code=Touch::Code;
using Platform=App::Platform;
using Stop=std::function<Code()>;
using Clock=std::function<uint64_t()>;
constexpr uint32_t MaxAttempts=8,DispatchCeilingMs=5000;
struct Plan {std::string bundleId;};
inline bool valid(const Plan &plan){return TLinkAppQueries::bundle(plan.bundleId);}
inline bool validRun(const std::string &run){
    if(run.empty()||run.size()>96)return false;
    for(unsigned char c:run){
        if(!((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='.'||c=='_'||c=='-'))return false;
    }
    return true;
}
struct Owner {
    std::string runId;
    uint32_t sequence=0;
    bool valid()const{return validRun(runId)&&sequence>=1&&sequence<=MaxAttempts;}
};
// attempted=true means the platform may have accepted an effect. Only an
// exact success with current admission denotes an accepted launch request.
struct Result {Code code=Code::BackendUnavailable;bool attempted=false;};
struct Endpoint {
    Platform platform=Platform::None;
    Stop support,authorize;
    std::function<Result(const Owner &,const Plan &,const Stop &,const Stop &)> launch;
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
    // Root is the only registered one-attempt provider. Never reinterpret
    // the legacy TrollStore helper or its cached expected foreground.
    if(execution!="native"||platform!="rootfull")return {};
    auto endpoint=endpointSnapshot();
    return endpoint&&endpoint->platform==Platform::Rootfull?endpoint:EndpointPtr{};
}
inline Code endpointAvailability(const EndpointPtr &endpoint){
    if(!endpoint||!endpoint->support||!endpoint->authorize||!endpoint->launch)return Code::Unsupported;
    try{
        if(endpointSnapshot()!=endpoint)return Code::ContextChanged;
        Code code=endpoint->support();if(code==Code::OK)code=endpoint->authorize();
        return endpointSnapshot()==endpoint?code:Code::ContextChanged;
    }catch(...){return Code::BackendUnavailable;}
}
inline Code availability(const std::string &platform,const std::string &execution){return endpointAvailability(nativeEndpoint(platform,execution));}
inline uint64_t nowMs(){return App::nowMs();}
// At most one launch worker in the process, including a timed-out call
// still inside the platform. No subsequent attempt until that worker retires.
inline std::atomic<bool> &workerBusy(){static std::atomic<bool> value{false};return value;}

class Admission {
    EndpointPtr endpoint_;
    std::shared_ptr<std::atomic<bool>> closed_;
    Stop caller_;Clock clock_;
    const uint64_t start_,deadline_;
    std::atomic<Code> latched_{Code::OK};
public:
    Admission(EndpointPtr endpoint,std::shared_ptr<std::atomic<bool>> closed,Stop caller,Clock clock,uint64_t start):
        endpoint_(std::move(endpoint)),closed_(std::move(closed)),caller_(std::move(caller)),clock_(std::move(clock)),
        start_(start),deadline_(start+DispatchCeilingMs){}
    Code retain(Code code){
        if(code!=Code::OK){Code old=Code::OK;latched_.compare_exchange_strong(old,code,std::memory_order_acq_rel);}
        return latched_.load(std::memory_order_acquire);
    }
    Code current(){
        const Code old=latched_.load(std::memory_order_acquire);if(old!=Code::OK)return old;
        try{
            if(closed_->load(std::memory_order_acquire))return retain(Code::Cancelled);
            const Code code=caller_();if(code!=Code::OK)return retain(code);
            const uint64_t now=clock_();
            if(now<start_)return retain(Code::BackendUnavailable);
            if(now>=deadline_)return retain(Code::Timeout);
            if(endpointSnapshot()!=endpoint_)return retain(Code::ContextChanged);
            return retain(Code::OK);
        }catch(...){return retain(Code::BackendUnavailable);}
    }
    Code check(){
        Code code=current();if(code==Code::OK)code=endpointAvailability(endpoint_);
        if(code==Code::OK)code=current();
        return retain(code);
    }
};

enum class WorkerPhase {Pending,Running,Committed,Abandoned,Done};
struct WorkerState {
    std::mutex mutex;
    std::condition_variable changed;
    WorkerPhase phase=WorkerPhase::Pending;
    Result result;
};
inline void publish(const std::shared_ptr<WorkerState> &state,Result result){
    {
        std::lock_guard<std::mutex> lock(state->mutex);
        state->result=result;
        // The next independent invocation may acquire only after this launch
        // worker returned. Publication orders slot retirement before Done.
        workerBusy().store(false,std::memory_order_release);
        state->phase=WorkerPhase::Done;
    }
    state->changed.notify_all();
}

class Provider {
    EndpointPtr endpoint_;
    std::string run_;
    std::shared_ptr<std::atomic<bool>> closed_=std::make_shared<std::atomic<bool>>(false);
    std::mutex mutex_;
    uint32_t attempts_=0;
public:
    Provider(EndpointPtr endpoint,std::string run):endpoint_(std::move(endpoint)),run_(std::move(run)){}
    ~Provider(){close();}
    void close(){closed_->store(true,std::memory_order_release);}
    bool ownerValid()const{return validRun(run_);}
    Code publication()const{
        if(closed_->load(std::memory_order_acquire))return Code::Cancelled;
        if(!ownerValid())return Code::OwnerMismatch;
        return endpointSnapshot()==endpoint_?Code::OK:Code::ContextChanged;
    }
    Code availability()const{
        const Code current=publication();if(current!=Code::OK)return current;
        return endpointAvailability(endpoint_);
    }
    Result invoke(const Plan &plan,const Stop &caller,const Clock &clock=nowMs){
        if(!valid(plan))return {Code::InvalidArgument,false};
        if(!caller)return {Code::Cancelled,false};
        if(!clock)return {Code::BackendUnavailable,false};
        if(!ownerValid())return {Code::OwnerMismatch,false};
        std::unique_lock<std::mutex> operation(mutex_,std::try_to_lock);if(!operation)return {Code::Busy,false};
        if(closed_->load(std::memory_order_acquire))return {Code::Cancelled,false};
        if(attempts_>=MaxAttempts)return {Code::OutputLimit,false};
        bool workerStarted=false;
        try{
            if(!endpoint_||!endpoint_->support||!endpoint_->authorize||!endpoint_->launch)return {Code::Unsupported,false};
            const uint64_t start=clock();
            if(start>UINT64_MAX-DispatchCeilingMs)return {Code::BackendUnavailable,false};
            auto admission=std::make_shared<Admission>(endpoint_,closed_,caller,clock,start);
            const Code initial=admission->current();if(initial!=Code::OK)return {initial,false};
            auto state=std::make_shared<WorkerState>();
            const Owner owner{run_,attempts_+1};
            const auto endpoint=endpoint_;
            const auto budget=TLinkCurrentNativeBudget();
            // Allocate/copy all owned data before reserving admission.
            auto work=[state,admission,owner,endpoint,plan,budget]{
                {
                    std::unique_lock<std::mutex> lock(state->mutex);
                    if(state->phase==WorkerPhase::Abandoned){
                        lock.unlock();publish(state,{Code::Cancelled,false});return;
                    }
                    state->phase=WorkerPhase::Running;
                }
                TLinkNativeBudgetScope scope(budget);
                const Stop check=[admission]{return admission->check();};
                Code code=check();
                if(code!=Code::OK){publish(state,{code,false});return;}
                // The adapter must call the one-use commit gate immediately
                // before its native effect, after all platform preflight.
                const Stop commit=[state,admission]{
                    const Code authorized=admission->check();if(authorized!=Code::OK)return authorized;
                    std::lock_guard<std::mutex> lock(state->mutex);
                    const Code code=admission->current();if(code!=Code::OK)return code;
                    if(state->phase!=WorkerPhase::Running)return Code::Busy;
                    state->phase=WorkerPhase::Committed;return Code::OK;
                };
                Result result;
                bool threw=false;
                try{result=endpoint->launch(owner,plan,check,commit);}
                catch(...){threw=true;}
                bool committed=false;
                {
                    std::lock_guard<std::mutex> lock(state->mutex);
                    committed=state->phase==WorkerPhase::Committed;
                }
                if(committed){
                    const Code after=check();
                    result=!threw&&result.attempted&&result.code==Code::OK&&after==Code::OK?
                        Result{Code::OK,true}:Result{Code::OutcomeUncertain,true};
                }else if(result.attempted||result.code==Code::OK||result.code==Code::OutcomeUncertain){
                    result={Code::OutcomeUncertain,true}; // invalid provider contract; never report success
                }else if(threw)result={Code::BackendUnavailable,false};
                publish(state,result);
            };
            bool free=false;
            if(!workerBusy().compare_exchange_strong(free,true,std::memory_order_acq_rel))return {Code::Busy,false};
            try{
                std::thread worker(std::move(work));workerStarted=true;worker.detach();++attempts_;
            }catch(...){workerBusy().store(false,std::memory_order_release);return {Code::BackendUnavailable,false};}
            std::unique_lock<std::mutex> lock(state->mutex);
            for(;;){
                if(state->phase==WorkerPhase::Done){
                    const Result result=state->result;lock.unlock();
                    if(result.attempted&&admission->current()!=Code::OK)return {Code::OutcomeUncertain,true};
                    return result;
                }
                const Code stop=admission->current();
                if(stop!=Code::OK){
                    if(state->phase==WorkerPhase::Pending||state->phase==WorkerPhase::Running){
                        state->phase=WorkerPhase::Abandoned;return {stop,false};
                    }
                    // The worker crossed the one-use commit boundary. It
                    // owns the exact reservation until its native call returns.
                    return {Code::OutcomeUncertain,true};
                }
                state->changed.wait_for(lock,std::chrono::milliseconds(5));
            }
        }catch(...){return workerStarted?Result{Code::OutcomeUncertain,true}:Result{Code::BackendUnavailable,false};}
    }
};
using ProviderPtr=std::shared_ptr<Provider>;
inline ProviderPtr nativeProvider(const std::string &platform,const std::string &execution,const std::string &run){
    auto endpoint=nativeEndpoint(platform,execution);return endpoint?std::make_shared<Provider>(std::move(endpoint),run):ProviderPtr{};
}
}}
