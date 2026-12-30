#include "../shared/jsruntime/TLinkJSClipboardReadinessCore.h"
#include <cassert>
#include <cstdio>

namespace R=TLinkJSSDK::ClipboardReadiness;
using R::Code;
using Access=TLinkClipboardMetadata::Access;
namespace {
struct Fixture{
    const R::Owner owner{11,22,33};
    R::Evidence value;
    uint64_t now=1000;
    unsigned reads=0;
    bool stopped=false,throws=false,stopAfterProbe=false,expireAfterProbe=false;
    Fixture(){
        value.owner=owner;value.application=value.foregroundApplication=value.boardOwnerApplication=101;
        value.foregroundEpoch=202;value.permissionEpoch=303;value.boardIdentity=404;value.boardEpoch=505;
        value.foregroundActive=value.explicitUserIntent=true;
        value.scope=R::Scope::ControlledAppOwnedNamed;value.consent=R::Consent::Explicit;
    }
    R::Probe probe(){return [&]{
        ++reads;if(throws)throw 1;
        if(stopAfterProbe)stopped=true;
        if(expireAfterProbe)now+=R::MaxReceiptAgeMs;
        return value;
    };}
    R::Stop stop(){return [&]{return stopped;};}
    R::Clock clock(){return [&]{return now;};}
    R::Issue issue(){return R::issue(owner,probe(),stop(),clock());}
};
void denied(const R::Issue &r,Code code){assert(r.code==code&&!r.receipt);}
void initial(){
    Fixture f;
    const auto baseline=f.value;
    denied(R::issue({},f.probe(),f.stop(),f.clock()),Code::OwnerMismatch);
    denied(R::issue(f.owner,{},f.stop(),f.clock()),Code::Unsupported);
    denied(R::issue(f.owner,f.probe(),{},f.clock()),Code::Cancelled);
    denied(R::issue(f.owner,f.probe(),f.stop(),{}),Code::BackendUnavailable);
    assert(f.reads==0);
    f.stopped=true;denied(f.issue(),Code::Cancelled);f.stopped=false;assert(f.reads==0);
    f.now=UINT64_MAX-R::MaxReceiptAgeMs+1;denied(f.issue(),Code::BackendUnavailable);f.now=1000;
    assert(f.reads==0);
    for(auto scope:{R::Scope::Unknown,R::Scope::General,R::Scope::ForeignNamed}){
        f.value=baseline;f.value.scope=scope;denied(f.issue(),Code::Unsupported);
    }
    f.value=baseline;f.value.consent=R::Consent::Unknown;denied(f.issue(),Code::Unsupported);
    f.value.consent=R::Consent::Denied;denied(f.issue(),Code::PermissionDenied);
    f.value=baseline;f.value.explicitUserIntent=false;denied(f.issue(),Code::PermissionDenied);
    f.value=baseline;f.value.foregroundActive=false;denied(f.issue(),Code::PermissionDenied);
    f.value=baseline;f.value.foregroundApplication++;denied(f.issue(),Code::OwnerMismatch);
    f.value=baseline;f.value.boardOwnerApplication++;denied(f.issue(),Code::OwnerMismatch);
    f.value=baseline;f.value.owner.generation++;denied(f.issue(),Code::OwnerMismatch);
    for(unsigned i=0;i<7;++i){
        f.value=baseline;
        switch(i){
            case 0:f.value.foregroundEpoch=0;break;
            case 1:f.value.permissionEpoch=0;break;
            case 2:f.value.boardIdentity=0;break;
            case 3:f.value.boardEpoch=0;break;
            case 4:f.value.application=0;break;
            case 5:f.value.foregroundApplication=0;break;
            case 6:f.value.boardOwnerApplication=0;break;
        }
        denied(f.issue(),Code::ContextChanged);
    }
    f.value=baseline;f.throws=true;denied(f.issue(),Code::BackendUnavailable);f.throws=false;
    f.stopAfterProbe=true;denied(f.issue(),Code::Cancelled);f.stopAfterProbe=f.stopped=false;
    f.expireAfterProbe=true;denied(f.issue(),Code::Expired);f.expireAfterProbe=false;f.now=1000;
    const auto r=f.issue();assert(r.code==Code::OK&&r.receipt);
}
void live(){
    Fixture f;const auto baseline=f.value;auto issued=f.issue();assert(issued.code==Code::OK);
    R::Guard good(issued.receipt,f.owner,f.probe(),f.stop(),f.clock());
    assert(good.check()==Code::OK&&good.access()==Access::Allowed);
    const unsigned before=f.reads;
    auto foreign=f.owner;foreign.run++;
    R::Guard badOwner(issued.receipt,foreign,f.probe(),f.stop(),f.clock());
    assert(badOwner.check()==Code::OwnerMismatch&&badOwner.access()==Access::Denied&&f.reads==before);
    R::Guard noReceipt({},f.owner,f.probe(),f.stop(),f.clock());
    assert(noReceipt.check()==Code::Unsupported&&noReceipt.access()==Access::Unsupported&&f.reads==before);
    for(unsigned i=0;i<11;++i){
        f.value=baseline;f.stopped=false;f.now=1000;
        R::Guard guard(issued.receipt,f.owner,f.probe(),f.stop(),f.clock());
        assert(guard.check()==Code::OK);
        Code expected=Code::ContextChanged;
        switch(i){
            case 0:f.value.foregroundEpoch++;break;
            case 1:f.value.permissionEpoch++;break;
            case 2:f.value.boardIdentity++;break;
            case 3:f.value.boardEpoch++;break;
            case 4:f.value.application++;f.value.foregroundApplication++;f.value.boardOwnerApplication++;break;
            case 5:f.value.owner.generation++;expected=Code::OwnerMismatch;break;
            case 6:f.value.foregroundActive=false;expected=Code::PermissionDenied;break;
            case 7:f.value.explicitUserIntent=false;expected=Code::PermissionDenied;break;
            case 8:f.value.consent=R::Consent::Denied;expected=Code::PermissionDenied;break;
            case 9:f.value.scope=R::Scope::General;expected=Code::Unsupported;break;
            case 10:f.value.consent=R::Consent::Unknown;expected=Code::Unsupported;break;
        }
        assert(guard.check()==expected&&guard.access()!=Access::Allowed);
        const unsigned latched=f.reads;
        f.value=baseline;assert(guard.check()==expected&&f.reads==latched); // no resurrecting stale permission
    }
    f.value=baseline;f.now=1000;
    R::Guard stop(issued.receipt,f.owner,f.probe(),f.stop(),f.clock());
    f.stopAfterProbe=true;assert(stop.check()==Code::Cancelled);f.stopAfterProbe=f.stopped=false;
    assert(stop.check()==Code::Cancelled);
    R::Guard expiry(issued.receipt,f.owner,f.probe(),f.stop(),f.clock());
    f.now=1000+R::MaxReceiptAgeMs-1;assert(expiry.check()==Code::OK);
    ++f.now;assert(expiry.check()==Code::Expired&&expiry.access()!=Access::Allowed);
    f.now=1000;assert(expiry.check()==Code::Expired);
    R::Guard rollback(issued.receipt,f.owner,f.probe(),f.stop(),f.clock());
    f.now=999;assert(rollback.check()==Code::BackendUnavailable);f.now=1000;
    R::Guard exception(issued.receipt,f.owner,f.probe(),f.stop(),f.clock());f.throws=true;
    assert(exception.check()==Code::BackendUnavailable);f.throws=false;
    R::Guard duringProbe(issued.receipt,f.owner,f.probe(),f.stop(),f.clock());
    f.expireAfterProbe=true;assert(duringProbe.check()==Code::Expired);f.expireAfterProbe=false;f.now=1000;
}
}
int main(){
    initial();live();
    puts("Clipboard readiness prerequisite PASS: exact trusted named-board receipt, owner/foreground/consent/epoch/clock rejoin, latched revocation; no production authority or clipboard access.");
}
