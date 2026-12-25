#ifndef TLINK_SETTING_MUTATION_H
#define TLINK_SETTING_MUTATION_H
#include <atomic>
#include <cmath>
#include <cstdint>
namespace TLinkSettingMutation {
constexpr double GuardTolerance=0.000001;
enum class Setting {Brightness,AbsoluteVolume,RotationLock,LowPower,Timezone,Unknown};
enum class Action {Set,Restore,Unknown};
enum class Stop {None,Cancelled,Deadline,OutputLimit};
enum class Status {Matched,Invalid,ContextMissing,ReadOnly,Unsupported,Unqualified,Busy,Unavailable,ProviderFailed,
    PreconditionFailed,ExternalChange,WriteUncertain,ReadbackUnavailable,ReadbackChanged,ReadbackMismatch,Cancelled,Deadline,OutputLimit,
    CancelledAfterAttempt,DeadlineAfterAttempt,OutputAfterAttempt};
inline const char *name(Status s){switch(s){
    case Status::Matched:return "readback_matched";case Status::Invalid:return "invalid_request";case Status::ContextMissing:return "context_missing";
    case Status::ReadOnly:return "read_only";case Status::Unsupported:return "unsupported";case Status::Unqualified:return "device_qualification_pending";
    case Status::Busy:return "busy";case Status::Unavailable:return "unavailable";case Status::ProviderFailed:return "provider_failed";
    case Status::PreconditionFailed:return "precondition_failed";case Status::ExternalChange:return "external_change_before_attempt";
    case Status::WriteUncertain:return "write_uncertain";case Status::ReadbackUnavailable:return "readback_unavailable";
    case Status::ReadbackChanged:return "external_change_after_attempt";case Status::ReadbackMismatch:return "readback_mismatch";
    case Status::Cancelled:return "cancelled";case Status::Deadline:return "timeout";case Status::OutputLimit:return "output_limit";
    case Status::CancelledAfterAttempt:return "cancelled_after_attempt";case Status::DeadlineAfterAttempt:return "timeout_after_attempt";
    case Status::OutputAfterAttempt:return "output_limit_after_attempt";default:return "invalid_request";
}}
inline bool level(double n){return std::isfinite(n)&&n>=0&&n<=1;}
struct Request {
    Setting setting=Setting::Unknown;Action action=Action::Unknown;
    double value=NAN,expected=NAN,tolerance=0.01;uint64_t timeoutMs=500;
    bool valid()const{return setting>=Setting::Brightness&&setting<Setting::Unknown&&(action==Action::Set||action==Action::Restore)&&
        level(value)&&level(expected)&&std::isfinite(tolerance)&&tolerance>=GuardTolerance&&tolerance<=0.02&&timeoutMs>=50&&timeoutMs<=1000&&
        (setting!=Setting::RotationLock||((value==0||value==1)&&(expected==0||expected==1)));}
};
struct Result {
    Status status=Status::Invalid;bool attempted=false,accepted=false,readbackMatched=false;
    bool beforeKnown=false,afterKnown=false;double before=0,after=0;
};
inline Status stopped(Stop stop,bool attempted){switch(stop){
    case Stop::Cancelled:return attempted?Status::CancelledAfterAttempt:Status::Cancelled;
    case Stop::Deadline:return attempted?Status::DeadlineAfterAttempt:Status::Deadline;
    case Stop::OutputLimit:return attempted?Status::OutputAfterAttempt:Status::OutputLimit;default:return Status::Invalid;
}}
inline std::atomic<unsigned> &pending(){static std::atomic<unsigned> n{0};return n;}
class Admission {
    bool held_;
public:
    Admission():held_(false){unsigned expected=0;held_=pending().compare_exchange_strong(expected,1);}
    ~Admission(){if(held_)pending().store(0);}
    explicit operator bool()const{return held_;}
    Admission(const Admission &)=delete;Admission &operator=(const Admission &)=delete;
};
// The precondition is best-effort, not an atomic OS compare/exchange. No retry
// or automatic restore: an external change must never trigger another write.
template<class Backend,class Stopper>Result runAdmitted(const Request &request,Backend &backend,Stopper stop,const Admission &admission){
    Result result;if(!request.valid())return result;
    if(request.setting==Setting::LowPower||request.setting==Setting::Timezone){result.status=Status::ReadOnly;return result;}
    if(request.setting!=Setting::Brightness){result.status=Status::Unsupported;return result;}
    try{
        if(!backend.qualified()){result.status=Status::Unqualified;return result;}
        Stop reason=stop();if(reason!=Stop::None){result.status=stopped(reason,false);return result;}
        if(!admission){result.status=Status::Busy;return result;}
        if(!backend.available()){result.status=Status::Unavailable;return result;}
        reason=stop();if(reason!=Stop::None){result.status=stopped(reason,false);return result;}
        const double first=backend.read();reason=stop();if(reason!=Stop::None){result.status=stopped(reason,false);return result;}
        const double second=backend.read();reason=stop();if(reason!=Stop::None){result.status=stopped(reason,false);return result;}
        if(!level(first)||!level(second)){result.status=Status::Unavailable;return result;}
        result.before=second;result.beforeKnown=true;
        if(std::fabs(first-second)>GuardTolerance){result.status=Status::ExternalChange;return result;}
        if(std::fabs(second-request.expected)>GuardTolerance){result.status=Status::PreconditionFailed;return result;}
        reason=stop();if(reason!=Stop::None){result.status=stopped(reason,false);return result;}
        // Once called, a throwing/opaque setter may already have changed state.
        result.attempted=true;backend.write(request.value);result.accepted=true;
        reason=stop();if(reason!=Stop::None){result.status=stopped(reason,true);return result;}
        const double afterFirst=backend.read();reason=stop();if(reason!=Stop::None){result.status=stopped(reason,true);return result;}
        const double afterSecond=backend.read();reason=stop();if(reason!=Stop::None){result.status=stopped(reason,true);return result;}
        if(!level(afterFirst)||!level(afterSecond)){result.status=Status::ReadbackUnavailable;return result;}
        result.after=afterSecond;result.afterKnown=true;
        if(std::fabs(afterFirst-afterSecond)>GuardTolerance){result.status=Status::ReadbackChanged;return result;}
        if(std::fabs(afterSecond-request.value)>request.tolerance){result.status=Status::ReadbackMismatch;return result;}
        result.readbackMatched=true;result.status=Status::Matched;return result;
    }catch(...){result.status=!result.attempted?Status::ProviderFailed:!result.accepted?Status::WriteUncertain:Status::ReadbackUnavailable;return result;}
}
template<class Backend,class Stopper>Result run(const Request &request,Backend &backend,Stopper stop){
    Admission admission;return runAdmitted(request,backend,stop,admission);
}
}
#endif
