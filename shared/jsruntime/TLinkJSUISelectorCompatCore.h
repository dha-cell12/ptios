#pragma once
#include "TLinkJSUIReadinessCore.h"
#include "../TLinkAXSelectorMode.h"
#include "../TLinkUTF8TailWindow.h"

namespace TLinkJSSDK { namespace UISelectorCompat {
namespace U=UIReady;
using Mode=TLinkAXSelectorMode::Kind;
constexpr size_t MaxPublicFieldBytes=512;

// Only explicit, already-sanitized metadata from the authorized provider.
// Neither this adapter nor its matcher can acquire native UI attributes.
struct Field {bool known=false;std::string value;};
struct Descriptor {
    U::Context context;
    U::ClassificationProof proof;
    Field label,value,identifier;
    U::Proof visible=U::Proof::Unknown,clickable=U::Proof::Unknown;
};
struct Selector {
    U::Role role=U::Role::Invalid;
    std::string text,identifier;
    Mode mode=Mode::Contains;
    bool caseSensitive=false,visibleOnly=true,clickableOnly=false;
    size_t index=0;
};
inline bool boundedText(const std::string &s){
    return s.size()<=MaxPublicFieldBytes&&s.find('\0')==std::string::npos&&
        TLinkUTF8TailWindow::validUTF8(reinterpret_cast<const uint8_t *>(s.data()),s.size());
}
inline bool validField(const Field &f){return f.known?boundedText(f.value):f.value.empty();}
inline bool valid(const Selector &s){
    return (s.role==U::Role::Invalid||U::roleName(s.role))&&
        (s.role!=U::Role::Invalid||!s.text.empty()||!s.identifier.empty())&&
        boundedText(s.text)&&boundedText(s.identifier)&&s.index<U::MaxRows&&
        (s.mode==Mode::Contains||s.mode==Mode::Exact||s.mode==Mode::Prefix);
}
enum class Match {No,Yes,Unknown};
enum class State {Unknown,Present,AbsentInCompleteScope};
struct Result {
    U::Code code=U::Code::BackendUnavailable;
    State state=State::Unknown;
    size_t matchCount=0; // known public matches only; countComplete says whether exact.
    size_t selectedRow=U::MaxRows;
    size_t observedRow=U::MaxRows; // affirmative witness only, never an exact ordinal
    bool countComplete=false,selectorFieldsKnown=false;
    U::SnapshotPtr snapshot; // Native-only provenance retained until publication.
};
enum class Criterion {Text,Identifier};
// Native matcher is bound to a validated selector; it may not read UI.
using MatchText=std::function<bool(Criterion,const std::string &)>;
inline Match andMatch(Match a,Match b){
    if(a==Match::No||b==Match::No)return Match::No;
    return a==Match::Yes&&b==Match::Yes?Match::Yes:Match::Unknown;
}
inline Match orMatch(Match a,Match b){
    if(a==Match::Yes||b==Match::Yes)return Match::Yes;
    return a==Match::No&&b==Match::No?Match::No:Match::Unknown;
}
inline Match proof(U::Proof p){
    return p==U::Proof::Verified?Match::Yes:p==U::Proof::Denied?Match::No:Match::Unknown;
}
inline Match field(const Field *f,Criterion c,const MatchText &compare){
    return !f||!f->known?Match::Unknown:compare(c,f->value)?Match::Yes:Match::No;
}
inline Result selectorFailure(U::Code code){Result out;out.code=code;return out;}
// Used both by the immutable matcher and the streaming positive witness.
// Each compared field is bracketed by the caller's cancellation/deadline check.
inline U::Code matchRow(const U::PublicRow &row,const Descriptor *d,const Selector &selector,
    const MatchText &compare,const U::Stop &checkpoint,Match &result){
    result=Match::No;
    auto code=checkpoint();if(code!=U::Code::OK)return code;
    if(selector.role!=U::Role::Invalid&&row.role!=selector.role)return U::Code::OK;
    result=Match::Yes;
    if(selector.visibleOnly)result=andMatch(result,d?proof(d->visible):Match::Unknown);
    if(selector.clickableOnly)result=andMatch(result,d?proof(d->clickable):Match::Unknown);
    if(result==Match::No)return U::Code::OK;
    if(!selector.identifier.empty()){
        result=andMatch(result,field(d?&d->identifier:nullptr,Criterion::Identifier,compare));
        code=checkpoint();if(code!=U::Code::OK)return code;
    }
    if(result==Match::No)return U::Code::OK;
    if(!selector.text.empty()){
        const auto label=field(d?&d->label:nullptr,Criterion::Text,compare);
        code=checkpoint();if(code!=U::Code::OK)return code;
        const auto value=field(d?&d->value:nullptr,Criterion::Text,compare);
        result=andMatch(result,orMatch(label,value));
    }
    return checkpoint();
}

// Resolve only on the same already-captured owner, scene and public tokens.
// Unknown field, incomplete scope or an uncertain earlier ordinal never
// becomes a definite missing/selected element. Nothing echoes text or tokens.
inline Result find(const U::SnapshotPtr &snapshot,const U::Context &expected,const U::EndpointPtr &endpoint,
    const Selector &selector,const std::vector<Descriptor> &descriptors,const MatchText &compare,
    const U::Stop &stop,const U::Clock &clock){
    try{
        if(!valid(selector)||((!selector.text.empty()||!selector.identifier.empty())&&!compare))
            return ::TLinkJSSDK::UISelectorCompat::selectorFailure(U::Code::InvalidArgument);
        U::Guard guard(expected,endpoint,stop,clock);
        U::Code code=U::rejoin(snapshot,expected,endpoint,guard);
        if(code!=U::Code::OK)return ::TLinkJSSDK::UISelectorCompat::selectorFailure(code);
        // The whole selector scans immutable, already-approved copies. Two
        // full owner/scene/provider joins bracket this pure computation,
        // while cheap caller-stop and monotonic checks run at each boundary.
        // No attribute read or live discovery takes place inside this loop.
        uint64_t last=guard.now();
        const auto checkpoint=[&](){
            if(!stop||!clock)return U::Code::Cancelled;
            const auto stopped=stop();if(stopped!=U::Code::OK)return stopped;
            const auto now=clock();if(now<last)return U::Code::BackendUnavailable;
            last=now;
            if(now-guard.started()>=U::MaxDeadlineMs)return U::Code::Timeout;
            return snapshot->fresh(now)?U::Code::OK:U::Code::Expired;
        };
        const auto &rows=snapshot->rows();
        if(rows.size()>U::MaxRows||descriptors.size()>rows.size())return ::TLinkJSSDK::UISelectorCompat::selectorFailure(U::Code::OutputLimit);
        std::vector<const Descriptor *> byRow(rows.size(),nullptr);
        for(const auto &d:descriptors){
            code=checkpoint();if(code!=U::Code::OK)return ::TLinkJSSDK::UISelectorCompat::selectorFailure(code);
            if(!U::sameContext(d.context,expected)||!U::publicProof(d.proof,d.proof.token,expected))
                return ::TLinkJSSDK::UISelectorCompat::selectorFailure(U::Code::Unverified);
            size_t row=0;
            while(row<rows.size()&&snapshot->internalToken(row)!=d.proof.token)++row;
            if(row==rows.size()||byRow[row])return ::TLinkJSSDK::UISelectorCompat::selectorFailure(U::Code::Unverified);
            if(!validField(d.label)||!validField(d.value)||!validField(d.identifier))
                return ::TLinkJSSDK::UISelectorCompat::selectorFailure(U::Code::InvalidArgument);
            byRow[row]=&d;
        }
        Result out;out.code=U::Code::OK;
        bool unknownBefore=false;
        for(size_t i=0;i<rows.size();++i){
            Match result=Match::Unknown;
            code=matchRow(rows[i],byRow[i],selector,compare,checkpoint,result);
            if(code!=U::Code::OK)return ::TLinkJSSDK::UISelectorCompat::selectorFailure(code);
            if(result==Match::Unknown){unknownBefore=true;continue;}
            if(result==Match::No)continue;
            if(selector.index==0&&out.observedRow==U::MaxRows)out.observedRow=i;
            if(out.matchCount==selector.index&&!unknownBefore)out.selectedRow=i;
            ++out.matchCount;
        }
        code=checkpoint();if(code!=U::Code::OK)return ::TLinkJSSDK::UISelectorCompat::selectorFailure(code);
        code=U::rejoin(snapshot,expected,endpoint,guard);if(code!=U::Code::OK)return ::TLinkJSSDK::UISelectorCompat::selectorFailure(code);
        if(guard.now()<last)return ::TLinkJSSDK::UISelectorCompat::selectorFailure(U::Code::BackendUnavailable);
        out.selectorFieldsKnown=!unknownBefore;
        out.countComplete=snapshot->complete()&&out.selectorFieldsKnown;
        // Partial scope can prove an affirmative existence (index zero),
        // never a precise occurrence ordinal or a complete absence.
        if(selector.index==0&&out.matchCount>0)out.state=State::Present;
        else if(out.selectedRow!=U::MaxRows&&out.countComplete)out.state=State::Present;
        else if(out.countComplete&&out.matchCount<=selector.index)out.state=State::AbsentInCompleteScope;
        if(!out.countComplete)out.selectedRow=U::MaxRows;
        out.snapshot=snapshot;return out;
    }catch(...){return ::TLinkJSSDK::UISelectorCompat::selectorFailure(U::Code::BackendUnavailable);}
}
inline U::WaitResult wait(const Result &result,bool gone){
    if(result.code!=U::Code::OK)return {result.code,U::WaitState::Unknown,false};
    if(!result.snapshot)return {U::Code::Unverified,U::WaitState::Unknown,false};
    if(result.state==State::Present)return {U::Code::OK,U::WaitState::Present,!gone};
    if(result.state==State::AbsentInCompleteScope)
        return {U::Code::OK,U::WaitState::AbsentInCompletePublicScope,gone};
    return {U::Code::OK,U::WaitState::Unknown,false};
}
}}
