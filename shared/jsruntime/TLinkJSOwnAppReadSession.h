#pragma once
#include "TLinkJSUILocalHostCore.h"
#include "TLinkJSUISelectorCompatCore.h"

namespace TLinkJSSDK { namespace OwnAppRead {
namespace U=UIReady;
namespace S=UISelectorCompat;
// Native app-supplied reviewed constants, not scraped UI attributes. The
// declaration is used only for a token already classified public by capture.
struct DeclaredFields {
    U::Token token=0;
    S::Field label,value,identifier;
    U::Proof visible=U::Proof::Unknown;
};
enum class Query { Snapshot=1, Find, At, Present, Gone };
constexpr size_t MaxQueries=16;
struct Result {
    U::Code code=U::Code::BackendUnavailable;
    U::SnapshotPtr snapshot;
    std::vector<size_t> indexes;
    U::MatchState match=U::MatchState::Unknown;
    U::WaitState observation=U::WaitState::Unknown;
    bool satisfied=false;
};
// A capability object, not a published name or a global registry. Only native
// code holding this exact sealed endpoint and a separately approved owner may
// lend it to a single synchronous own-app consumer. No run-loop pumping.
class Session final {
    const U::Context context_;
    const U::EndpointPtr endpoint_;
    const U::Stop stop_;
    const U::Clock clock_;
    const uint64_t deadline_;
    const std::thread::id thread_=std::this_thread::get_id();
    std::atomic<bool> closed_{false};
    uint64_t previous_;size_t attempts_=0;bool busy_=false;
    struct Exit {bool &busy;~Exit(){busy=false;}};
    Session(U::Context context,U::EndpointPtr endpoint,U::Stop stop,U::Clock clock,uint64_t now,uint64_t deadline):
        context_(std::move(context)),endpoint_(std::move(endpoint)),stop_(std::move(stop)),
        clock_(std::move(clock)),deadline_(deadline),previous_(now){}
    U::Code boundary(){
        if(std::this_thread::get_id()!=thread_)return U::Code::OwnerMismatch;
        if(closed_.load(std::memory_order_acquire))return U::Code::Cancelled;
        const auto stop=stop_();if(stop!=U::Code::OK){close();return stop;}
        const auto now=clock_();
        if(now<previous_){close();return U::Code::BackendUnavailable;}
        previous_=now;
        if(now>=deadline_){close();return U::Code::Timeout;}
        return closed_.load(std::memory_order_acquire)?U::Code::Cancelled:U::Code::OK;
    }
public:
    Session(const Session &)=delete;Session &operator=(const Session &)=delete;
    ~Session(){close();}
    static std::shared_ptr<Session> open(const std::shared_ptr<UILocalHost::Registry> &registry,
        const U::Owner &owner,const U::EndpointPtr &endpoint,const U::Stop &stop,const U::Clock &clock,uint64_t deadline){
        try{
            if(!registry||!endpoint||!stop||!clock||stop()!=U::Code::OK)return {};
            const auto context=registry->context();
            if(!U::sameOwner(context.owner,owner)||!registry->ownsSealedEndpoint(endpoint))return {};
            const auto now=clock();if(deadline<=now||deadline-now>U::MaxDeadlineMs)return {};
            auto result=std::shared_ptr<Session>(new Session(context,endpoint,stop,clock,now,deadline));
            U::Stop check=[&]{return result->boundary();};U::Guard guard(context,endpoint,check,clock);
            if(guard.check()!=U::Code::OK)return {};
            return result;
        }catch(...){return {};}
    }
    void close(){closed_.store(true,std::memory_order_release);}
    bool matchesScope(const U::Context &expected)const{return U::sameContext(context_,expected);}
    bool live(){
        try{
            if(std::this_thread::get_id()!=thread_||busy_)return false;
            busy_=true;Exit exit{busy_};U::Stop check=[this]{return boundary();};
            U::Guard guard(context_,endpoint_,check,clock_);return guard.check()==U::Code::OK;
        }catch(...){close();return false;}
    }
    // Same owner/session and quota as read(). Selector inputs are validated
    // before any capture. Only captured public tokens can join declared fields.
    U::Code select(const S::Selector &selector,const std::vector<DeclaredFields> &declared,
        const S::MatchText &compare,const std::function<U::Code(const S::Result &,const U::Context &,
        const U::EndpointPtr &,const U::Stop &,const U::Clock &)> &publish){
        try{
            if(std::this_thread::get_id()!=thread_)return U::Code::OwnerMismatch;
            if(busy_)return U::Code::BackendUnavailable;
            busy_=true;Exit exit{busy_};
            auto code=boundary();if(code!=U::Code::OK)return code;
            if(!publish||!S::valid(selector)||((!selector.text.empty()||!selector.identifier.empty())&&!compare))
                return U::Code::InvalidArgument;
            if(declared.size()>U::MaxRows)return U::Code::OutputLimit;
            std::set<U::Token> known;
            for(const auto &d:declared){
                if(!d.token||!known.insert(d.token).second||!S::validField(d.label)||!S::validField(d.value)||
                    !S::validField(d.identifier)||(d.visible!=U::Proof::Unknown&&d.visible!=U::Proof::Verified))
                    return U::Code::InvalidArgument;
            }
            if(attempts_>=MaxQueries)return U::Code::OutputLimit;
            ++attempts_;
            U::Stop check=[this]{return boundary();};
            const auto captured=U::capture(context_,endpoint_,check,clock_);if(captured.code!=U::Code::OK)return captured.code;
            std::vector<S::Descriptor> fields;
            for(size_t i=0;i<captured.snapshot->rows().size();++i){
                code=boundary();if(code!=U::Code::OK)return code;
                const auto token=captured.snapshot->internalToken(i);
                for(const auto &d:declared){
                    if(d.token!=token)continue;
                    S::Descriptor entry;
                    entry.context=context_;
                    entry.proof={U::Classification::Public,token,context_.observationGeneration,
                        context_.authorityEpoch,context_.privacyEpoch};
                    entry.label=d.label;entry.value=d.value;entry.identifier=d.identifier;
                    entry.visible=d.visible; // A geometry candidate is never clickability proof.
                    fields.push_back(std::move(entry));break;
                }
            }
            const auto result=S::find(captured.snapshot,context_,endpoint_,selector,fields,compare,check,clock_);
            if(result.code!=U::Code::OK)return result.code;
            U::Guard guard(context_,endpoint_,check,clock_);
            code=U::rejoin(result.snapshot,context_,endpoint_,guard);if(code!=U::Code::OK)return code;
            code=publish(result,context_,endpoint_,check,clock_);if(code!=U::Code::OK)return code;
            return U::rejoin(result.snapshot,context_,endpoint_,guard);
        }catch(...){close();return U::Code::BackendUnavailable;}
    }
    // publish runs synchronously while busy. It prepares an output copy in
    // native memory; caller discards that copy unless final rejoin succeeds.
    U::Code read(Query query,U::Role role,U::Point point,const std::function<U::Code(const Result &)> &publish){
        try{
            if(std::this_thread::get_id()!=thread_)return U::Code::OwnerMismatch;
            if(busy_)return U::Code::BackendUnavailable;
            busy_=true;Exit exit{busy_};
            auto code=boundary();if(code!=U::Code::OK)return code;
            if(!publish)return U::Code::InvalidArgument;
            if(attempts_>=MaxQueries)return U::Code::OutputLimit;
            ++attempts_;
            switch(query){
                case Query::Find:case Query::Present:case Query::Gone:if(!U::roleName(role))return U::Code::InvalidArgument;break;
                case Query::At:if(!U::validPoint(point,context_.geometry))return U::Code::InvalidArgument;break;
                case Query::Snapshot:break;
                default:return U::Code::InvalidArgument;
            }
            U::Stop check=[this]{return boundary();};
            const auto capture=U::capture(context_,endpoint_,check,clock_);if(capture.code!=U::Code::OK)return capture.code;
            Result result;result.code=U::Code::OK;result.snapshot=capture.snapshot;
            U::Selector selector{role,false,{}};
            if(query==Query::Find||query==Query::At){
                auto match=query==Query::Find?U::find(result.snapshot,context_,endpoint_,selector,check,clock_):
                    U::at(result.snapshot,context_,endpoint_,point,check,clock_);
                if(match.code!=U::Code::OK)return match.code;
                result.indexes=std::move(match.indexes);result.match=match.state;
            }else if(query==Query::Present||query==Query::Gone){
                auto observed=U::waitElement(result.snapshot,context_,endpoint_,selector,query==Query::Gone,check,clock_);
                if(observed.code!=U::Code::OK)return observed.code;
                result.satisfied=observed.satisfied;result.observation=observed.state;
            }
            U::Guard guard(context_,endpoint_,check,clock_);
            code=U::rejoin(result.snapshot,context_,endpoint_,guard);if(code!=U::Code::OK)return code;
            code=publish(result);if(code!=U::Code::OK)return code;
            return U::rejoin(result.snapshot,context_,endpoint_,guard);
        }catch(...){close();return U::Code::BackendUnavailable;}
    }
};
}}
