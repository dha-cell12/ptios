#pragma once
#include "../TLinkClipboardMetadata.h"
#include <cstdint>
#include <functional>
#include <memory>
#include <utility>

// Prerequisite/test seam only. No production caller, UIKit acquisition, JS
// grant or global pasteboard policy is installed by this header.
namespace TLinkJSSDK { namespace ClipboardReadiness {
enum class Code {OK,Unsupported,PermissionDenied,OwnerMismatch,ContextChanged,Cancelled,Expired,BackendUnavailable};
enum class Scope {Unknown,General,ControlledAppOwnedNamed,ForeignNamed};
enum class Consent {Unknown,Denied,Explicit};
constexpr uint64_t MaxReceiptAgeMs=250;
struct Owner {
    uint64_t session=0,run=0,generation=0;
    bool valid()const{return session&&run&&generation;}
};
inline bool same(const Owner &a,const Owner &b){
    return a.session==b.session&&a.run==b.run&&a.generation==b.generation;
}
// All IDs/epochs are opaque native identities supplied by a future trusted
// provider, never script options. A caller is responsible for authenticating
// the evidence, not merely filling these fields. The test uses synthetic IDs;
// no proof of an OS general pasteboard permission is inferred from them.
struct Evidence {
    Owner owner;
    uint64_t application=0,foregroundApplication=0,boardOwnerApplication=0;
    uint64_t foregroundEpoch=0,permissionEpoch=0,boardIdentity=0,boardEpoch=0;
    bool foregroundActive=false,explicitUserIntent=false;
    Scope scope=Scope::Unknown;
    Consent consent=Consent::Unknown;
};
inline Code validate(const Owner &expected,const Evidence &value){
    if(!expected.valid()||!value.owner.valid()||!same(expected,value.owner))return Code::OwnerMismatch;
    if(value.scope!=Scope::ControlledAppOwnedNamed)return Code::Unsupported;
    if(value.consent==Consent::Unknown)return Code::Unsupported;
    if(value.consent!=Consent::Explicit||!value.explicitUserIntent||!value.foregroundActive)return Code::PermissionDenied;
    if(!value.application||!value.foregroundApplication||!value.boardOwnerApplication||
        !value.foregroundEpoch||!value.permissionEpoch||!value.boardIdentity||!value.boardEpoch)return Code::ContextChanged;
    if(value.application!=value.foregroundApplication||value.application!=value.boardOwnerApplication)
        return Code::OwnerMismatch;
    return Code::OK;
}
inline bool same(const Evidence &a,const Evidence &b){
    return same(a.owner,b.owner)&&a.application==b.application&&a.foregroundApplication==b.foregroundApplication&&
        a.boardOwnerApplication==b.boardOwnerApplication&&a.foregroundEpoch==b.foregroundEpoch&&
        a.permissionEpoch==b.permissionEpoch&&a.boardIdentity==b.boardIdentity&&a.boardEpoch==b.boardEpoch&&
        a.foregroundActive==b.foregroundActive&&a.explicitUserIntent==b.explicitUserIntent&&
        a.scope==b.scope&&a.consent==b.consent;
}
// The trusted evidence probe must not acquire/read any pasteboard. It
// describes independently established foreground/consent/board provenance.
using Probe=std::function<Evidence()>;
using Stop=std::function<bool()>;
using Clock=std::function<uint64_t()>;
class Receipt;
using ReceiptPtr=std::shared_ptr<const Receipt>;
struct Issue {Code code=Code::BackendUnavailable;ReceiptPtr receipt;};
inline Issue issue(const Owner &,const Probe &,const Stop &,const Clock &);

class Receipt {
    const Evidence bound_;
    const uint64_t issued_,expires_;
    Receipt(Evidence bound,uint64_t tick):bound_(std::move(bound)),issued_(tick),expires_(tick+MaxReceiptAgeMs){}
    friend Issue issue(const Owner &,const Probe &,const Stop &,const Clock &);
    friend class Guard;
public:
    Receipt(const Receipt &)=delete;Receipt &operator=(const Receipt &)=delete;
};
inline Issue issue(const Owner &owner,const Probe &probe,const Stop &stop,const Clock &clock){
    if(!owner.valid())return {Code::OwnerMismatch,{}};
    if(!stop)return {Code::Cancelled,{}};
    if(!probe)return {Code::Unsupported,{}};
    if(!clock)return {Code::BackendUnavailable,{}};
    try{
        if(stop())return {Code::Cancelled,{}};
        const uint64_t start=clock();if(start>UINT64_MAX-MaxReceiptAgeMs)return {Code::BackendUnavailable,{}};
        const Evidence value=probe();
        if(stop())return {Code::Cancelled,{}};
        const uint64_t end=clock();
        if(end<start)return {Code::BackendUnavailable,{}};
        if(end>=start+MaxReceiptAgeMs)return {Code::Expired,{}};
        const Code code=validate(owner,value);if(code!=Code::OK)return {code,{}};
        return {Code::OK,ReceiptPtr(new Receipt(value,start))};
    }catch(...){return {Code::BackendUnavailable,{}};}
}

class Guard {
    ReceiptPtr receipt_;
    const Owner owner_;
    Probe probe_;Stop stop_;Clock clock_;
    Code latched_=Code::OK;
    Code deny(Code code){
        if(latched_==Code::OK&&code!=Code::OK)latched_=code;
        return latched_;
    }
    Code verifyClock(){
        const uint64_t now=clock_();
        if(now<receipt_->issued_)return Code::BackendUnavailable;
        return now>=receipt_->expires_?Code::Expired:Code::OK;
    }
public:
    // One guard for one synchronous controlled read. Never reuse after a
    // denial/revocation; it remains latched even if the evidence later returns
    // to an older value. Production integration requires independent proof.
    Guard(ReceiptPtr receipt,Owner owner,Probe probe,Stop stop,Clock clock):
        receipt_(std::move(receipt)),owner_(owner),probe_(std::move(probe)),stop_(std::move(stop)),clock_(std::move(clock)){}
    Guard(const Guard &)=delete;Guard &operator=(const Guard &)=delete;
    Code check(){
        if(latched_!=Code::OK)return latched_;
        if(!owner_.valid())return deny(Code::OwnerMismatch);
        if(!stop_)return deny(Code::Cancelled);
        if(!receipt_||!probe_)return deny(Code::Unsupported);
        if(!same(owner_,receipt_->bound_.owner))return deny(Code::OwnerMismatch);
        if(!clock_)return deny(Code::BackendUnavailable);
        try{
            if(stop_())return deny(Code::Cancelled);
            Code code=verifyClock();if(code!=Code::OK)return deny(code);
            const Evidence current=probe_();
            if(stop_())return deny(Code::Cancelled);
            code=verifyClock();if(code!=Code::OK)return deny(code);
            code=validate(owner_,current);if(code!=Code::OK)return deny(code);
            if(!same(current,receipt_->bound_))return deny(Code::ContextChanged);
            return Code::OK;
        }catch(...){return deny(Code::BackendUnavailable);}
    }
    TLinkClipboardMetadata::Access access(){
        const auto code=check();
        using Access=TLinkClipboardMetadata::Access;
        if(code==Code::OK)return Access::Allowed;
        if(code==Code::Unsupported)return Access::Unsupported;
        if(code==Code::PermissionDenied||code==Code::OwnerMismatch)return Access::Denied;
        return Access::Unavailable;
    }
};
}}
