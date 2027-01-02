#include "../shared/jsruntime/TLinkJSUIReadinessCore.h"
// Model the Foundation envelope overload being visible before the selector core.
// It deliberately has a different return type; argument-dependent lookup
// must never select it for a typed selector failure.
namespace TLinkJSSDK { namespace UIReady {
inline int failure(Code code){return static_cast<int>(code);}
}}
#include "../shared/jsruntime/TLinkJSUISelectorCompatCore.h"
#include <cassert>
#include <cstdio>

namespace U=TLinkJSSDK::UIReady;
struct Rig {
    U::Context expected,live;
    uint64_t time=100;
    U::Code stopped=U::Code::OK,readCode=U::Code::OK;
    bool complete=true,badProof=false,revokeBeforeRead=false,stopAfterClassify=false,lateNext=false,duplicate=false;
    std::vector<U::Classification> classes;
    std::vector<U::PublicRow> rows;
    std::vector<U::Token> classified,metadata;
    unsigned currents=0,nexts=0;
    U::EndpointPtr endpoint;
    Rig(){
        expected.owner={"owned-session","owned-run",1};expected.target="test.fixture";expected.pid=123;expected.birth=456;
        expected.provider=11;expected.scene=12;expected.sceneGeneration=13;expected.observationGeneration=14;expected.authorityEpoch=16;expected.privacyEpoch=17;
        expected.geometry={100,200,15};
        expected.ready=expected.authorized=expected.unlocked=expected.foreground=expected.readOnlyNoActivation=
            expected.secureClassifier=expected.ordinaryApp=U::Proof::Verified;
        live=expected;
        classes={U::Classification::Public,U::Classification::Public};
        rows={{U::Role::Button,{10,10,20,20}},{U::Role::StaticText,{40,40,10,10}}};
        auto e=std::make_shared<U::Endpoint>();e->identity=expected.provider;
        e->current=[this](U::Context &out){++currents;out=live;return U::Code::OK;};
        e->next=[this](size_t i,U::Next &out){
            ++nexts;if(lateNext)time+=U::MaxDeadlineMs;
            if(i>=classes.size()){out={U::NextKind::End,0,complete?U::Proof::Verified:U::Proof::Unknown};return U::Code::OK;}
            out={U::NextKind::Entry,duplicate?100:uint64_t(100+i),U::Proof::Unknown};return U::Code::OK;
        };
        e->classify=[this](U::Token token,U::ClassificationProof &out){
            classified.push_back(token);const size_t i=size_t(token-100);assert(i<classes.size());
            out={classes[i],badProof?token+1:token,expected.observationGeneration,expected.authorityEpoch,expected.privacyEpoch};
            if(stopAfterClassify)stopped=U::Code::Cancelled;
            return U::Code::OK;
        };
        e->readPublic=[this](U::Token token,const U::ClassificationProof &proof,U::PublicRow &out){
            const size_t i=size_t(token-100);assert(i<classes.size());
            if(revokeBeforeRead)classes[i]=U::Classification::Secure;
            // The fixture models the required access-boundary revalidation.
            if(!U::publicProof(proof,token,live)||classes[i]!=U::Classification::Public)return U::Code::Unverified;
            metadata.push_back(token);if(readCode!=U::Code::OK)return readCode;
            assert(i<rows.size());out=rows[i];return U::Code::OK;
        };
        endpoint=e;
    }
    U::Stop stop(){return [this]{return stopped;};}
    U::Clock clock(){return [this]{return time;};}
    U::CaptureResult capture(){return U::capture(expected,endpoint,stop(),clock());}
    U::HitVerifier hit(U::Token token=100,U::Proof proof=U::Proof::Verified){
        return [this,token,proof](U::Point,U::HitProof &out){out={proof,token,live};return U::Code::OK;};
    }
    U::InputVerifier input(U::Proof mapping=U::Proof::Verified){
        return [this,mapping](U::Point p,U::InputProof &out){out={U::Proof::Verified,mapping,live,p,21,22,23};return U::Code::OK;};
    }
};
static U::Selector button(){return {U::Role::Button,false,{}};}
static U::Selector image(){return {U::Role::Image,false,{}};}

static void legacySelectorCases(){
    namespace C=TLinkJSSDK::UISelectorCompat;
    Rig r;auto captured=r.capture();assert(captured.code==U::Code::OK);
    const auto s=captured.snapshot;
    auto named=[&](size_t i,const std::string &label){
        C::Descriptor d;d.context=r.expected;
        d.proof={U::Classification::Public,s->internalToken(i),r.expected.observationGeneration,r.expected.authorityEpoch,r.expected.privacyEpoch};
        d.visible=U::Proof::Verified;d.clickable=i==0?U::Proof::Verified:U::Proof::Denied;
        d.label={true,label};d.value={true,""};d.identifier={true,"public.id"};
        return d;
    };
    auto a=named(0,"Run"),b=named(1,"Other");
    C::Selector q;q.text="Run";q.mode=C::Mode::Exact;
    auto compare=[&](C::Criterion c,const std::string &v){return v==(c==C::Criterion::Text?q.text:q.identifier);};
    auto query=[&](const std::vector<C::Descriptor> &d){return C::find(s,r.expected,r.endpoint,q,d,compare,r.stop(),r.clock());};
    const auto checks=r.currents;auto out=query({a,b});assert(r.currents-checks==2);
    assert(out.code==U::Code::OK&&out.state==C::State::Present&&out.selectedRow==0&&out.matchCount==1&&out.countComplete);
    assert(C::wait(out,false).satisfied&&!C::wait(out,true).satisfied);
    q.text="Never";out=query({a,b});assert(out.state==C::State::AbsentInCompleteScope&&out.countComplete&&C::wait(out,true).satisfied);
    b.value={};out=query({a,b});assert(out.state==C::State::Unknown&&!out.countComplete&&!C::wait(out,true).satisfied);
    assert(query({a}).state==C::State::Unknown);
    q.text="Run";out=query({a,b});assert(out.state==C::State::Present&&!out.countComplete&&out.selectedRow==U::MaxRows);
    auto wrong=a;wrong.proof.classification=U::Classification::Secure;
    assert(query({wrong}).code==U::Code::Unverified);wrong=a;wrong.context.owner.generation++;
    assert(query({wrong}).code==U::Code::Unverified);wrong=a;wrong.proof.token=999;
    assert(query({wrong}).code==U::Code::Unverified);assert(query({a,a}).code==U::Code::Unverified);
    wrong=a;wrong.label={true,std::string(513,'x')};assert(query({wrong}).code==U::Code::InvalidArgument);
    q.text=std::string("a\0b",3);assert(query({a,b}).code==U::Code::InvalidArgument);
    q.text="Run";q.index=1;b.label={true,"Run"};b.value={true,""};
    out=query({a,b});assert(out.countComplete&&out.selectedRow==1&&out.matchCount==2);
    a.label={};a.value={};out=query({a,b});assert(out.state==C::State::Unknown&&!out.countComplete&&out.selectedRow==U::MaxRows);
    q.index=0;a=named(0,"Run");q.clickableOnly=true;out=query({a,b});assert(out.selectedRow==0&&out.matchCount==1&&out.countComplete);
    q.clickableOnly=false;
    unsigned calls=0;
    out=C::find(s,r.expected,r.endpoint,q,{a,b},[&](C::Criterion,const std::string &){++calls;r.stopped=U::Code::Cancelled;return true;},r.stop(),r.clock());
    assert(out.code==U::Code::Cancelled&&out.selectedRow==U::MaxRows&&calls==1);
    r.stopped=U::Code::OK;
    out=C::find(s,r.expected,r.endpoint,q,{a,b},[&](C::Criterion,const std::string &){r.live.privacyEpoch++;return true;},r.stop(),r.clock());
    assert(out.code==U::Code::ContextChanged&&out.selectedRow==U::MaxRows&&!out.snapshot);
}

int main(){
    legacySelectorCases();
    {
        Rig r;r.expected.scope=U::Scope::ForegroundProcess;r.expected.scene=r.expected.sceneGeneration=0;r.live=r.expected;
        const auto read=r.capture();assert(read.code==U::Code::OK&&read.snapshot);
        r.time+=U::SnapshotTTLms+1;
        assert(U::find(read.snapshot,r.expected,r.endpoint,button(),r.stop(),r.clock()).code==U::Code::OK);
        assert(!U::proveTap(read.snapshot,r.expected,r.endpoint,{11,11},r.hit(),r.input(),[]{return U::Code::OK;},r.stop(),r.clock()).admitted);
        r.time+=U::MaxDeadlineMs;
        assert(U::find(read.snapshot,r.expected,r.endpoint,button(),r.stop(),r.clock()).code==U::Code::Expired);
    }
    {
        Rig r;const auto result=r.capture();assert(result.code==U::Code::OK&&result.snapshot&&result.snapshot->complete());
        const auto s=result.snapshot;assert(s->rows().size()==2&&s->scanned()==2&&!s->excluded()&&!s->truncated());
        assert(r.metadata.size()==2&&r.classified==r.metadata);
        const auto found=U::find(s,r.expected,r.endpoint,button(),r.stop(),r.clock());
        assert(found.state==U::MatchState::Candidate&&found.indexes.size()==1&&found.indexes[0]==0);
        const auto absent=U::waitElement(s,r.expected,r.endpoint,image(),true,r.stop(),r.clock());
        assert(absent.satisfied&&absent.state==U::WaitState::AbsentInCompletePublicScope);
        assert(U::waitElement(s,r.expected,r.endpoint,button(),false,r.stop(),r.clock()).satisfied);
        assert(U::at(s,r.expected,r.endpoint,{11,11},r.stop(),r.clock()).state==U::MatchState::Candidate);
        unsigned licensing=0,hitCalls=0;
        const auto admitted=U::proveTap(s,r.expected,r.endpoint,{11,11},[&](U::Point p,U::HitProof &h){
            ++hitCalls;return r.hit()(p,h);
        },r.input(),[&]{++licensing;return U::Code::OK;},r.stop(),r.clock());
        assert(admitted.code==U::Code::OK&&admitted.admitted&&!admitted.dispatched&&licensing==2&&hitCalls==1);
        const auto unverified=U::proveTap(s,r.expected,r.endpoint,{11,11},r.hit(100,U::Proof::Unknown),r.input(),[]{return U::Code::OK;},r.stop(),r.clock());
        assert(!unverified.admitted&&!unverified.dispatched&&unverified.code==U::Code::Unverified);
        assert(!U::proveTap(s,r.expected,r.endpoint,{11,11},r.hit(101),r.input(),[]{return U::Code::OK;},r.stop(),r.clock()).admitted);
        assert(!U::proveTap(s,r.expected,r.endpoint,{11,11},r.hit(),r.input(),[]{return U::Code::PermissionDenied;},r.stop(),r.clock()).admitted);
        r.time+=U::SnapshotTTLms+1;
        assert(U::find(s,r.expected,r.endpoint,button(),r.stop(),r.clock()).code==U::Code::Expired);
    }
    {
        Rig r;r.classes={U::Classification::Secure,U::Classification::Private,U::Classification::Unknown,U::Classification::Public};
        r.rows.resize(4);r.rows[3]={U::Role::Button,{1,1,2,2}};
        const auto result=r.capture();assert(result.code==U::Code::OK&&result.snapshot&&!result.snapshot->complete());
        assert(result.snapshot->rows().size()==1&&result.snapshot->excluded()==3&&r.metadata.size()==1&&r.metadata[0]==103);
        const auto wait=U::waitElement(result.snapshot,r.expected,r.endpoint,image(),true,r.stop(),r.clock());
        assert(wait.code==U::Code::OK&&!wait.satisfied&&wait.state==U::WaitState::Unknown);
        assert(U::waitElement(result.snapshot,r.expected,r.endpoint,button(),false,r.stop(),r.clock()).satisfied);
        assert(!U::proveTap(result.snapshot,r.expected,r.endpoint,{1,1},r.hit(),r.input(),[]{return U::Code::OK;},r.stop(),r.clock()).admitted);
    }
    {Rig r;r.complete=false;auto s=r.capture().snapshot;assert(s&&!s->complete()&&!U::waitElement(s,r.expected,r.endpoint,image(),true,r.stop(),r.clock()).satisfied);}
    {Rig r;r.classes.assign(U::MaxScanned,U::Classification::Private);r.rows.clear();auto s=r.capture().snapshot;
        assert(s&&s->scanned()==U::MaxScanned&&s->truncated()&&!s->complete()&&r.metadata.empty()&&r.nexts==U::MaxScanned);}
    {Rig r;r.classes.assign(U::MaxRows+1,U::Classification::Public);r.rows.assign(U::MaxRows+1,{U::Role::Image,{0,0,1,1}});auto s=r.capture().snapshot;
        assert(s&&s->rows().size()==U::MaxRows&&s->truncated()&&!s->complete()&&r.metadata.size()==U::MaxRows);}
    {Rig r;r.rows[0].rect.width=std::numeric_limits<double>::infinity();auto s=r.capture().snapshot;assert(s&&!s->complete()&&s->rejected()==1&&s->rows().size()==1);}
    {Rig r;r.rows[1].rect=r.rows[0].rect;auto s=r.capture().snapshot;assert(s);
        assert(U::at(s,r.expected,r.endpoint,{11,11},r.stop(),r.clock()).state==U::MatchState::Ambiguous);
        assert(U::proveTap(s,r.expected,r.endpoint,{11,11},r.hit(),r.input(),[]{return U::Code::OK;},r.stop(),r.clock()).code==U::Code::Ambiguous);}
    {Rig r;r.expected.authorized=U::Proof::Unknown;assert(r.capture().code==U::Code::PermissionDenied&&!r.currents&&!r.nexts);}
    {Rig r;r.expected.secureClassifier=U::Proof::Unknown;assert(r.capture().code==U::Code::Unsupported&&!r.currents&&!r.nexts);}
    {Rig r;r.expected.ordinaryApp=U::Proof::Unknown;assert(r.capture().code==U::Code::PermissionDenied&&!r.currents);}
    {Rig r;r.expected.readOnlyNoActivation=U::Proof::Unknown;assert(r.capture().code==U::Code::Unsupported&&!r.currents);}
    {Rig r;r.live.owner.generation++;assert(r.capture().code==U::Code::OwnerMismatch&&!r.nexts);}
    {Rig r;r.live.sceneGeneration++;assert(r.capture().code==U::Code::ContextChanged&&!r.nexts);}
    {Rig r;r.live.owner.session="other-session";assert(r.capture().code==U::Code::OwnerMismatch&&!r.nexts);}
    {Rig r;r.live.authorityEpoch++;assert(r.capture().code==U::Code::ContextChanged&&!r.nexts);}
    {Rig r;auto snapshot=r.capture().snapshot;r.live.privacyEpoch++;assert(U::find(snapshot,r.expected,r.endpoint,button(),r.stop(),r.clock()).code==U::Code::ContextChanged);}
    {Rig r;auto replacement=std::make_shared<U::Endpoint>(*r.endpoint);++r.expected.privacyEpoch;r.live=r.expected;
        // The old classifier proof is stale even though the app and role are unchanged.
        replacement->classify=[&](U::Token token,U::ClassificationProof &out){out={U::Classification::Public,token,r.expected.observationGeneration,r.expected.authorityEpoch,r.expected.privacyEpoch-1};return U::Code::OK;};
        assert(U::capture(r.expected,replacement,r.stop(),r.clock()).code==U::Code::Unverified&&r.metadata.empty());}
    {Rig r;auto s=r.capture().snapshot;r.live.geometry.generation++;assert(U::find(s,r.expected,r.endpoint,button(),r.stop(),r.clock()).code==U::Code::ContextChanged);}
    {Rig r;auto s=r.capture().snapshot;r.live.birth++;assert(U::at(s,r.expected,r.endpoint,{11,11},r.stop(),r.clock()).code==U::Code::ContextChanged);}
    {Rig r;r.stopAfterClassify=true;assert(r.capture().code==U::Code::Cancelled&&r.metadata.empty());}
    {Rig r;r.badProof=true;assert(r.capture().code==U::Code::Unverified&&r.metadata.empty());}
    {Rig r;r.revokeBeforeRead=true;assert(r.capture().code==U::Code::Unverified&&r.metadata.empty());}
    {Rig r;r.readCode=U::Code::BackendUnavailable;auto got=r.capture();assert(got.code==U::Code::BackendUnavailable&&!got.snapshot);}
    {Rig r;r.lateNext=true;auto got=r.capture();assert(got.code==U::Code::Timeout&&!got.snapshot&&r.metadata.empty());}
    {Rig r;r.duplicate=true;auto got=r.capture();assert(got.code==U::Code::BackendUnavailable&&!got.snapshot);}
    {Rig r;auto s=r.capture().snapshot;const auto initial=r.metadata.size();
        const auto result=U::proveTap(s,r.expected,r.endpoint,{11,11},[&](U::Point,U::HitProof &out){
            out={U::Proof::Verified,100,r.live};r.classes[0]=U::Classification::Secure;return U::Code::OK;
        },r.input(),[]{return U::Code::OK;},r.stop(),r.clock());
        assert(result.code==U::Code::Unverified&&!result.admitted&&!result.dispatched&&r.metadata.size()==initial+1);}
    {Rig r;auto s=r.capture().snapshot;unsigned gates=0;
        const auto result=U::proveTap(s,r.expected,r.endpoint,{11,11},r.hit(),r.input(),[&]{return ++gates==1?U::Code::OK:U::Code::PermissionDenied;},r.stop(),r.clock());
        assert(result.code==U::Code::PermissionDenied&&!result.admitted&&!result.dispatched);}
    {Rig r;auto snapshot=r.capture().snapshot;
        auto noMapping=U::proveTap(snapshot,r.expected,r.endpoint,{11,11},r.hit(),r.input(U::Proof::Unknown),[]{return U::Code::OK;},r.stop(),r.clock());
        assert(noMapping.code==U::Code::Unverified&&!noMapping.admitted&&!noMapping.dispatched);
        unsigned probes=0;auto drift=U::proveTap(snapshot,r.expected,r.endpoint,{11,11},r.hit(),[&](U::Point p,U::InputProof &out){
            auto code=r.input()(p,out);if(++probes==2)++out.driverGeneration;return code;
        },[]{return U::Code::OK;},r.stop(),r.clock());
        assert(drift.code==U::Code::ContextChanged&&!drift.admitted&&!drift.dispatched&&probes==2);
        assert(U::proveTap(snapshot,r.expected,r.endpoint,{11,11},r.hit(),{},[]{return U::Code::OK;},r.stop(),r.clock()).code==U::Code::Unsupported);}
    puts("UI readiness typed public-only observation, bounded immutable candidates, live proof, unknown absence and no effect PASS (synthetic provider).");
}
