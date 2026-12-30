#pragma once
#include "TLinkJSUIReadinessCore.h"
#include <array>
#include <atomic>
#include <thread>

namespace TLinkJSSDK { namespace UILocalHost {
using UIReady::Code;using UIReady::Classification;using UIReady::Context;
using UIReady::Token;using UIReady::PublicRow;using UIReady::ClassificationProof;
using Live=std::function<Code(Context &)>;
using Main=std::function<bool()>;
using Classifier=std::function<Code(Classification &)>;
using Reader=std::function<Code(PublicRow &)>;
constexpr size_t MaxRegistered=UIReady::MaxRows;
constexpr uint64_t MaxToken=9007199254740991ULL;
inline Token newNativeIdentity(){
    static std::atomic<Token> sequence{0};Token prior=sequence.load(std::memory_order_relaxed);
    while(prior<MaxToken){
        if(sequence.compare_exchange_weak(prior,prior+1,std::memory_order_relaxed))return prior+1;
    }
    return 0;
}
inline bool validClassification(Classification classification){
    return classification==Classification::Unknown||classification==Classification::Secure||
        classification==Classification::Private||classification==Classification::Public;
}
// This provider represents the explicit registered view scope of a consenting
// ordinary host application ONLY. Native adapter must attest its own process,
// scene, foreground/unlock, consent and privacy/layout epochs; no target
// discovery, proxy/daemon bridge, JS supplied context or persistent secret.
// Main is the actual native main-thread predicate, independent of the thread
// affinity of this portable registry. All view callbacks are synchronous and
// must not read labels, values, identifiers or traverse the app.
class Registry : public std::enable_shared_from_this<Registry> {
    struct Entry {Token token=0;Classifier classify;Reader read;bool publicIssued=false;};
    const Context expected_;
    const Live live_;
    const Main main_;
    const std::thread::id thread_=std::this_thread::get_id();
    std::atomic<bool> closed_{false};
    std::array<Entry,MaxRegistered> entries_{};
    size_t count_=0;
    bool sealed_=false,complete_=false,busy_=false;
    UIReady::EndpointPtr endpoint_;
    struct BusyScope {bool &busy;~BusyScope(){busy=false;}};
    Registry(Context expected,Live live,Main main)
        :expected_(std::move(expected)),live_(std::move(live)),main_(std::move(main)){}
    bool onThread()const{return thread_==std::this_thread::get_id();}
    Code contextCheck(Context *out=nullptr){
        if(!onThread())return Code::OwnerMismatch; // Do not invoke UIKit off-main.
        if(closed_.load(std::memory_order_acquire))return Code::Cancelled;
        try{
            if(!main_||!main_()){close();return Code::OwnerMismatch;}
            if(!live_){close();return Code::Unsupported;}
            Context actual;
            Code code=live_(actual);
            if(code!=Code::OK){close();return code;}
            // Native identity is generated here, not accepted from a host
            // context argument. All other attested fields stay untouched.
            if(actual.provider){close();return Code::ContextChanged;}
            actual.provider=expected_.provider;
            if(!UIReady::sameOwner(actual.owner,expected_.owner)){close();return Code::OwnerMismatch;}
            code=UIReady::readiness(actual);
            if(code!=Code::OK){close();return code;}
            if(!UIReady::sameContext(expected_,actual)){close();return Code::ContextChanged;}
            if(closed_.load(std::memory_order_acquire))return Code::Cancelled;
            if(!main_()){close();return Code::OwnerMismatch;}
            if(closed_.load(std::memory_order_acquire))return Code::Cancelled;
            if(out)*out=std::move(actual);
            return Code::OK;
        }catch(...){close();return Code::BackendUnavailable;}
    }
    Entry *find(Token token){
        for(size_t i=0;i<count_;++i)if(entries_[i].token==token)return &entries_[i];
        return nullptr;
    }
    Code operationReady(){
        if(!onThread())return Code::OwnerMismatch;
        if(closed_.load(std::memory_order_acquire))return Code::Cancelled;
        if(busy_)return Code::BackendUnavailable; // No reentrant adapter callbacks.
        if(!sealed_)return Code::Unsupported;
        return Code::OK;
    }
    Code current(Context &out){
        Code code=operationReady();if(code!=Code::OK)return code;
        busy_=true;BusyScope scope{busy_};return contextCheck(&out);
    }
    Code next(size_t index,UIReady::Next &out){
        out={};Code code=operationReady();if(code!=Code::OK)return code;
        busy_=true;BusyScope scope{busy_};
        code=contextCheck();if(code!=Code::OK)return code;
        if(index>count_)return Code::InvalidArgument;
        if(index==count_){
            out={UIReady::NextKind::End,0,complete_?UIReady::Proof::Verified:UIReady::Proof::Unknown};
        }else out={UIReady::NextKind::Entry,entries_[index].token,UIReady::Proof::Unknown};
        return Code::OK;
    }
    Code classify(Token token,ClassificationProof &out){
        out={};Code code=operationReady();if(code!=Code::OK)return code;
        busy_=true;BusyScope scope{busy_};
        code=contextCheck();if(code!=Code::OK)return code;
        Entry *entry=find(token);if(!entry)return Code::OwnerMismatch;
        entry->publicIssued=false;
        try{
            Classification classification=Classification::Unknown;
            code=entry->classify(classification);
            if(code!=Code::OK){close();return code;}
            if(!validClassification(classification)){close();return Code::Unverified;}
            code=contextCheck();if(code!=Code::OK)return code;
            entry->publicIssued=classification==Classification::Public;
            out={classification,token,expected_.observationGeneration,expected_.authorityEpoch,expected_.privacyEpoch};
            return Code::OK;
        }catch(...){close();return Code::BackendUnavailable;}
    }
    Code readPublic(Token token,const ClassificationProof &proof,PublicRow &out){
        out={};Code code=operationReady();if(code!=Code::OK)return code;
        busy_=true;BusyScope scope{busy_};
        code=contextCheck();if(code!=Code::OK)return code;
        Entry *entry=find(token);if(!entry)return Code::OwnerMismatch;
        if(!entry->publicIssued||!UIReady::publicProof(proof,token,expected_))return Code::Unverified;
        entry->publicIssued=false; // One exact classification issue, never reusable.
        try{
            // The earlier caller proof is not sufficient. At this actual
            // access boundary, recheck registration/epoch and classify AGAIN
            // before invoking any role/geometry reader.
            Classification classification=Classification::Unknown;
            code=entry->classify(classification);
            if(code!=Code::OK){close();return code;}
            if(classification!=Classification::Public){close();return Code::Unverified;}
            code=contextCheck();if(code!=Code::OK)return code;
            PublicRow pending;
            // Last read admission against revocation. Native main-thread
            // callbacks must be synchronous and non-reentrant. Already
            // admitted opaque work cannot be preempted; final rejoin below
            // suppresses its result if revocation happened during the read.
            if(closed_.load(std::memory_order_acquire))return Code::Cancelled;
            code=entry->read(pending);
            if(code!=Code::OK){close();return code;}
            code=contextCheck();if(code!=Code::OK)return code;
            if(!UIReady::validRow(pending,expected_.geometry))return Code::Unverified;
            out=pending;return Code::OK;
        }catch(...){close();return Code::BackendUnavailable;}
    }
public:
    Registry(const Registry &)=delete;
    Registry &operator=(const Registry &)=delete;
    static std::shared_ptr<Registry> create(Context nativeContext,Live live,Main main){
        try{
            if(nativeContext.provider||!live||!main||!main())return {};
            nativeContext.provider=newNativeIdentity();
            if(UIReady::readiness(nativeContext)!=Code::OK)return {};
            auto registry=std::shared_ptr<Registry>(new Registry(std::move(nativeContext),std::move(live),std::move(main)));
            registry->busy_=true;
            const Code code=registry->contextCheck();
            registry->busy_=false;
            return code==Code::OK?registry:std::shared_ptr<Registry>{};
        }catch(...){return {};}
    }
    Context context()const{return expected_;}
    // Unlike endpoint(), this check never seals or changes a registration.
    // Counter/identity equality alone does not authenticate a supplied endpoint.
    bool ownsSealedEndpoint(const UIReady::EndpointPtr &candidate)const{
        return onThread()&&!closed_.load(std::memory_order_acquire)&&sealed_&&candidate&&endpoint_==candidate;
    }
    // May be revoked from another thread without accessing any view state.
    // A fresh registration/endpoint is required after observed drift.
    void close(){closed_.store(true,std::memory_order_release);}
    Code registerView(Classifier classifier,Reader reader,Token &token){
        token=0;
        if(!onThread())return Code::OwnerMismatch;
        if(closed_.load(std::memory_order_acquire))return Code::Cancelled;
        if(busy_||sealed_)return Code::ContextChanged;
        if(!classifier||!reader)return Code::InvalidArgument;
        if(count_>=entries_.size())return Code::OutputLimit;
        busy_=true;BusyScope scope{busy_};
        try{
            const Code code=contextCheck();if(code!=Code::OK)return code;
            const Token id=newNativeIdentity();if(!id)return Code::OutputLimit;
            entries_[count_++]={id,std::move(classifier),std::move(reader),false};
            if(closed_.load(std::memory_order_acquire))return Code::Cancelled;
            token=id;return Code::OK;
        }catch(...){close();return Code::BackendUnavailable;}
    }
    // Completeness applies ONLY to an explicitly attested registered scope,
    // never to an entire app, scene, accessibility tree or device.
    UIReady::EndpointPtr endpoint(bool completeExplicitRegisteredScope=false){
        if(!onThread()||closed_.load(std::memory_order_acquire)||busy_)return {};
        busy_=true;BusyScope scope{busy_};
        try{
            if(contextCheck()!=Code::OK)return {};
            if(sealed_)return complete_==completeExplicitRegisteredScope?endpoint_:UIReady::EndpointPtr{};
            auto result=std::make_shared<UIReady::Endpoint>();
            const std::weak_ptr<Registry> weak=shared_from_this();
            result->identity=expected_.provider;
            result->current=[weak](Context &out){
                out={};
                auto registry=weak.lock();return registry?registry->current(out):Code::Cancelled;
            };
            result->next=[weak](size_t index,UIReady::Next &out){
                out={};
                auto registry=weak.lock();return registry?registry->next(index,out):Code::Cancelled;
            };
            result->classify=[weak](Token token,ClassificationProof &out){
                out={};
                auto registry=weak.lock();return registry?registry->classify(token,out):Code::Cancelled;
            };
            result->readPublic=[weak](Token token,const ClassificationProof &proof,PublicRow &out){
                out={};
                auto registry=weak.lock();return registry?registry->readPublic(token,proof,out):Code::Cancelled;
            };
            if(closed_.load(std::memory_order_acquire))return {};
            complete_=completeExplicitRegisteredScope;sealed_=true;endpoint_=result;return endpoint_;
        }catch(...){close();return {};}
    }
};
}}
