#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace TLinkJSSDK { namespace UIReady {
// Prerequisite model only. Never discovers, enables or calls a real AX
// service. No production provider/install/registration exists here.
constexpr size_t MaxRows=128,MaxScanned=512;
constexpr uint64_t MaxDeadlineMs=5000,SnapshotTTLms=1000;
enum class Code {OK,InvalidArgument,Unsupported,PermissionDenied,OwnerMismatch,ContextChanged,Cancelled,
    Timeout,OutputLimit,BackendUnavailable,Expired,Unverified,Ambiguous};
enum class Proof {Unknown,Denied,Verified};
enum class Classification {Unknown,Secure,Private,Public,OutsidePublicRoles};
enum class Role {Invalid,Element,Button,Link,Image,Heading,Adjustable,SearchField,StaticText};
inline const char *roleName(Role role){
    switch(role){
        case Role::Element:return "element";case Role::Button:return "button";case Role::Link:return "link";
        case Role::Image:return "image";case Role::Heading:return "heading";case Role::Adjustable:return "adjustable";
        case Role::SearchField:return "search_field";case Role::StaticText:return "text";default:return nullptr;
    }
}
struct Point {double x=0,y=0;};
struct Rect {double x=0,y=0,width=0,height=0;};
struct Geometry {double width=0,height=0;uint64_t generation=0;};
inline bool validGeometry(const Geometry &g){
    return g.generation&&std::isfinite(g.width)&&std::isfinite(g.height)&&g.width>0&&g.height>0&&g.width<=16384&&g.height<=16384;
}
inline bool validPoint(Point p,const Geometry &g){
    return validGeometry(g)&&std::isfinite(p.x)&&std::isfinite(p.y)&&p.x>=0&&p.y>=0&&p.x<g.width&&p.y<g.height;
}
inline bool validRect(Rect r,const Geometry &g){
    return validGeometry(g)&&std::isfinite(r.x)&&std::isfinite(r.y)&&std::isfinite(r.width)&&std::isfinite(r.height)&&
        r.x>=0&&r.y>=0&&r.width>0&&r.height>0&&r.x<=g.width&&r.y<=g.height&&r.width<=g.width-r.x&&r.height<=g.height-r.y;
}
// A finite nonnegative rectangle with no positive-area intersection is
// definitively outside the visible display. Partial overlap and malformed
// coordinates are not exclusion evidence.
inline bool outsideVisible(Rect r,const Geometry &g){
    if(!validGeometry(g)||!std::isfinite(r.x)||!std::isfinite(r.y)||
        !std::isfinite(r.width)||!std::isfinite(r.height)||r.width<0||r.height<0)return false;
    const double right=r.x+r.width,bottom=r.y+r.height;
    if(!std::isfinite(right)||!std::isfinite(bottom))return false;
    return r.width==0||r.height==0||right<=0||bottom<=0||r.x>=g.width||r.y>=g.height;
}
inline bool sameRect(Rect a,Rect b){return a.x==b.x&&a.y==b.y&&a.width==b.width&&a.height==b.height;}
inline bool contains(Rect r,Point p){return p.x>=r.x&&p.y>=r.y&&p.x<r.x+r.width&&p.y<r.y+r.height;}
inline bool validName(const std::string &name,size_t cap){
    if(name.empty()||name.size()>cap)return false;
    for(unsigned char c:name)if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='.'||c=='-'||c=='_'))return false;
    return true;
}
struct Owner {std::string session,run;uint64_t generation=0;};
inline bool validOwner(const Owner &o){return validName(o.session,96)&&validName(o.run,96)&&o.generation;}
inline bool sameOwner(const Owner &a,const Owner &b){return validOwner(a)&&validOwner(b)&&a.session==b.session&&a.run==b.run&&a.generation==b.generation;}
// All identity and readiness values below are trusted native evidence, never
// supplied by a script nor exported. A numeric token isn't permission proof.
enum class Scope {Scene,ForegroundProcess};
struct Context {
    Owner owner;
    std::string target;
    int64_t pid=0;
    uint64_t birth=0,provider=0,scene=0,sceneGeneration=0,observationGeneration=0,authorityEpoch=0,privacyEpoch=0;
    Geometry geometry;
    Proof ready=Proof::Unknown,authorized=Proof::Unknown,unlocked=Proof::Unknown,foreground=Proof::Unknown,
        readOnlyNoActivation=Proof::Unknown,secureClassifier=Proof::Unknown,ordinaryApp=Proof::Unknown;
    Scope scope=Scope::Scene;
};
inline bool identity(const Context &c){
    return validOwner(c.owner)&&validName(c.target,255)&&c.target.front()!='.'&&c.target.back()!='.'&&
        c.target.find("..")==std::string::npos&&c.target!="com.apple.springboard"&&
        c.pid>0&&c.pid<=INT32_MAX&&c.birth&&c.provider&&
        ((c.scope==Scope::Scene&&c.scene&&c.sceneGeneration)||(c.scope==Scope::ForegroundProcess&&!c.scene&&!c.sceneGeneration))&&
        c.observationGeneration&&
        c.authorityEpoch&&c.privacyEpoch&&validGeometry(c.geometry);
}
inline Code readiness(const Context &c){
    if(!identity(c))return validOwner(c.owner)?Code::ContextChanged:Code::OwnerMismatch;
    if(c.authorized!=Proof::Verified||c.unlocked!=Proof::Verified||c.ordinaryApp!=Proof::Verified)return Code::PermissionDenied;
    if(c.foreground!=Proof::Verified)return Code::ContextChanged;
    if(c.ready!=Proof::Verified||c.readOnlyNoActivation!=Proof::Verified||c.secureClassifier!=Proof::Verified)return Code::Unsupported;
    return Code::OK;
}
inline bool sameContext(const Context &a,const Context &b){
    return readiness(a)==Code::OK&&readiness(b)==Code::OK&&sameOwner(a.owner,b.owner)&&a.target==b.target&&
        a.pid==b.pid&&a.birth==b.birth&&a.provider==b.provider&&a.scope==b.scope&&a.scene==b.scene&&a.sceneGeneration==b.sceneGeneration&&
        a.observationGeneration==b.observationGeneration&&a.authorityEpoch==b.authorityEpoch&&a.privacyEpoch==b.privacyEpoch&&
        a.geometry.generation==b.geometry.generation&&
        a.geometry.width==b.geometry.width&&a.geometry.height==b.geometry.height;
}
using Stop=std::function<Code()>;
using Clock=std::function<uint64_t()>;
using Token=uint64_t; // Native opaque candidate; no metadata, never exported.
enum class NextKind {Entry,End};
struct Next {NextKind kind=NextKind::End;Token token=0;Proof complete=Proof::Unknown;};
enum class ClassificationIssue {None,TraitUnavailable,UnrecognizedTrait,AmbiguousRole,KeypadUnverified};
struct ClassificationProof {
    Classification classification=Classification::Unknown;
    Token token=0;
    uint64_t generation=0,authorityEpoch=0,privacyEpoch=0;
    ClassificationIssue issue=ClassificationIssue::None;
};
inline bool boundClassification(const ClassificationProof &proof,Token token,const Context &context){
    return token&&proof.token==token&&proof.generation==context.observationGeneration&&
        proof.authorityEpoch==context.authorityEpoch&&proof.privacyEpoch==context.privacyEpoch;
}
inline bool excludedClass(Classification c){
    return c==Classification::Secure||c==Classification::Private||c==Classification::OutsidePublicRoles;
}
inline bool publicProof(const ClassificationProof &proof,Token token,const Context &context){
    return proof.classification==Classification::Public&&boundClassification(proof,token,context);
}
struct PublicRow {Role role=Role::Invalid;Rect rect;};
inline bool validRow(const PublicRow &r,const Geometry &g){return roleName(r.role)&&validRect(r.rect,g);}
struct Endpoint {
    uint64_t identity=0;
    // Provider explicitly defines its enumeration as public-control scope;
    // definitively excluded private/secure rows are outside that scope.
    // Unknown, stale, invalid geometry and incomplete source still block absence.
    bool publicEnumeration=false;
    std::function<Code(bool &)> confirmPublicEnumeration;
    std::function<Code(Context &)> current;
    std::function<Code(size_t,Next &)> next;
    std::function<Code(Token,ClassificationProof &)> classify;
    // Must have no text/value/identifier/private-attribute reads. Called only
    // after a definite Public proof for the exact token/generation. The
    // trusted provider must reject a stale/revoked proof at its access
    // boundary BEFORE any metadata read (the two callbacks are not atomic).
    std::function<Code(Token,const ClassificationProof &,PublicRow &)> readPublic;
};
using EndpointPtr=std::shared_ptr<const Endpoint>;
class Guard {
    const Context &expected_;
    const EndpointPtr endpoint_;
    const Stop &stop_;const Clock &clock_;
    uint64_t start_=0,previous_=0;
    Code latched_=Code::OK;
    Code local(){
        if(latched_!=Code::OK)return latched_;
        if(!stop_||!clock_)return latched_=Code::Cancelled;
        Code code=stop_();if(code!=Code::OK)return latched_=code;
        uint64_t now=clock_();
        if(now<previous_)return latched_=Code::BackendUnavailable;
        previous_=now;
        if(now-start_>=MaxDeadlineMs)return latched_=Code::Timeout;
        return Code::OK;
    }
public:
    Guard(const Context &expected,const EndpointPtr &endpoint,const Stop &stop,const Clock &clock):
        expected_(expected),endpoint_(endpoint),stop_(stop),clock_(clock){
        if(clock_)start_=previous_=clock_();
    }
    uint64_t now()const{return previous_;}
    uint64_t started()const{return start_;}
    Code check(){
        Code code=readiness(expected_);if(code!=Code::OK)return latched_=code;
        if(!endpoint_||!endpoint_->identity||endpoint_->identity!=expected_.provider||!endpoint_->current||
            !endpoint_->next||!endpoint_->classify||!endpoint_->readPublic)return latched_=Code::Unsupported;
        code=local();if(code!=Code::OK)return code;
        Context observed;
        code=endpoint_->current(observed);if(code!=Code::OK)return latched_=code;
        if(!sameOwner(observed.owner,expected_.owner))return latched_=Code::OwnerMismatch;
        code=readiness(observed);if(code!=Code::OK)return latched_=code;
        if(!sameContext(expected_,observed))return latched_=Code::ContextChanged;
        return local();
    }
};
// Bounded qualitative reasons only. Never expose excluded/private counts,
// native trait masks, tokens, metadata, or raw native errors.
enum class Coverage : uint32_t {Source=1,Classification=2,Geometry=4,ExclusionChanged=8,MembershipChanged=16,Bound=32,Witness=64,
    TraitUnavailable=128,UnrecognizedTrait=256,AmbiguousRole=512,KeypadUnverified=1024};
inline uint32_t coverageBit(Coverage reason){return static_cast<uint32_t>(reason);}
class Snapshot {
    Context context_;
    EndpointPtr endpoint_;
    std::vector<PublicRow> rows_;
    std::vector<Token> tokens_;
    uint64_t started_=0,completed_=0;
    size_t scanned_=0,excluded_=0,rejected_=0;
    bool complete_=false,truncated_=false;
    uint32_t coverage_=0;
    Snapshot(Context context,EndpointPtr endpoint,std::vector<PublicRow> rows,std::vector<Token> tokens,
        uint64_t started,uint64_t completed,size_t scanned,size_t excluded,size_t rejected,bool complete,bool truncated,uint32_t coverage):
        context_(std::move(context)),endpoint_(std::move(endpoint)),rows_(std::move(rows)),tokens_(std::move(tokens)),
        started_(started),completed_(completed),scanned_(scanned),excluded_(excluded),rejected_(rejected),complete_(complete),truncated_(truncated),coverage_(coverage){}
    friend struct CaptureAccess;
public:
    const std::vector<PublicRow> &rows()const{return rows_;}
    size_t scanned()const{return scanned_;}
    size_t excluded()const{return excluded_;}
    size_t rejected()const{return rejected_;}
    bool complete()const{return complete_;}
    bool truncated()const{return truncated_;}
    uint32_t coverage()const{return coverage_;}
    // Native-only exact rejoin; never use these accessors to serialize identity.
    bool ownerMatches(const Owner &owner)const{return sameOwner(context_.owner,owner);}
    bool matches(const Context &context,const EndpointPtr &endpoint)const{return endpoint==endpoint_&&sameContext(context_,context);}
    bool fresh(uint64_t now)const{
        // Foreground-process observations are explicitly non-atomic, read-only
        // and never reused across requests. Their live rejoined read window is
        // the existing 5s absolute ceiling, not the scene/effect 1s TTL.
        const auto limit=context_.scope==Scope::ForegroundProcess?MaxDeadlineMs:SnapshotTTLms;
        return now>=completed_&&completed_>=started_&&now-started_<=limit;
    }
    bool freshForEffect(uint64_t now)const{return now>=completed_&&completed_>=started_&&now-started_<=SnapshotTTLms;}
    Token internalToken(size_t row)const{return row<tokens_.size()?tokens_[row]:0;}
};
using SnapshotPtr=std::shared_ptr<const Snapshot>;
struct CaptureResult {Code code=Code::BackendUnavailable;SnapshotPtr snapshot;};
// Optional read-only visitor sees only a verified public row, never a
// private token. A requested early stop always publishes an incomplete
// snapshot; it cannot establish absence, ordinal or effect admission.
using PublicVisit=std::function<Code(Token,const ClassificationProof &,const PublicRow &,bool &)>;
struct CaptureAccess {
    static CaptureResult run(const Context &expected,const EndpointPtr &endpoint,const Stop &stop,const Clock &clock,
        const PublicVisit &visit={}){
        try{
            Guard guard(expected,endpoint,stop,clock);
            Code code=guard.check();if(code!=Code::OK)return {code,{}};
            std::vector<PublicRow> rows;std::vector<Token> tokens;std::set<Token> seen;
            std::vector<Token> verifiedExclusions;
            std::vector<std::pair<Token,PublicRow>> invisible;
            uint32_t diagnostics=0;
            const auto mark=[&](Coverage reason){diagnostics|=coverageBit(reason);};
            size_t scanned=0,excluded=0,rejected=0;bool complete=false,truncated=false,uncertainExclusion=false;
            while(scanned<MaxScanned){
                code=guard.check();if(code!=Code::OK)return {code,{}};
                Next next;code=endpoint->next(scanned,next);
                if(code!=Code::OK)return {code,{}};
                code=guard.check();if(code!=Code::OK)return {code,{}};
                if(next.kind==NextKind::End){
                    if(next.token)return {Code::BackendUnavailable,{}};
                    complete=next.complete==Proof::Verified;if(!complete)mark(Coverage::Source);break;
                }
                if(next.kind!=NextKind::Entry||!next.token||!seen.insert(next.token).second)return {Code::BackendUnavailable,{}};
                ++scanned;
                ClassificationProof classification;
                code=endpoint->classify(next.token,classification);
                if(code!=Code::OK)return {code,{}};
                code=guard.check();if(code!=Code::OK)return {code,{}};
                // Important: never query even geometry of secure/private/unknown.
                if(classification.classification!=Classification::Public){
                    ++excluded;
                    const bool definitelyOutside=expected.scope==Scope::ForegroundProcess&&endpoint->publicEnumeration&&
                        boundClassification(classification,next.token,expected)&&
                        excludedClass(classification.classification);
                    if(!definitelyOutside){
                        uncertainExclusion=true;mark(Coverage::Classification);
                        // Only fixed provider-defined diagnostic categories.
                        if(boundClassification(classification,next.token,expected)){
                            if(classification.issue==ClassificationIssue::TraitUnavailable)mark(Coverage::TraitUnavailable);
                            if(classification.issue==ClassificationIssue::UnrecognizedTrait)mark(Coverage::UnrecognizedTrait);
                            if(classification.issue==ClassificationIssue::AmbiguousRole)mark(Coverage::AmbiguousRole);
                            if(classification.issue==ClassificationIssue::KeypadUnverified)mark(Coverage::KeypadUnverified);
                        }
                    }
                    else verifiedExclusions.push_back(next.token);
                    continue;
                }
                if(!publicProof(classification,next.token,expected))return {Code::Unverified,{}};
                if(rows.size()==MaxRows){truncated=true;mark(Coverage::Bound);break;}
                PublicRow row;code=endpoint->readPublic(next.token,classification,row);
                if(code!=Code::OK)return {code,{}};
                code=guard.check();if(code!=Code::OK)return {code,{}};
                // Only a known finite wholly invisible public rectangle can be
                // excluded from this explicitly visible native enumeration.
                // Re-read its classification and geometry before completion.
                if(expected.scope==Scope::ForegroundProcess&&endpoint->publicEnumeration&&
                    roleName(row.role)&&outsideVisible(row.rect,expected.geometry)){
                    ++excluded;invisible.emplace_back(next.token,row);continue;
                }
                if(!validRow(row,expected.geometry)){++rejected;mark(Coverage::Geometry);continue;}
                rows.push_back(row);tokens.push_back(next.token);
                if(visit){
                    bool early=false;
                    code=visit(next.token,classification,row,early);if(code!=Code::OK)return {code,{}};
                    code=guard.check();if(code!=Code::OK)return {code,{}};
                    if(early){truncated=true;mark(Coverage::Witness);break;}
                }
            }
            if(scanned==MaxScanned){truncated=true;mark(Coverage::Bound);}
            complete=complete&&!uncertainExclusion&&!rejected&&!truncated;
            // A completed native public scope needs a second membership
            // observation, and excluded tokens must still be non-public.
            // Reclassification never reads attributes beyond traits.
            if(complete&&endpoint->publicEnumeration){
                for(const Token token:verifiedExclusions){
                    ClassificationProof fresh;
                    code=endpoint->classify(token,fresh);if(code!=Code::OK)return {code,{}};
                    code=guard.check();if(code!=Code::OK)return {code,{}};
                    if(!boundClassification(fresh,token,expected)||
                        !excludedClass(fresh.classification)){
                        complete=false;mark(Coverage::ExclusionChanged);break;
                    }
                }
                for(const auto &entry:invisible){
                    if(!complete)break;
                    ClassificationProof fresh;
                    code=endpoint->classify(entry.first,fresh);if(code!=Code::OK)return {code,{}};
                    code=guard.check();if(code!=Code::OK)return {code,{}};
                    if(!publicProof(fresh,entry.first,expected)){
                        complete=false;mark(Coverage::ExclusionChanged);break;
                    }
                    PublicRow row;
                    code=endpoint->readPublic(entry.first,fresh,row);if(code!=Code::OK)return {code,{}};
                    code=guard.check();if(code!=Code::OK)return {code,{}};
                    if(row.role!=entry.second.role||!sameRect(row.rect,entry.second.rect)||
                        !outsideVisible(row.rect,expected.geometry)){
                        complete=false;mark(Coverage::ExclusionChanged);break;
                    }
                }
                bool sameList=false;
                if(complete&&endpoint->confirmPublicEnumeration){
                    code=endpoint->confirmPublicEnumeration(sameList);if(code!=Code::OK)return {code,{}};
                    code=guard.check();if(code!=Code::OK)return {code,{}};
                }
                if(complete&&!sameList)mark(Coverage::MembershipChanged);
                complete=complete&&sameList;
            }
            code=guard.check();if(code!=Code::OK)return {code,{}};
            SnapshotPtr snapshot(new Snapshot(expected,endpoint,std::move(rows),std::move(tokens),guard.started(),guard.now(),
                scanned,excluded,rejected,complete,truncated,diagnostics));
            return {Code::OK,std::move(snapshot)};
        }catch(...){return {Code::BackendUnavailable,{}};}
    }
};
inline CaptureResult capture(const Context &expected,const EndpointPtr &endpoint,const Stop &stop,const Clock &clock,
    const PublicVisit &visit={}){
    return CaptureAccess::run(expected,endpoint,stop,clock,visit);
}
inline Code rejoin(const SnapshotPtr &snapshot,const Context &expected,const EndpointPtr &endpoint,Guard &guard){
    if(!snapshot)return Code::InvalidArgument;
    if(!snapshot->ownerMatches(expected.owner))return Code::OwnerMismatch;
    if(!snapshot->matches(expected,endpoint))return Code::ContextChanged;
    const Code code=guard.check();if(code!=Code::OK)return code;
    return snapshot->fresh(guard.now())?Code::OK:Code::Expired;
}
struct Selector {Role role=Role::Invalid;bool exactRect=false;Rect rect;};
enum class MatchState {Unknown,NoCandidate,Candidate,Ambiguous};
struct Match {Code code=Code::BackendUnavailable;MatchState state=MatchState::Unknown;std::vector<size_t> indexes;};
template<class Predicate>
Match evaluate(const SnapshotPtr &snapshot,const Context &expected,const EndpointPtr &endpoint,
    const Stop &stop,const Clock &clock,Predicate predicate){
    try{
        Guard guard(expected,endpoint,stop,clock);Code code=rejoin(snapshot,expected,endpoint,guard);
        if(code!=Code::OK)return {code,MatchState::Unknown,{}};
        Match result;result.code=Code::OK;
        for(size_t i=0;i<snapshot->rows().size();++i)if(predicate(snapshot->rows()[i]))result.indexes.push_back(i);
        code=rejoin(snapshot,expected,endpoint,guard);if(code!=Code::OK)return {code,MatchState::Unknown,{}};
        result.state=result.indexes.empty()?(snapshot->complete()?MatchState::NoCandidate:MatchState::Unknown):
            result.indexes.size()==1?MatchState::Candidate:MatchState::Ambiguous;
        return result;
    }catch(...){return {};}
}
inline Match find(const SnapshotPtr &snapshot,const Context &expected,const EndpointPtr &endpoint,const Selector &selector,
    const Stop &stop,const Clock &clock){
    if(!roleName(selector.role)||(selector.exactRect&&!validRect(selector.rect,expected.geometry)))return {Code::InvalidArgument,MatchState::Unknown,{}};
    return evaluate(snapshot,expected,endpoint,stop,clock,[&](const PublicRow &row){
        return row.role==selector.role&&(!selector.exactRect||sameRect(row.rect,selector.rect));
    });
}
inline Match at(const SnapshotPtr &snapshot,const Context &expected,const EndpointPtr &endpoint,Point point,
    const Stop &stop,const Clock &clock){
    if(!validPoint(point,expected.geometry))return {Code::InvalidArgument,MatchState::Unknown,{}};
    // Rect intersection is only a candidate; never a verified hit.
    return evaluate(snapshot,expected,endpoint,stop,clock,[&](const PublicRow &row){return contains(row.rect,point);});
}
enum class WaitState {Unknown,Present,AbsentInCompletePublicScope};
struct WaitResult {Code code=Code::BackendUnavailable;WaitState state=WaitState::Unknown;bool satisfied=false;};
inline WaitResult waitElement(const SnapshotPtr &snapshot,const Context &expected,const EndpointPtr &endpoint,const Selector &selector,
    bool gone,const Stop &stop,const Clock &clock){
    const Match match=find(snapshot,expected,endpoint,selector,stop,clock);
    if(match.code!=Code::OK)return {match.code,WaitState::Unknown,false};
    if(!match.indexes.empty())return {Code::OK,WaitState::Present,!gone};
    if(match.state==MatchState::NoCandidate)return {Code::OK,WaitState::AbsentInCompletePublicScope,gone};
    return {Code::OK,WaitState::Unknown,false}; // No hidden retry or absence inference.
}
// Independent live hit returns identity/proof only. It must not read
// metadata of an unexpected target to construct the hit receipt.
struct HitProof {Proof verified=Proof::Unknown;Token token=0;Context context;};
using HitVerifier=std::function<Code(Point,HitProof &)>;
// A geometric candidate or verified UI hit is not an input mapping. A future
// independently trusted typed input port must establish the exact binding,
// point, native driver generation and input raster evidence without an effect.
struct InputProof {
    Proof authorized=Proof::Unknown,mappingVerified=Proof::Unknown;
    Context context;
    Point uiPoint;
    uint64_t driverIdentity=0,driverGeneration=0,inputGeometryGeneration=0;
};
using InputVerifier=std::function<Code(Point,InputProof &)>;
inline bool validInputProof(const InputProof &proof,Point point,const Context &context){
    return proof.authorized==Proof::Verified&&proof.mappingVerified==Proof::Verified&&
        proof.driverIdentity&&proof.driverGeneration&&proof.inputGeometryGeneration&&sameContext(context,proof.context)&&
        point.x==proof.uiPoint.x&&point.y==proof.uiPoint.y;
}
inline bool sameInputProof(const InputProof &a,const InputProof &b){
    return validInputProof(a,b.uiPoint,b.context)&&validInputProof(b,a.uiPoint,a.context)&&
        a.driverIdentity==b.driverIdentity&&a.driverGeneration==b.driverGeneration&&a.inputGeometryGeneration==b.inputGeometryGeneration;
}
struct TapAdmission {Code code=Code::Unverified;bool admitted=false;bool dispatched=false;};
inline TapAdmission proveTap(const SnapshotPtr &snapshot,const Context &expected,const EndpointPtr &endpoint,Point point,
    const HitVerifier &verify,const InputVerifier &input,const Stop &licensedInput,const Stop &stop,const Clock &clock,
    const Stop &foregroundSceneBinding={}){
    try{
        if((expected.scope!=Scope::Scene&&!foregroundSceneBinding)||!verify||!input||!licensedInput)
            return {Code::Unsupported,false,false};
        if(!validPoint(point,expected.geometry))return {Code::InvalidArgument,false,false};
        Guard guard(expected,endpoint,stop,clock);
        Code code=rejoin(snapshot,expected,endpoint,guard);if(code!=Code::OK)return {code,false,false};
        if(!snapshot->complete())return {Code::Unverified,false,false};
        if(!snapshot->freshForEffect(guard.now()))return {Code::Expired,false,false};
        if(foregroundSceneBinding){
            code=foregroundSceneBinding();if(code!=Code::OK)return {code,false,false};
            code=rejoin(snapshot,expected,endpoint,guard);if(code!=Code::OK)return {code,false,false};
        }
        size_t selected=MaxRows;
        for(size_t i=0;i<snapshot->rows().size();++i)if(contains(snapshot->rows()[i].rect,point)){
            if(selected!=MaxRows)return {Code::Ambiguous,false,false};
            selected=i;
        }
        if(selected==MaxRows)return {Code::Unverified,false,false};
        code=licensedInput();if(code!=Code::OK)return {code,false,false};
        code=rejoin(snapshot,expected,endpoint,guard);if(code!=Code::OK)return {code,false,false};
        InputProof before;code=input(point,before);if(code!=Code::OK)return {code,false,false};
        code=rejoin(snapshot,expected,endpoint,guard);if(code!=Code::OK)return {code,false,false};
        if(!validInputProof(before,point,expected))return {Code::Unverified,false,false};
        const Token token=snapshot->internalToken(selected);
        // Reclassify before asking any live geometry. The verifier is a
        // separately trusted, independent (not rect-based) current hit proof.
        ClassificationProof classification;
        code=endpoint->classify(token,classification);if(code!=Code::OK)return {code,false,false};
        code=rejoin(snapshot,expected,endpoint,guard);if(code!=Code::OK)return {code,false,false};
        if(!publicProof(classification,token,expected))return {Code::Unverified,false,false};
        PublicRow current;code=endpoint->readPublic(token,classification,current);if(code!=Code::OK)return {code,false,false};
        code=rejoin(snapshot,expected,endpoint,guard);if(code!=Code::OK)return {code,false,false};
        const auto &row=snapshot->rows()[selected];
        if(!validRow(current,expected.geometry)||current.role!=row.role||!sameRect(current.rect,row.rect))return {Code::ContextChanged,false,false};
        HitProof hit;code=verify(point,hit);if(code!=Code::OK)return {code,false,false};
        code=rejoin(snapshot,expected,endpoint,guard);if(code!=Code::OK)return {code,false,false};
        if(hit.verified!=Proof::Verified||hit.token!=token||!sameContext(expected,hit.context))return {Code::Unverified,false,false};
        // The verified hit must still have public classification and the
        // exact current geometry. No metadata from an unexpected hit.
        classification={};code=endpoint->classify(token,classification);if(code!=Code::OK)return {code,false,false};
        code=rejoin(snapshot,expected,endpoint,guard);if(code!=Code::OK)return {code,false,false};
        if(!publicProof(classification,token,expected))return {Code::Unverified,false,false};
        current={};code=endpoint->readPublic(token,classification,current);if(code!=Code::OK)return {code,false,false};
        code=rejoin(snapshot,expected,endpoint,guard);if(code!=Code::OK)return {code,false,false};
        if(!validRow(current,expected.geometry)||current.role!=row.role||!sameRect(current.rect,row.rect))return {Code::ContextChanged,false,false};
        code=licensedInput();if(code!=Code::OK)return {code,false,false};
        code=rejoin(snapshot,expected,endpoint,guard);if(code!=Code::OK)return {code,false,false};
        InputProof after;code=input(point,after);if(code!=Code::OK)return {code,false,false};
        code=rejoin(snapshot,expected,endpoint,guard);if(code!=Code::OK)return {code,false,false};
        if(!validInputProof(after,point,expected)||!sameInputProof(before,after))return {Code::ContextChanged,false,false};
        if(foregroundSceneBinding){
            code=foregroundSceneBinding();if(code!=Code::OK)return {code,false,false};
            code=rejoin(snapshot,expected,endpoint,guard);if(code!=Code::OK)return {code,false,false};
        }
        if(!snapshot->freshForEffect(guard.now()))return {Code::Expired,false,false};
        // Readiness proof ONLY; there is no input driver or effect path.
        return {Code::OK,true,false};
    }catch(...){return {Code::BackendUnavailable,false,false};}
}
}}
