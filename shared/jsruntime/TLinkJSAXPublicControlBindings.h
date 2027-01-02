#pragma once
#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import <dlfcn.h>
#include <cstring>
#include <initializer_list>
#include "TLinkJSAXPublicControlCore.h"
#include "../TLinkAXExistingReadLane.h"
#include "../TLinkNativeBudget.h"

namespace TLinkJSSDK { namespace AXPublicControl {
// Numeric AXRuntime read lane shared by the V1 implementation, without
// calling its serializer, preparation, requesting-client changes or fallback.
// Runtime ABI checks refuse missing symbols and an unknown trait encoding.
class NativeSource : public std::enable_shared_from_this<NativeSource> {
    using Create=CFTypeRef(*)(pid_t);
    using Copy=int(*)(CFTypeRef,CFStringRef,CFTypeRef *);
    using Timeout=int(*)(CFTypeRef,float);
    using Value=Boolean(*)(CFTypeRef,int,void *);
    using TypeID=CFTypeID(*)(void);
    using PID=int(*)(CFTypeRef,pid_t *);
    using Hit=int(*)(CFTypeRef,CFTypeRef *,float,float);
    U::Context expected_;
    std::function<U::Code(U::Context &)> live_;
    U::Stop stop_;
    void *handle_=nullptr;
    Copy copy_=nullptr;Timeout timeout_=nullptr;Value value_=nullptr;Hit hit_=nullptr;
    CFTypeID elementType_=0;
    PID pid_=nullptr;
    bool keypadAllowed_=false,rootOwned_=false;
    std::unique_ptr<TLinkAXExistingReadLane::ReadLease> lease_;
    CFTypeRef root_=nullptr;
    CFArrayRef elements_=nullptr;
    Traits policy_;
    explicit NativeSource(U::Context expected,std::function<U::Code(U::Context &)> live,U::Stop stop)
        :expected_(std::move(expected)),live_(std::move(live)),stop_(std::move(stop)){}
    static bool mask(void *h,const char *name,uint64_t expected,uint64_t &out){
        void *address=dlsym(h,name);
        if(!address)return false;
        Dl_info info={};
        if(!dladdr(address,&info)||!info.dli_sname||
            (std::strcmp(info.dli_sname,name)!=0&&!(info.dli_sname[0]=='_'&&std::strcmp(info.dli_sname+1,name)==0)))return false;
        uint64_t v=0;std::memcpy(&v,address,sizeof(v));
        if(v!=expected||!singleBit(v))return false;
        out=v;return true;
    }
    bool resolvePolicy(){
        // Expected encodings from AXRuntime's extracted constants; the symbol
        // value must match at runtime, otherwise classification is unknown.
        const auto bit=[](unsigned n){return uint64_t(1)<<n;};
        if(!mask(handle_,"kAXButtonTrait",bit(0),policy_.button)||
            !mask(handle_,"kAXLinkTrait",bit(1),policy_.link)||
            !mask(handle_,"kAXImageTrait",bit(2),policy_.image)||
            !mask(handle_,"kAXHeaderTrait",bit(16),policy_.heading)||
            !mask(handle_,"kAXAdjustableTrait",bit(12),policy_.adjustable)||
            !mask(handle_,"kAXStaticTextTrait",bit(6),policy_.staticText)||
            !mask(handle_,"kAXSecureTextFieldTrait",bit(24),policy_.secure)||
            !mask(handle_,"kAXTextEntryTrait",bit(18),policy_.textEntry)||
            !mask(handle_,"kAXIsEditingTrait",bit(21),policy_.editing)||
            !mask(handle_,"kAXKeyboardKeyTrait",bit(5),policy_.keyboard)||
            !mask(handle_,"kAXSearchFieldTrait",bit(10),policy_.search)||
            !mask(handle_,"kAXWebContentTrait",bit(17),policy_.web))return false;
        // Modifiers are optional. A missing or altered symbol leaves the bit
        // unrecognized; the pure classifier then refuses that element.
        for(const auto &entry:std::initializer_list<std::pair<const char *,unsigned>>{
            {"kAXSelectedTrait",3},{"kAXPlaysSoundTrait",4},{"kAXNotEnabledTrait",8},{"kAXUpdatesFrequentlyTrait",9},
            {"kAXTabButtonTrait",28},{"kAXScrollableTrait",33}}){
            uint64_t v=0;if(mask(handle_,entry.first,bit(entry.second),v)){
                policy_.safeModifiers|=v;if(entry.second==8)policy_.disabled=v;
            }
        }
        // Each modifier has been verified from its own exported native symbol.
        const uint64_t keypad=bit(4)|bit(33);
        if((policy_.safeModifiers&keypad)==keypad)policy_.keypadModifiers=keypad;
        policy_.verified=true;return valid(policy_);
    }
    U::Code budgetStop()const{
        if(!stop_)return U::Code::Cancelled;
        auto code=stop_();if(code!=U::Code::OK)return code;
        const auto budget=TLinkCurrentNativeBudget();
        if(!budget)return U::Code::Unsupported;
        switch(budget->reason()){
            case TLinkNativeStop::None:return U::Code::OK;
            case TLinkNativeStop::Cancelled:return U::Code::Cancelled;
            case TLinkNativeStop::Deadline:return U::Code::Timeout;
            case TLinkNativeStop::OutputLimit:return U::Code::OutputLimit;
        }return U::Code::BackendUnavailable;
    }
    U::Code check(U::Context *result=nullptr)const{
        auto code=budgetStop();if(code!=U::Code::OK)return code;
        if(!live_)return U::Code::Unsupported;
        U::Context current;
        code=live_(current);if(code!=U::Code::OK)return code;
        if(!U::sameContext(expected_,current))return U::Code::ContextChanged;
        code=budgetStop();if(code==U::Code::OK&&result)*result=current;
        return code;
    }
    CFTypeRef element(U::Token token)const{
        if(!elements_||!token||token>U::MaxScanned||token>uint64_t(CFArrayGetCount(elements_)))return nullptr;
        CFTypeRef object=CFArrayGetValueAtIndex(elements_,CFIndex(token-1));
        return object&&CFGetTypeID(object)==elementType_?object:nullptr;
    }
    U::Code attribute(CFTypeRef object,uint32_t key,CFTypeRef &out,bool *noValue=nullptr){
        out=nullptr;if(noValue)*noValue=false;
        auto code=check();if(code!=U::Code::OK)return code;
        if(!object||CFGetTypeID(object)!=elementType_||!copy_||!timeout_)return U::Code::Unverified;
        auto budget=TLinkCurrentNativeBudget();const auto remaining=budget?budget->remainingSeconds(0.1):0;
        if(remaining<=0)return U::Code::Timeout;
        const int timeoutStatus=timeout_(object,float(remaining));
        code=check();if(code!=U::Code::OK)return code;
        if(timeoutStatus!=0)return U::Code::BackendUnavailable;
        CFTypeRef data=nullptr;
        @try{
            const int error=copy_(object,(CFStringRef)(uintptr_t)key,&data);
            code=check();if(code!=U::Code::OK)return code;
            if(noValue&&explicitNoValue(error,data!=nullptr)){*noValue=true;return U::Code::OK;}
            if(error!=0||!data)return U::Code::Unverified;
            out=data;data=nullptr;return U::Code::OK;
        }@finally{if(data)CFRelease(data);}
    }
    U::Code traits(U::Token token,uint64_t &bits){
        bits=0;CFTypeRef object=element(token),data=nullptr;
        const auto code=attribute(object,2004,data);
        if(code!=U::Code::OK)return code;
        @try{
            if(CFGetTypeID(data)!=CFNumberGetTypeID()||CFNumberIsFloatType((CFNumberRef)data))return U::Code::Unverified;
            int64_t value=0;
            if(!CFNumberGetValue((CFNumberRef)data,kCFNumberSInt64Type,&value)||value<0)return U::Code::Unverified;
            bits=uint64_t(value);return U::Code::OK;
        }@finally{CFRelease(data);}
    }
    bool owns(CFTypeRef object)const{
        if(!object||!pid_||CFGetTypeID(object)!=elementType_)return false;
        pid_t actual=0;return pid_(object,&actual)==0&&actual==expected_.pid;
    }
    bool keypadProof(U::Token token,uint64_t bits)const{
        return (bits&policy_.keyboard)&&keypadAllowed_&&rootOwned_&&owns(element(token));
    }
    U::Code classifyToken(U::Token token,U::ClassificationProof &proof,U::Role *role=nullptr,bool *keypad=nullptr){
        proof={};if(role)*role=U::Role::Invalid;if(keypad)*keypad=false;
        uint64_t b=0;auto code=traits(token,b);
        // A missing attribute is uncertainty, not affirmative public proof.
        if(code==U::Code::Unverified){
            proof={U::Classification::Unknown,token,expected_.observationGeneration,expected_.authorityEpoch,
                expected_.privacyEpoch,U::ClassificationIssue::TraitUnavailable};return U::Code::OK;
        }
        if(code!=U::Code::OK)return code;
        auto c=AXPublicControl::classify(policy_,b,keypadProof(token,b));
        auto issue=U::ClassificationIssue::None;
        if(c.kind==U::Classification::Unknown){
            const uint64_t roles=policy_.button|policy_.link|policy_.image|policy_.heading|policy_.adjustable|policy_.staticText;
            issue=(b&~(roles|policy_.safeModifiers))?U::ClassificationIssue::UnrecognizedTrait:U::ClassificationIssue::AmbiguousRole;
        }
        // If an explicitly scoped public keypad might be eligible but PID
        // or runtime modifier proof is missing, the exclusion is uncertain.
        // It may not establish a complete absence.
        if(keypadAllowed_&&c.kind==U::Classification::Private&&(b&policy_.keyboard)&&
            !(b&(policy_.textEntry|policy_.editing|policy_.search|policy_.web))&&
            (!policy_.keypadModifiers||b==(policy_.button|policy_.keyboard|policy_.keypadModifiers)))
        {c.kind=U::Classification::Unknown;issue=U::ClassificationIssue::KeypadUnverified;}
        proof={c.kind,token,expected_.observationGeneration,expected_.authorityEpoch,expected_.privacyEpoch,issue};
        if(role)*role=c.role;if(keypad)*keypad=c.keypad;
        return check();
    }
    U::Code readGeometry(U::Token token,const U::ClassificationProof &proof,U::PublicRow &row){
        row={};if(!U::publicProof(proof,token,expected_))return U::Code::Unverified;
        U::ClassificationProof fresh;U::Role role;bool keypad=false;
        auto code=classifyToken(token,fresh,&role,&keypad);
        if(code!=U::Code::OK)return code;
        if(!U::publicProof(fresh,token,expected_))return U::Code::Unverified;
        CFTypeRef frame=nullptr;
        code=attribute(element(token),2003,frame);if(code!=U::Code::OK)return code;
        CGRect bounds=CGRectZero;
        @try{if(!value_(frame,3,&bounds))return U::Code::Unverified;}@finally{CFRelease(frame);}
        U::Role after;bool afterKeypad=false;
        code=classifyToken(token,fresh,&after,&afterKeypad);if(code!=U::Code::OK)return code;
        if(!U::publicProof(fresh,token,expected_)||after!=role||afterKeypad!=keypad)return U::Code::Unverified;
        row={role,{bounds.origin.x,bounds.origin.y,bounds.size.width,bounds.size.height}};
        return U::Code::OK;
    }
    U::Code readField(U::Token token,Attribute field,S::Field &out){
        out={};CFTypeRef value=nullptr;
        bool noValue=false;
        auto code=attribute(element(token),field==Attribute::Label?2001:5019,value,&noValue);
        if(code==U::Code::Unverified)return U::Code::OK; // failure/unsupported != empty
        if(code==U::Code::OK&&noValue){out={true,""};return U::Code::OK;}
        if(code!=U::Code::OK)return code;
        @try{
            if(CFGetTypeID(value)!=CFStringGetTypeID())return U::Code::Unverified;
            NSString *text=(__bridge NSString *)value;
            if(text.length>S::MaxPublicFieldBytes)return U::Code::OutputLimit;
            NSData *data=[text dataUsingEncoding:NSUTF8StringEncoding];
            if(!data||data.length>S::MaxPublicFieldBytes)return U::Code::OutputLimit;
            out.known=true;
            if(data.length)out.value.assign((const char *)data.bytes,data.length);
            return S::validField(out)?U::Code::OK:U::Code::Unverified;
        }@finally{CFRelease(value);}
    }
    U::Code confirmEnumeration(bool &same){
        same=false;CFTypeRef fresh=nullptr;
        auto code=attribute(root_,3015,fresh);
        if(code==U::Code::Unverified)return U::Code::OK;
        if(code!=U::Code::OK)return code;
        @try{
            if(CFGetTypeID(fresh)!=CFArrayGetTypeID()||!elements_)return U::Code::OK;
            const auto list=(CFArrayRef)fresh;const CFIndex count=CFArrayGetCount(list);
            if(count<0||uint64_t(count)>U::MaxScanned||count!=CFArrayGetCount(elements_))return U::Code::OK;
            for(CFIndex i=0;i<count;++i){
                code=budgetStop();if(code!=U::Code::OK)return code;
                CFTypeRef a=CFArrayGetValueAtIndex(elements_,i),b=CFArrayGetValueAtIndex(list,i);
                if(!a||!b||CFGetTypeID(a)!=elementType_||CFGetTypeID(b)!=elementType_||!CFEqual(a,b))return U::Code::OK;
            }
            code=check();if(code==U::Code::OK)same=true;
            return code;
        }@finally{CFRelease(fresh);}
    }
public:
    ~NativeSource(){if(elements_)CFRelease(elements_);if(root_)CFRelease(root_);if(handle_)dlclose(handle_);}
    static bool policyAvailable(){
        @try{try{
            auto source=std::shared_ptr<NativeSource>(new NativeSource({}, {}, {}));
            source->handle_=dlopen("/System/Library/PrivateFrameworks/AXRuntime.framework/AXRuntime",RTLD_NOLOAD|RTLD_LAZY|RTLD_LOCAL);
            if(!source->handle_||!source->resolvePolicy())return false;
            const auto symbols=TLinkAXExistingReadLane::resolve(source->handle_,[](void *h,const char *n){return dlsym(h,n);});
            return symbols.createApp&&symbols.copyAttribute&&symbols.setTimeout&&symbols.valueGet&&
                dlsym(source->handle_,"AXUIElementGetTypeID");
        }catch(...){return false;}}@catch(__unused NSException *e){return false;}
    }
    // A verified context must originate outside this reader. Native symbol
    // availability, successful root access or old V1 preparation alone cannot
    // construct that authority, scene, privacy epoch or process birth.
    static std::shared_ptr<NativeSource> open(const U::Context &context,
        const std::function<U::Code(U::Context &)> &live,const U::Stop &stop,U::Code &status,bool keypadAllowed=false){
        status=U::readiness(context);if(status!=U::Code::OK)return {};
        @try{try{
            auto source=std::shared_ptr<NativeSource>(new NativeSource(context,live,stop));
            status=source->check();if(status!=U::Code::OK)return {};
            source->lease_.reset(new TLinkAXExistingReadLane::ReadLease(TLinkAXExistingReadLane::preparationGate()));
            if(source->lease_->admission()==TLinkAXExistingReadLane::ReadAdmission::Busy){status=U::Code::BackendUnavailable;return {};}
            source->handle_=dlopen("/System/Library/PrivateFrameworks/AXRuntime.framework/AXRuntime",
                RTLD_NOLOAD|RTLD_LAZY|RTLD_LOCAL);
            status=U::Code::Unsupported;
            if(!source->handle_||!source->resolvePolicy())return {};
            const auto symbols=TLinkAXExistingReadLane::resolve(source->handle_,[](void *h,const char *n){return dlsym(h,n);});
            const auto type=reinterpret_cast<TypeID>(dlsym(source->handle_,"AXUIElementGetTypeID"));
            if(!symbols.createApp||!symbols.copyAttribute||!symbols.setTimeout||!symbols.valueGet||!type)return {};
            source->copy_=reinterpret_cast<Copy>(symbols.copyAttribute);
            source->timeout_=reinterpret_cast<Timeout>(symbols.setTimeout);
            source->value_=reinterpret_cast<Value>(symbols.valueGet);
            source->hit_=reinterpret_cast<Hit>(symbols.hitTest);
            source->keypadAllowed_=keypadAllowed;
            if(keypadAllowed)source->pid_=reinterpret_cast<PID>(dlsym(source->handle_,"AXUIElementGetPid"));
            source->elementType_=type();
            if(!source->elementType_)return {};
            status=source->check();if(status!=U::Code::OK)return {};
            source->root_=reinterpret_cast<Create>(symbols.createApp)(pid_t(context.pid));
            if(!source->root_||CFGetTypeID(source->root_)!=source->elementType_){status=U::Code::Unverified;return {};}
            if(keypadAllowed)source->rootOwned_=source->owns(source->root_);
            CFTypeRef list=nullptr;
            status=source->attribute(source->root_,3015,list);
            if(status!=U::Code::OK)return {};
            if(CFGetTypeID(list)!=CFArrayGetTypeID()){CFRelease(list);status=U::Code::Unverified;return {};}
            source->elements_=(CFArrayRef)list;
            status=source->check();return status==U::Code::OK?source:std::shared_ptr<NativeSource>{};
        }catch(...){status=U::Code::BackendUnavailable;return {};}}
        @catch(__unused NSException *e){status=U::Code::BackendUnavailable;return {};}
    }
    U::EndpointPtr endpoint(){
        auto self=shared_from_this();
        auto endpoint=std::make_shared<U::Endpoint>();
        endpoint->identity=expected_.provider;
        // This is the completed native AX public-control enumeration only,
        // not a complete UIKit tree. Explicitly classified private/secure
        // elements are never queried and are outside the selector domain.
        endpoint->publicEnumeration=expected_.scope==U::Scope::ForegroundProcess;
        endpoint->confirmPublicEnumeration=[self](bool &same){return self->confirmEnumeration(same);};
        endpoint->current=[self](U::Context &out){return self->check(&out);};
        endpoint->next=[self](size_t i,U::Next &out){
            auto code=self->check();if(code!=U::Code::OK)return code;
            if(i>=size_t(CFArrayGetCount(self->elements_))){out={U::NextKind::End,0,U::Proof::Verified};return U::Code::OK;}
            if(i>=U::MaxScanned)return U::Code::OutputLimit;
            out={U::NextKind::Entry,U::Token(i+1),U::Proof::Unknown};return U::Code::OK;
        };
        endpoint->classify=[self](U::Token token,U::ClassificationProof &proof){return self->classifyToken(token,proof);};
        endpoint->readPublic=[self](U::Token token,const U::ClassificationProof &proof,U::PublicRow &row){
            return self->readGeometry(token,proof,row);};
        return endpoint;
    }
    U::Code descriptor(U::Token token,const U::ClassificationProof &proof,U::Role expectedRole,const S::Selector &selector,S::Descriptor &out){
        out={};if(!U::publicProof(proof,token,expected_))return U::Code::Unverified;
        U::ClassificationProof fresh;U::Role role;bool keypad=false;
        auto code=classifyToken(token,fresh,&role,&keypad);if(code!=U::Code::OK)return code;
        if(!U::publicProof(fresh,token,expected_)||role!=expectedRole)return U::Code::Unverified;
        Fields fields;
        // Explicit keypad consent permits only exact caller-supplied label
        // comparison. Never read key identifiers or native values.
        code=readFields(policy_,role,[&](uint64_t &bits){return traits(token,bits);},
            [&](Attribute a,S::Field &v){return readField(token,a,v);},[&]{return check();},
            !selector.text.empty()&&(!keypad||selector.mode==S::Mode::Exact),
            !selector.identifier.empty()&&!keypad,fields,[&](uint64_t bits){return keypadProof(token,bits);},keypad);
        if(code!=U::Code::OK)return code;
        out.context=expected_;out.proof=fresh;out.label=std::move(fields.label);out.identifier=std::move(fields.identifier);
        // This provider defines text as public label only; raw AX value is
        // deliberately unavailable. No native value or selected text is read.
        out.value={true,""};
        // Geometry capture validates in-bounds rows; enabled state remains a
        // separate native proof, not inferred from the role for an effect.
        out.visible=U::Proof::Verified;out.clickable=U::Proof::Unknown;
        uint64_t b=0;code=traits(token,b);if(code!=U::Code::OK)return code;
        const auto final=AXPublicControl::classify(policy_,b,keypadProof(token,b));
        if(final.kind!=U::Classification::Public||final.role!=role||final.keypad!=keypad)return U::Code::Unverified;
        out.clickable=clickableProof(policy_,final,b,selector);
        return check();
    }
    bool hasHit()const{return hit_!=nullptr;}
    U::Code verifyHit(U::Token token,U::Point point,U::HitProof &out){
        out={};if(!hit_||!U::validPoint(point,expected_.geometry))return U::Code::Unsupported;
        if(double(float(point.x))!=point.x||double(float(point.y))!=point.y)return U::Code::Unverified;
        U::ClassificationProof proof;
        auto code=classifyToken(token,proof);if(code!=U::Code::OK)return code;
        if(!U::publicProof(proof,token,expected_))return U::Code::Unverified;
        CFTypeRef hit=nullptr;
        @try{
            code=check();if(code!=U::Code::OK)return code;
            const auto budget=TLinkCurrentNativeBudget();const auto remaining=budget?budget->remainingSeconds(0.1):0;
            if(remaining<=0)return U::Code::Timeout;
            if(!timeout_||timeout_(root_,float(remaining))!=0)return U::Code::Unverified;
            code=check();if(code!=U::Code::OK)return code;
            const int status=hit_(root_,&hit,float(point.x),float(point.y));
            code=check();if(code!=U::Code::OK)return code;
            if(status!=0||!hit||CFGetTypeID(hit)!=elementType_)return U::Code::Unverified;
            // Never read attributes of an unexpected hit.
            CFTypeRef known=element(token);
            if(!known||!CFEqual(hit,known))return U::Code::Unverified;
            code=classifyToken(token,proof);if(code!=U::Code::OK)return code;
            if(!U::publicProof(proof,token,expected_))return U::Code::Unverified;
            out={U::Proof::Verified,token,expected_};return check();
        }@finally{if(hit)CFRelease(hit);}
    }
};
}}
