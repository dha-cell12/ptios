#pragma once
#include "TLinkJSContract.h"
#include "TLinkJSAppInfo.h"
#include "TLinkJSAppState.h"
#include "TLinkJSAppList.h"
#include "../TLinkAppQueries.h"
#include "../TLinkAppQueriesProfile.h"
#include <chrono>
#include <functional>
#include <memory>
#include <mutex>
#include <utility>

namespace TLinkJSSDK { namespace App {
enum class Platform {None,Rootfull,TrollStore};
enum class Code {OK,InvalidArgument,Unsupported,LicenseRequired,PermissionDenied,Busy,Cancelled,Timeout,
    OutputLimit,OwnerMismatch,ContextChanged,BackendUnavailable,Expired,
    OCRModelMissing,OCRModelCorrupt,OCRLanguageUnsupported,OCREngineInitFailed};
inline const char *name(Code code){
    switch(code){
        case Code::OK:return "ok";case Code::InvalidArgument:return "invalid_argument";
        case Code::Unsupported:return "unsupported";case Code::LicenseRequired:return "license_required";
        case Code::PermissionDenied:return "permission_denied";case Code::Busy:return "busy";
        case Code::Cancelled:return "cancelled";case Code::Timeout:return "timeout";
        case Code::OutputLimit:return "output_limit";case Code::ContextChanged:return "context_changed";
        case Code::OwnerMismatch:return "owner_mismatch";
        case Code::BackendUnavailable:return "backend_unavailable";case Code::Expired:return "expired";
        case Code::OCRModelMissing:return "ocr_model_missing";case Code::OCRModelCorrupt:return "ocr_model_corrupt";
        case Code::OCRLanguageUnsupported:return "ocr_language_unsupported";case Code::OCREngineInitFailed:return "ocr_engine_init_failed";
    }return "backend_unavailable";
}
// SDK-only cooperative ceiling; the independent A2 legacy provider is unchanged.
inline uint32_t observationCeilingMs(Operation operation){
    uint32_t ceiling=(operation==Operation::AppList||operation==Operation::AppRunning)?2000:500;
    size_t count=0;const auto contracts=Contracts(count);
    for(size_t i=0;i<count;++i)if(contracts[i].operation==operation)ceiling=std::min(ceiling,contracts[i].deadlineMs);
    return ceiling;
}
using Stop=std::function<Code()>;
using Clock=std::function<uint64_t()>;
inline bool liveObservation(Operation operation){
    return operation==Operation::AppRunning||operation==Operation::AppList||
        operation==Operation::AppInfo||operation==Operation::AppState;
}
inline bool validObservationOwner(const std::string &run){
    if(run.empty()||run.size()>128)return false;
    const auto separator=run.find(':');
    if(separator!=std::string::npos){
        // TrollStore's actual native runner binds decimal sessionId:run.
        // Preserve both identities exactly, including the separator.
        if(separator==0||separator+1==run.size())return false;
        for(size_t i=0;i<run.size();++i){
            if(i==separator)continue;
            if(run[i]<'0'||run[i]>'9')return false;
        }
        return true;
    }
    for(unsigned char c:run){
        if(!((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='.'||c=='_'||c=='-'))return false;
    }
    return true;
}
inline uint64_t nowMs(){return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(
    std::chrono::steady_clock::now().time_since_epoch()).count());}
enum class FrontmostSource {Unknown,RootSpringBoard,TrollSBSCopy,TrollSBSMainDisplay};
struct FrontmostSample {FrontmostSource source=FrontmostSource::Unknown;bool observed=false;std::string bundleId;};
using FrontmostReader=std::function<Code(FrontmostSample &,const std::function<bool()> &)>;
struct FrontmostObservation {FrontmostSample sample;uint64_t firstMs=0,lastMs=0;};
inline const char *frontmostSourceName(FrontmostSource source){
    switch(source){
        case FrontmostSource::RootSpringBoard:return "springboard_in_process";
        case FrontmostSource::TrollSBSCopy:return "sbs_direct_display_identifier";
        case FrontmostSource::TrollSBSMainDisplay:return "sbs_direct_main_display_identifier";
        default:return "unsupported";
    }
}
inline bool validFrontmost(Platform platform,const FrontmostSample &sample){
    const bool source=(platform==Platform::Rootfull&&sample.source==FrontmostSource::RootSpringBoard)||
        (platform==Platform::TrollStore&&(sample.source==FrontmostSource::TrollSBSCopy||sample.source==FrontmostSource::TrollSBSMainDisplay));
    return source&&(sample.observed?TLinkAppQueries::bundle(sample.bundleId):sample.bundleId.empty());
}
inline bool equalFrontmost(const FrontmostSample &a,const FrontmostSample &b){
    return a.source==b.source&&a.observed==b.observed&&a.bundleId==b.bundleId;
}
struct Endpoint {
    Platform platform=Platform::None;
    Stop authorize;
    Stop authorizeInfo;
    Stop authorizeState;
    Stop authorizeList;
    std::function<Code(Operation)> support;
    std::function<void(TLinkAppQueries::RunningObservation &,const std::function<bool()> &)> running;
    std::function<Code(const std::string &,Info &,const std::function<bool()> &)> info;
    std::function<Code(const std::string &,State &,const std::function<bool()> &)> state;
    std::function<Code(size_t,Catalog &,const std::function<bool()> &)> list;
    Stop authorizeFrontmost,frontmostSupport;
    FrontmostReader frontmost;
    // Both callbacks are required for an explicitly opted-in direct native
    // reader. Activation rechecks the exact operation policy using a current
    // nonblocking snapshot; the bound stop reads live authorization on each
    // original inner safe point, never caches an allow verdict.
    std::function<Code(Operation)> activateLiveAuthorization;
    std::function<Stop(const std::string &)> bindLiveAuthorization;
};
using EndpointPtr=std::shared_ptr<const Endpoint>;
inline std::mutex &endpointMutex(){static std::mutex mutex;return mutex;}
inline EndpointPtr &endpointSlot(){static EndpointPtr endpoint;return endpoint;}
inline void installEndpoint(Endpoint endpoint){
    auto value=std::make_shared<const Endpoint>(std::move(endpoint));
    std::lock_guard<std::mutex> lock(endpointMutex());endpointSlot()=std::move(value);
}
inline EndpointPtr endpointSnapshot(){std::lock_guard<std::mutex> lock(endpointMutex());return endpointSlot();}
struct Result {
    Code code=Code::BackendUnavailable;
    TLinkAppQueries::Inventory inventory;
    Info info;
    State state;
    Catalog catalog;
    FrontmostObservation foreground;
    uint64_t startedMs=0,completedMs=0;
};
class Provider {
    EndpointPtr endpoint_;
    Stop liveAuthorization_;
    std::atomic<bool> closed_{false};
    bool optedIn(Operation operation)const{
        return endpoint_&&liveObservation(operation)&&
            (endpoint_->activateLiveAuthorization||endpoint_->bindLiveAuthorization);
    }
    Code availabilityImpl(Operation operation,bool observation,bool full)const{
        TLinkAppQueryProfile::Span profile(TLinkAppQueryProfile::Stage::Availability);
        if(closed_.load(std::memory_order_acquire))return Code::Cancelled;
        if(!endpoint_)return Code::Unsupported;
        const Stop *authorize=nullptr;
        if(operation==Operation::AppFrontmost&&endpoint_->frontmost&&endpoint_->frontmostSupport)authorize=&endpoint_->authorizeFrontmost;
        else if(operation==Operation::AppRunning&&endpoint_->running)authorize=&endpoint_->authorize;
        else if(operation==Operation::AppInfo&&endpoint_->info)authorize=&endpoint_->authorizeInfo;
        else if(operation==Operation::AppState&&endpoint_->state)authorize=&endpoint_->authorizeState;
        else if(operation==Operation::AppList&&endpoint_->list)authorize=&endpoint_->authorizeList;
        if(!authorize||!*authorize)return Code::Unsupported;
        if(endpointSnapshot()!=endpoint_)return Code::ContextChanged;
        const bool live=observation&&optedIn(operation);
        if(live&&(!endpoint_->activateLiveAuthorization||!endpoint_->bindLiveAuthorization))return Code::BackendUnavailable;
        if(live&&!liveAuthorization_)return Code::OwnerMismatch;
        // Provider discovery is a boundary operation for the real Darwin
        // direct readers only. Their individual selector/identity/FD reads
        // still validate their own call preconditions and receive all stops.
        if(!live||full){
            TLinkAppQueryProfile::Span supportProfile(TLinkAppQueryProfile::Stage::SupportDiscovery);
            if(operation==Operation::AppFrontmost){const Code support=endpoint_->frontmostSupport();if(support!=Code::OK)return support;}
            else if(endpoint_->support){const Code support=endpoint_->support(operation);if(support!=Code::OK)return support;}
        }
        Code code=Code::OK;
        if(live){
            if(full){
                TLinkAppQueryProfile::Span activateProfile(TLinkAppQueryProfile::Stage::CachedAuthority);
                code=endpoint_->activateLiveAuthorization(operation);
            }
            if(code==Code::OK){
                TLinkAppQueryProfile::Span liveProfile(TLinkAppQueryProfile::Stage::LiveAuthority);
                code=liveAuthorization_();
            }
        }else{
            TLinkAppQueryProfile::Span authorityProfile(TLinkAppQueryProfile::Stage::FullAuthority);
            code=(*authorize)();
        }
        if(closed_.load(std::memory_order_acquire))return Code::Cancelled;
        return endpointSnapshot()==endpoint_?code:Code::ContextChanged;
    }
public:
    explicit Provider(EndpointPtr endpoint,const std::string &run={}):endpoint_(std::move(endpoint)){
        if(endpoint_&&endpoint_->activateLiveAuthorization&&endpoint_->bindLiveAuthorization&&validObservationOwner(run))
            liveAuthorization_=endpoint_->bindLiveAuthorization(run);
    }
    void close(){closed_.store(true,std::memory_order_release);}
    // Capability/preflight (no run yet) retains the existing full policy.
    Code availability(Operation operation=Operation::AppRunning)const{
        return availabilityImpl(operation,false,true);
    }
    // Actual run-bound entry/final/serialization rejoin. For a generic
    // endpoint or foreground read, it is exactly the former full check.
    Code observationAvailability(Operation operation)const{
        return availabilityImpl(operation,true,true);
    }
    Result frontmost(const Stop &stop,const Clock &clock=nowMs){
        TLinkAppQueries::BindingAdmission binding;return frontmostUnderBinding(stop,clock,binding);
    }
    Result frontmostUnderBinding(const Stop &stop,const Clock &clock,const TLinkAppQueries::BindingAdmission &binding){
        Result result=observeUnderBinding(Operation::AppFrontmost,stop,clock,binding,[&](Result &pending,const std::function<bool()> &stopped){
            FrontmostSample first,last;
            if(stopped())return Code::Cancelled;
            Code code=endpoint_->frontmost(first,stopped);if(code!=Code::OK)return code;
            if(stopped())return Code::Cancelled;
            const uint64_t firstMs=clock();
            if(!validFrontmost(endpoint_->platform,first))return Code::BackendUnavailable;
            if(stopped())return Code::Cancelled;
            code=endpoint_->frontmost(last,stopped);if(code!=Code::OK)return code;
            if(stopped())return Code::Cancelled;
            const uint64_t lastMs=clock();
            if(!validFrontmost(endpoint_->platform,last)||lastMs<firstMs)return Code::BackendUnavailable;
            if(!equalFrontmost(first,last))return Code::ContextChanged;
            pending.foreground={std::move(last),firstMs,lastMs};return Code::OK;
        });
        if(result.code!=Code::OK){Result failure;failure.code=result.code;return failure;}
        if(result.foreground.firstMs<result.startedMs||result.foreground.lastMs>result.completedMs)return Result{};
        return result;
    }
    // SDK bulk gets its own 2s cooperative ceiling; both A2 admission domains remain shared.
    // All observations remain partial, including an empty successful inventory.
    Result running(size_t limit,const Stop &stop,const Clock &clock=nowMs){
        TLinkAppQueries::BindingAdmission binding;
        return runningUnderBinding(limit,stop,clock,binding);
    }
    // The Foundation adapter retains this real binding admission through
    // serialization/output checks, so the complete API operation stays bounded.
    Result runningUnderBinding(size_t limit,const Stop &stop,const Clock &clock,const TLinkAppQueries::BindingAdmission &binding){
        if(limit<1||limit>TLinkAppQueries::MaxItems){Result result;result.code=Code::InvalidArgument;return result;}
        return observeUnderBinding(Operation::AppRunning,stop,clock,binding,[&](Result &result,const std::function<bool()> &stopped){
            TLinkAppQueries::RunningObservation raw;endpoint_->running(raw,stopped);
            if(raw.support!=TLinkAppQueries::Support::Reported)return raw.support==TLinkAppQueries::Support::Unsupported?Code::Unsupported:Code::BackendUnavailable;
            TLinkAppQueryProfile::Span profile(TLinkAppQueryProfile::Stage::Normalize);
            result.inventory=TLinkAppQueries::running(raw,limit);return Code::OK;
        });
    }
    Result info(const std::string &bundleId,const Stop &stop,const Clock &clock=nowMs){
        TLinkAppQueries::BindingAdmission binding;return infoUnderBinding(bundleId,stop,clock,binding);
    }
    Result infoUnderBinding(const std::string &bundleId,const Stop &stop,const Clock &clock,const TLinkAppQueries::BindingAdmission &binding){
        if(!TLinkAppQueries::bundle(bundleId)){Result result;result.code=Code::InvalidArgument;return result;}
        return observeUnderBinding(Operation::AppInfo,stop,clock,binding,[&](Result &result,const std::function<bool()> &stopped){
            Info value;const Code code=endpoint_->info(bundleId,value,stopped);if(code!=Code::OK)return code;
            if(value.bundleId!=bundleId)return Code::ContextChanged;
            if(!valid(value))return Code::BackendUnavailable;
            result.info=std::move(value);return Code::OK;
        });
    }
    Result state(const std::string &bundleId,const Stop &stop,const Clock &clock=nowMs){
        TLinkAppQueries::BindingAdmission binding;return stateUnderBinding(bundleId,stop,clock,binding);
    }
    Result stateUnderBinding(const std::string &bundleId,const Stop &stop,const Clock &clock,const TLinkAppQueries::BindingAdmission &binding){
        if(!TLinkAppQueries::bundle(bundleId)){Result result;result.code=Code::InvalidArgument;return result;}
        return observeUnderBinding(Operation::AppState,stop,clock,binding,[&](Result &result,const std::function<bool()> &stopped){
            State value;const Code code=endpoint_->state(bundleId,value,stopped);if(code!=Code::OK)return code;
            if(value.bundleId!=bundleId)return Code::ContextChanged;
            if(!valid(value))return Code::BackendUnavailable;
            result.state=std::move(value);return Code::OK;
        });
    }
    Result list(size_t limit,const Stop &stop,const Clock &clock=nowMs){
        TLinkAppQueries::BindingAdmission binding;return listUnderBinding(limit,stop,clock,binding);
    }
    Result listUnderBinding(size_t limit,const Stop &stop,const Clock &clock,const TLinkAppQueries::BindingAdmission &binding){
        if(limit<1||limit>TLinkAppQueries::MaxItems){Result result;result.code=Code::InvalidArgument;return result;}
        return observeUnderBinding(Operation::AppList,stop,clock,binding,[&](Result &result,const std::function<bool()> &stopped){
            Catalog value;const Code code=endpoint_->list(limit,value,stopped);if(code!=Code::OK)return code;
            if(!valid(value,limit))return Code::BackendUnavailable;
            result.catalog=std::move(value);return Code::OK;
        });
    }
private:
    template<class Read>Result observeUnderBinding(Operation operation,const Stop &stop,const Clock &clock,
        const TLinkAppQueries::BindingAdmission &binding,Read read){
        Result result;
        if(!stop){result.code=Code::Cancelled;return result;}
        if(!clock)return result;
        try{
            constexpr uint64_t maxExact=9007199254740991ULL;
            const uint64_t started=clock();uint64_t previous=started;
            if(started>maxExact)return result;
            const uint32_t ceiling=observationCeilingMs(operation);
            Code latched=Code::OK;
            const auto check=[&](bool full)->Code{
                TLinkAppQueryProfile::Span profile(TLinkAppQueryProfile::Stage::Control);
                if(latched!=Code::OK)return latched;
                latched=stop();if(latched!=Code::OK)return latched;
                const uint64_t now=clock();
                if(now<previous||now>maxExact)return latched=Code::BackendUnavailable;
                previous=now;if(now-started>=ceiling)return latched=Code::Timeout;
                latched=availabilityImpl(operation,true,full);
                if(latched==Code::OK)latched=stop();
                if(latched==Code::OK){
                    const uint64_t after=clock();
                    if(after<previous||after>maxExact)latched=Code::BackendUnavailable;
                    else {previous=after;if(after-started>=ceiling)latched=Code::Timeout;}
                }
                return latched;
            };
            result.code=stop();if(result.code!=Code::OK)return result;
            if(!binding){result.code=Code::Busy;return result;}
            TLinkAppQueries::Admission admission;if(!admission){result.code=Code::Busy;return result;}
            result.code=check(true);if(result.code!=Code::OK)return result;
            const Code observed=read(result,[&]{return check(false)!=Code::OK;});
            result.code=check(true);
            if(result.code!=Code::OK){
                // An explicit foreground identity/permission error must not
                // become a later optional child timeout/output fault. A plain
                // provider Cancelled may represent its latched stop predicate
                // and must still resolve to the actual caller/budget reason.
                if(operation==Operation::AppFrontmost&&(result.code==Code::Timeout||result.code==Code::OutputLimit)&&
                    (observed==Code::ContextChanged||observed==Code::OwnerMismatch||observed==Code::LicenseRequired||
                     observed==Code::PermissionDenied||observed==Code::Expired||observed==Code::InvalidArgument))result.code=observed;
                return result;
            }
            if(observed!=Code::OK){result.code=observed;return result;}
            result.startedMs=started;result.completedMs=previous;return result;
        }catch(...){result.code=Code::BackendUnavailable;return result;}
    }
};
using ProviderPtr=std::shared_ptr<Provider>;
inline ProviderPtr nativeProvider(const std::string &platform,const std::string &execution,const std::string &run={}){
    if(execution!="native")return {}; // Helper has no app-query RPC/provider.
    const auto endpoint=endpointSnapshot();if(!endpoint)return {};
    if(!((platform=="rootfull"&&endpoint->platform==Platform::Rootfull)||
        (platform=="trollstore"&&endpoint->platform==Platform::TrollStore)))return {};
    return std::make_shared<Provider>(endpoint,run);
}
}}
