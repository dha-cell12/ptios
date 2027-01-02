#pragma once
#include "TLinkJSUIReadinessCore.h"
#include "TLinkJSUISelectorCompatCore.h"
#include <functional>

namespace TLinkJSSDK { namespace AXPublicControl {
namespace U=UIReady;
namespace S=UISelectorCompat;
// Provider-independent trait admission. The mask is supplied by an already
// authorized native reader, not by script/manifest or an inferred role.
// A missing/ambiguous mask never allows a metadata read.
struct Traits {
    uint64_t button=0,link=0,image=0,heading=0,adjustable=0,staticText=0;
    uint64_t secure=0,textEntry=0,editing=0,keyboard=0,search=0,web=0;
    uint64_t safeModifiers=0,disabled=0,keypadModifiers=0;
    bool verified=false;
};
inline bool singleBit(uint64_t x){return x&&!(x&(x-1));}
inline bool valid(const Traits &p){
    if(!p.verified)return false;
    uint64_t used=0;
    for(uint64_t bit:{p.button,p.link,p.image,p.heading,p.adjustable,p.staticText,p.secure,
        p.textEntry,p.editing,p.keyboard,p.search,p.web}){
        if(!singleBit(bit)||(used&bit))return false;
        used|=bit;
    }
    return !(used&p.safeModifiers)&&(!p.disabled||(singleBit(p.disabled)&&(p.safeModifiers&p.disabled)))&&
        (!p.keypadModifiers||(!(p.keypadModifiers&~p.safeModifiers)&&singleBit(p.keypadModifiers&(p.keypadModifiers-1))&&!(p.keypadModifiers&p.disabled)));
}
struct Classification {U::Classification kind=U::Classification::Unknown;U::Role role=U::Role::Invalid;bool keypad=false;};
inline Classification classify(const Traits &p,uint64_t bits,bool appKeypadVerified=false){
    if(!valid(p))return {};
    if(bits&p.secure)return {U::Classification::Secure,U::Role::Invalid,false};
    if(bits&(p.textEntry|p.editing|p.search|p.web))return {U::Classification::Private,U::Role::Invalid,false};
    // Keyboard is private by default. Only an explicitly scoped, app-owned
    // button with the exact verified keypad profile may be a public control.
    // Extra traits (including any unknown or input traits) refuse the key.
    if(bits&p.keyboard){
        if(appKeypadVerified&&p.keypadModifiers&&bits==(p.button|p.keyboard|p.keypadModifiers))
            return {U::Classification::Public,U::Role::Button,true};
        return {U::Classification::Private,U::Role::Invalid,false};
    }
    const uint64_t roles=p.button|p.link|p.image|p.heading|p.adjustable|p.staticText;
    if(bits&~(roles|p.safeModifiers))return {};
    // Mixed role claims are not proof of a safe non-input control.
    const uint64_t selected=bits&roles;
    // A verified mask that contains no supported role and no unknown bit
    // is outside this explicit public-role scope, not unclassified content.
    // Mixed roles and unknown bits remain inconclusive; never read metadata.
    if(!selected)return {U::Classification::OutsidePublicRoles,U::Role::Invalid,false};
    if(!singleBit(selected))return {};
    const U::Role role=selected==p.button?U::Role::Button:selected==p.link?U::Role::Link:
        selected==p.image?U::Role::Image:selected==p.heading?U::Role::Heading:
        selected==p.adjustable?U::Role::Adjustable:U::Role::StaticText;
    return {U::Classification::Public,role,false};
}
// Apple's AXError.noValue (-25212) is distinct from attribute unsupported,
// failed IPC or invalid element. This receipt is used only for a public
// field, after the live element and context are reclassified again.
inline bool explicitNoValue(int error,bool hasObject){return error==-25212&&!hasObject;}
// The enabled trait is not an input/hit proof. An explicitly admitted
// app-owned keypad can supply it only for the exact public label selector,
// never a broad role/identifier/prefix query or an unverified trait mask.
inline U::Proof clickableProof(const Traits &p,const Classification &c,uint64_t bits,const S::Selector &selector){
    if(!valid(p)||!p.disabled||c.kind!=U::Classification::Public)return U::Proof::Unknown;
    if(c.keypad&&(selector.text.empty()||selector.mode!=S::Mode::Exact||!selector.identifier.empty()))
        return U::Proof::Unknown;
    const bool interactive=c.role==U::Role::Button||c.role==U::Role::Link||c.role==U::Role::Adjustable;
    return interactive&&!(bits&p.disabled)?U::Proof::Verified:U::Proof::Denied;
}
enum class Attribute {Label,Identifier};
struct Fields {S::Field label,identifier;};
using TraitRead=std::function<U::Code(uint64_t &)>;
using FieldRead=std::function<U::Code(Attribute,S::Field &)>;
using AppKeypadProof=std::function<bool(uint64_t)>;
// The exact same element must be retained by the platform adapter for both
// reads; this pure function enforces classifier-before-attributes, including
// a fresh classifier/context check before each individual attribute. Values,
// selected text, and arbitrary attribute IDs have no entry here.
inline U::Code readFields(const Traits &policy,U::Role expected,const TraitRead &traits,
    const FieldRead &field,const U::Stop &checkpoint,bool label,bool identifier,Fields &out,
    const AppKeypadProof &keypadProof={},bool expectedKeypad=false){
    out={};
    if(!valid(policy)||!traits||!field||!checkpoint)return U::Code::Unsupported;
    if(expectedKeypad&&(!keypadProof||identifier))return U::Code::Unverified;
    const auto verify=[&](){
        auto code=checkpoint();if(code!=U::Code::OK)return code;
        uint64_t bits=0;code=traits(bits);if(code!=U::Code::OK)return code;
        code=checkpoint();if(code!=U::Code::OK)return code;
        const auto c=classify(policy,bits,keypadProof&&keypadProof(bits));
        return c.kind==U::Classification::Public&&c.role==expected&&c.keypad==expectedKeypad?U::Code::OK:U::Code::Unverified;
    };
    Fields result;
    try{
        for(const auto attribute:{Attribute::Label,Attribute::Identifier}){
            if((attribute==Attribute::Label&&!label)||(attribute==Attribute::Identifier&&!identifier))continue;
            auto code=verify();if(code!=U::Code::OK)return code;
            auto &value=attribute==Attribute::Label?result.label:result.identifier;
            code=field(attribute,value);if(code!=U::Code::OK)return code;
            code=verify();if(code!=U::Code::OK)return code;
            if(!S::validField(value))return U::Code::OutputLimit;
        }
        auto code=verify();if(code!=U::Code::OK)return code;
        out=std::move(result);return U::Code::OK;
    }catch(...){return U::Code::BackendUnavailable;}
}
}}
