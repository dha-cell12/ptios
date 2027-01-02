#pragma once
#include "TLinkJSUISelectorCompatCore.h"
#include "TLinkJSTouchCore.h"
#include "TLinkJSCoordinateBasisCore.h"

namespace TLinkJSSDK { namespace UIBatch {
namespace U=UIReady;
namespace S=UISelectorCompat;
namespace T=Touch;
enum class Kind {Snapshot,Find,At,Tap,WaitElement,WaitElementGone};
struct Request {Kind kind=Kind::Snapshot;std::string bundle;S::Selector selector;U::Point point;};
struct Mapping {U::InputProof proof;T::Owner owner;T::Point touch;};
// The native driver explicitly declares its raster source. Independent
// UIKit basis probes and exact scale/extent equality establish only a
// coordinate observation, not a scene, physical hit or input authority.
struct RasterObservation {
    CoordinateBasis::Basis basis;
    double scale=0,width=0,height=0;
    uint64_t displayGeneration=0,driverGeneration=0;
    bool sourceVerified=false;
};
inline bool validRaster(const RasterObservation &r,const U::Context &context){
    return r.sourceVerified&&r.driverGeneration&&r.displayGeneration==context.geometry.generation&&
        CoordinateBasis::valid(r.basis)&&r.basis.ui.width==context.geometry.width&&r.basis.ui.height==context.geometry.height&&
        r.basis.fixed.width<=r.basis.fixed.height&&std::isfinite(r.scale)&&r.scale>=1&&r.scale<=8&&
        std::isfinite(r.width)&&std::isfinite(r.height)&&r.width>0&&r.height>0&&r.width<=9999&&r.height<=9999&&
        std::floor(r.width)==r.width&&std::floor(r.height)==r.height&&
        r.width==r.basis.fixed.width*r.scale&&r.height==r.basis.fixed.height*r.scale;
}
// Choose an integral UI point inside a positive-area element, never its
// exclusive right/bottom edge. The independent AX hit still decides.
inline bool integralUIHitPoint(U::Rect rect,U::Point &point){
    const auto axis=[](double origin,double extent){
        const double center=std::round(origin+extent/2);
        return center>=origin&&center<origin+extent?center:std::ceil(origin);
    };
    point={axis(rect.x,rect.width),axis(rect.y,rect.height)};
    return std::isfinite(point.x)&&std::isfinite(point.y)&&U::contains(rect,point);
}
inline bool exactRasterPoint(const RasterObservation &r,const U::Context &context,U::Point point,T::Point &out){
    if(!validRaster(r,context)||!U::validPoint(point,context.geometry))return false;
    const auto fixed=CoordinateBasis::transform({point.x,point.y},r.basis.ui,r.basis.turn);
    const double x=fixed.x*r.scale,y=fixed.y*r.scale;
    if(!std::isfinite(x)||!std::isfinite(y)||std::floor(x)!=x||std::floor(y)!=y||x<0||y<0||x>=r.width||y>=r.height)return false;
    out={x,y,Coordinate::Space::TouchPixels};return true;
}
// Native-only qualitative scene stages; no app/scene identifiers are boxed.
enum class SceneStage {NotAttempted,Unsupported,SpringBoard,MainDisplay,Target,SceneLookup,SceneIdentity,
    SceneValid,ClientPID,Settings,Foreground,Background,Orientation,Display,Frame,Changed,Exception,Verified};
inline const char *sceneStageName(SceneStage s){
    switch(s){
        case SceneStage::NotAttempted:return "not_attempted";case SceneStage::Unsupported:return "unsupported";
        case SceneStage::SpringBoard:return "springboard";case SceneStage::MainDisplay:return "main_display";
        case SceneStage::Target:return "target";case SceneStage::SceneLookup:return "scene_lookup";
        case SceneStage::SceneIdentity:return "scene_identity";case SceneStage::SceneValid:return "scene_valid";
        case SceneStage::ClientPID:return "client_pid";case SceneStage::Settings:return "settings";
        case SceneStage::Foreground:return "foreground";case SceneStage::Background:return "background";
        case SceneStage::Orientation:return "orientation";case SceneStage::Display:return "display";
        case SceneStage::Frame:return "frame";case SceneStage::Changed:return "changed";
        case SceneStage::Exception:return "exception";case SceneStage::Verified:return "verified";
    }
    return "not_attempted";
}
struct Session {
    U::Context context;
    U::EndpointPtr endpoint;
    std::function<U::Code(U::Token,const U::ClassificationProof &,U::Role,const S::Selector &,S::Descriptor &)> descriptor;
    std::function<U::Code(U::Token,U::Point,U::HitProof &)> hit;
    std::function<U::Code(U::Point,Mapping &)> map;
    U::Stop inputAuthority;
    U::Stop foregroundSceneBinding; // exact pinned native scene, distinct from process-scope AX rows
    T::DriverPtr driver;
    std::function<U::Code(RasterObservation &)> raster;
    std::function<U::Code(bool &,SceneStage &)> sceneObservation;
};
using Factory=std::function<U::Code(const U::Owner &,const std::string &,const U::Stop &,Session &)>;
struct Result {
    U::Code code=U::Code::BackendUnavailable;
    U::SnapshotPtr snapshot;
    U::Context context;
    U::EndpointPtr endpoint;
    S::Result found;
    U::Match at;
    U::WaitResult wait;
    T::Result effect;
    uint64_t generation=0;
    bool effectAttempted=false,hitVerified=false,inputRasterObserved=false,inputPointExact=false,sceneObserved=false;
    SceneStage sceneStage=SceneStage::NotAttempted;
};
inline Result batchFailure(U::Code code){Result result;result.code=code;return result;}
inline bool target(const std::string &bundle){
    return U::validName(bundle,255)&&bundle.front()!='.'&&bundle.back()!='.'&&
        bundle.find('.')!=std::string::npos&&bundle.find("..")==std::string::npos&&bundle!="com.apple.springboard";
}
inline bool mappingMatches(const Mapping &a,const Mapping &b){
    return U::sameInputProof(a.proof,b.proof)&&T::same(a.owner,b.owner)&&
        a.touch.x==b.touch.x&&a.touch.y==b.touch.y&&a.touch.space==b.touch.space;
}
inline T::Code touchCode(U::Code code){
    switch(code){
        case U::Code::OK:return T::Code::OK;
        case U::Code::Cancelled:return T::Code::Cancelled;
        case U::Code::Timeout:case U::Code::Expired:return T::Code::Timeout;
        case U::Code::ContextChanged:return T::Code::ContextChanged;
        case U::Code::OwnerMismatch:return T::Code::OwnerMismatch;
        case U::Code::PermissionDenied:return T::Code::PermissionDenied;
        case U::Code::InvalidArgument:return T::Code::InvalidArgument;
        default:return T::Code::BackendUnavailable;
    }
}
// The existing input broker/driver still owns the lease. The only new
// hook is an additional native proof immediately before DOWN under that
// lease. Exact owned UP/release cleanup is never blocked by UI revalidation.
class GuardedDriver : public T::Driver {
    T::Driver &driver_;U::Stop proof_;T::Code rejected_=T::Code::BackendUnavailable;
    bool downAttempted_=false;
public:
    GuardedDriver(T::Driver &driver,U::Stop proof):driver_(driver),proof_(std::move(proof)){}
    T::Code availability()override{return driver_.availability();}
    T::Code beginOperation(Operation op)override{return driver_.beginOperation(op);}
    void endOperation()override{driver_.endOperation();}
    T::Code rejectedCode()override{return rejected_;}
    T::Owner owner()override{return driver_.owner();}
    bool geometry(double &w,double &h)override{return driver_.geometry(w,h);}
    uint64_t geometryGeneration()override{return driver_.geometryGeneration();}
    T::Code check(const T::Owner &owner,double w,double h)override{return driver_.check(owner,w,h);}
    T::Code acquire(const T::Owner &owner,uint32_t fingers,uint64_t &lease)override{
        auto code=proof_?touchCode(proof_()):T::Code::Unsupported;
        return code==T::Code::OK?driver_.acquire(owner,fingers,lease):code;
    }
    T::Delivery emit(const T::Owner &owner,uint64_t lease,T::Phase phase,unsigned finger,const T::Point &point,bool cleanup)override{
        if(phase==T::Phase::Up&&cleanup)return driver_.emit(owner,lease,phase,finger,point,true);
        if(phase!=T::Phase::Down||downAttempted_){rejected_=T::Code::InvalidArgument;return T::Delivery::Rejected;}
        downAttempted_=true;
        rejected_=proof_?touchCode(proof_()):T::Code::Unsupported;
        if(rejected_!=T::Code::OK)return T::Delivery::Rejected;
        const auto result=driver_.emit(owner,lease,phase,finger,point,false);
        if(result==T::Delivery::Rejected)rejected_=driver_.rejectedCode();
        return result;
    }
    T::Code waitUntil(const T::Owner &owner,uint64_t lease,uint64_t ns)override{return driver_.waitUntil(owner,lease,ns);}
    bool release(const T::Owner &owner,uint64_t lease)override{return driver_.release(owner,lease);}
    uint64_t now()override{return driver_.now();}
};
inline Result run(const U::Owner &owner,const Request &request,const Factory &factory,
    const S::MatchText &compare,const U::Stop &stop,const U::Clock &clock){
    if(!U::validOwner(owner))return batchFailure(U::Code::OwnerMismatch);
    if(!target(request.bundle))return batchFailure(U::Code::InvalidArgument);
    if(!factory||!stop||!clock)return batchFailure(U::Code::Unsupported);
    const bool needsSelector=request.kind==Kind::Find||request.kind==Kind::Tap||
        request.kind==Kind::WaitElement||request.kind==Kind::WaitElementGone;
    if(needsSelector&&!S::valid(request.selector))return batchFailure(U::Code::InvalidArgument);
    try{
        auto code=stop();if(code!=U::Code::OK)return batchFailure(code);
        Session session;code=factory(owner,request.bundle,stop,session);
        if(code!=U::Code::OK)return batchFailure(code);
        const auto &context=session.context;
        if(!U::sameOwner(context.owner,owner))return batchFailure(U::Code::OwnerMismatch);
        if(context.target!=request.bundle)return batchFailure(U::Code::ContextChanged);
        code=U::readiness(context);if(code!=U::Code::OK)return batchFailure(code);
        if(request.kind==Kind::At&&!U::validPoint(request.point,context.geometry))return batchFailure(U::Code::InvalidArgument);
        // A foreground read-only selector can collect its descriptor during
        // the same verified public-row traversal. A positive index-zero
        // witness needs no suffix scan. It remains explicitly partial and
        // is never used by the tap/effect path or by exact ordinal queries.
        const bool streaming=needsSelector&&request.kind!=Kind::Tap&&context.scope==U::Scope::ForegroundProcess;
        std::vector<S::Descriptor> descriptors;
        U::PublicVisit visit;
        if(streaming){
            if(!session.descriptor)return batchFailure(U::Code::Unsupported);
            if((!request.selector.text.empty()||!request.selector.identifier.empty())&&!compare)
                return batchFailure(U::Code::InvalidArgument);
            visit=[&](U::Token token,const U::ClassificationProof &proof,const U::PublicRow &row,bool &early){
                early=false;
                if(request.selector.role!=U::Role::Invalid&&row.role!=request.selector.role)return U::Code::OK;
                S::Descriptor descriptor;
                auto c=session.descriptor(token,proof,row.role,request.selector,descriptor);if(c!=U::Code::OK)return c;
                if(!U::sameContext(descriptor.context,context)||!U::publicProof(descriptor.proof,token,context)||
                    !S::validField(descriptor.label)||!S::validField(descriptor.value)||!S::validField(descriptor.identifier))
                    return U::Code::Unverified;
                S::Match matched=S::Match::Unknown;
                c=S::matchRow(row,&descriptor,request.selector,compare,stop,matched);if(c!=U::Code::OK)return c;
                descriptors.push_back(std::move(descriptor));
                early=request.selector.index==0&&matched==S::Match::Yes;
                return U::Code::OK;
            };
        }
        const auto captured=U::capture(context,session.endpoint,stop,clock,visit);
        if(captured.code!=U::Code::OK)return batchFailure(captured.code);
        Result result;result.code=U::Code::OK;result.snapshot=captured.snapshot;
        result.generation=context.observationGeneration;result.context=context;result.endpoint=session.endpoint;
        if(request.kind==Kind::Snapshot)return result;
        if(request.kind==Kind::At){
            result.at=U::at(result.snapshot,context,session.endpoint,request.point,stop,clock);
            if(result.at.code!=U::Code::OK)return batchFailure(result.at.code);
            // Read-only current AX hit evidence on a unique public geometry
            // candidate. This is not a scene/driver mapping or input authority.
            if(context.scope==U::Scope::ForegroundProcess&&session.hit&&
                result.at.state==U::MatchState::Candidate&&result.at.indexes.size()==1){
                const auto index=result.at.indexes.front();const auto token=result.snapshot->internalToken(index);
                const auto &row=result.snapshot->rows()[index];
                U::Guard hitGuard(context,session.endpoint,stop,clock);
                const auto verifyGeometry=[&](){
                    auto c=U::rejoin(result.snapshot,context,session.endpoint,hitGuard);if(c!=U::Code::OK)return c;
                    U::ClassificationProof proof;
                    c=session.endpoint->classify(token,proof);if(c!=U::Code::OK)return c;
                    c=U::rejoin(result.snapshot,context,session.endpoint,hitGuard);if(c!=U::Code::OK)return c;
                    if(!U::publicProof(proof,token,context))return U::Code::Unverified;
                    U::PublicRow liveRow;
                    c=session.endpoint->readPublic(token,proof,liveRow);if(c!=U::Code::OK)return c;
                    c=U::rejoin(result.snapshot,context,session.endpoint,hitGuard);if(c!=U::Code::OK)return c;
                    return liveRow.role==row.role&&U::validRow(liveRow,context.geometry)&&U::sameRect(liveRow.rect,row.rect)?
                        U::Code::OK:U::Code::ContextChanged;
                };
                code=verifyGeometry();if(code!=U::Code::OK)return batchFailure(code);
                U::HitProof hit;code=session.hit(token,request.point,hit);
                if(code!=U::Code::OK&&code!=U::Code::Unverified&&code!=U::Code::Unsupported)return batchFailure(code);
                const bool hitMatches=code==U::Code::OK&&hit.verified==U::Proof::Verified&&
                    hit.token==token&&U::sameContext(context,hit.context);
                code=verifyGeometry();if(code!=U::Code::OK)return batchFailure(code);
                result.hitVerified=hitMatches;
                if(hitMatches&&session.raster){
                    RasterObservation evidence;
                    code=session.raster(evidence);
                    if(code!=U::Code::OK&&code!=U::Code::Unsupported&&code!=U::Code::Unverified&&code!=U::Code::BackendUnavailable)
                        return batchFailure(code);
                    const bool verified=code==U::Code::OK&&validRaster(evidence,context);
                    code=U::rejoin(result.snapshot,context,session.endpoint,hitGuard);
                    if(code!=U::Code::OK)return batchFailure(code);
                    T::Point exact;
                    result.inputRasterObserved=verified;
                    result.inputPointExact=verified&&exactRasterPoint(evidence,context,request.point,exact);
                }
                if(hitMatches&&session.sceneObservation){
                    bool observed=false;
                    code=session.sceneObservation(observed,result.sceneStage);
                    if(code!=U::Code::OK&&code!=U::Code::Unsupported&&code!=U::Code::Unverified&&code!=U::Code::BackendUnavailable)
                        return batchFailure(code);
                    result.sceneObserved=code==U::Code::OK&&observed&&result.sceneStage==SceneStage::Verified;
                    code=U::rejoin(result.snapshot,context,session.endpoint,hitGuard);
                    if(code!=U::Code::OK)return batchFailure(code);
                }
            }
            return result;
        }
        if(!needsSelector||!session.descriptor)return batchFailure(U::Code::Unsupported);
        U::Guard guard(context,session.endpoint,stop,clock);
        for(size_t i=0;!streaming&&i<result.snapshot->rows().size();++i){
            const auto &row=result.snapshot->rows()[i];
            if(request.selector.role!=U::Role::Invalid&&row.role!=request.selector.role)continue;
            code=U::rejoin(result.snapshot,context,session.endpoint,guard);if(code!=U::Code::OK)return batchFailure(code);
            const auto token=result.snapshot->internalToken(i);
            U::ClassificationProof proof;
            code=session.endpoint->classify(token,proof);if(code!=U::Code::OK)return batchFailure(code);
            code=U::rejoin(result.snapshot,context,session.endpoint,guard);if(code!=U::Code::OK)return batchFailure(code);
            if(!U::publicProof(proof,token,context))return batchFailure(U::Code::Unverified);
            S::Descriptor descriptor;
            code=session.descriptor(token,proof,row.role,request.selector,descriptor);if(code!=U::Code::OK)return batchFailure(code);
            code=U::rejoin(result.snapshot,context,session.endpoint,guard);if(code!=U::Code::OK)return batchFailure(code);
            if(!U::sameContext(descriptor.context,context)||!U::publicProof(descriptor.proof,token,context))
                return batchFailure(U::Code::Unverified);
            descriptors.push_back(std::move(descriptor));
        }
        auto selector=request.selector;
        if(request.kind==Kind::Tap)selector.clickableOnly=true;
        result.found=S::find(result.snapshot,context,session.endpoint,selector,descriptors,compare,stop,clock);
        if(result.found.code!=U::Code::OK)return batchFailure(result.found.code);
        if(request.kind==Kind::Find)return result;
        if(request.kind==Kind::WaitElement||request.kind==Kind::WaitElementGone){
            result.wait=S::wait(result.found,request.kind==Kind::WaitElementGone);
            return result.wait.code==U::Code::OK?result:batchFailure(result.wait.code);
        }
        if(!session.hit||!session.map||!session.inputAuthority||!session.driver||session.driver->remoteOperations())
            return batchFailure(U::Code::Unsupported);
        if(!result.found.countComplete||result.found.matchCount!=1||result.found.selectedRow>=result.snapshot->rows().size())
            return batchFailure(U::Code::Unverified);
        const auto &rect=result.snapshot->rows()[result.found.selectedRow].rect;
        // AX centers may be half-points (e.g. 85pt Calculator buttons).
        // Select an interior integral UI point, then require the actual live
        // AX hit and the exact raster mapping for this chosen point.
        U::Point point;
        if(!integralUIHitPoint(rect,point))return batchFailure(U::Code::Unverified);
        const auto token=result.snapshot->internalToken(result.found.selectedRow);
        Mapping pinned;bool mapped=false;
        const U::Stop prove=[&](){
            // Re-evaluate the exact selector on the same live public token
            // before every admission, not only its geometry or old label.
            U::Guard liveGuard(context,session.endpoint,stop,clock);
            auto checked=U::rejoin(result.snapshot,context,session.endpoint,liveGuard);if(checked!=U::Code::OK)return checked;
            if(!result.snapshot->freshForEffect(liveGuard.now()))return U::Code::Expired;
            U::ClassificationProof classification;
            checked=session.endpoint->classify(token,classification);if(checked!=U::Code::OK)return checked;
            if(!U::publicProof(classification,token,context))return U::Code::Unverified;
            S::Descriptor current;
            const auto &selected=result.snapshot->rows()[result.found.selectedRow];
            checked=session.descriptor(token,classification,selected.role,selector,current);if(checked!=U::Code::OK)return checked;
            checked=U::rejoin(result.snapshot,context,session.endpoint,liveGuard);if(checked!=U::Code::OK)return checked;
            if(!U::sameContext(current.context,context)||!U::publicProof(current.proof,token,context)||
                !S::validField(current.label)||!S::validField(current.value)||!S::validField(current.identifier))return U::Code::Unverified;
            S::Match match=S::Match::Unknown;
            checked=S::matchRow(selected,&current,selector,compare,stop,match);if(checked!=U::Code::OK)return checked;
            if(match!=S::Match::Yes)return U::Code::ContextChanged;
            const auto input=[&](U::Point p,U::InputProof &out){
                Mapping candidate;
                auto c=session.map(p,candidate);if(c!=U::Code::OK)return c;
                if(!U::validInputProof(candidate.proof,p,context)||!T::same(candidate.owner,session.driver->owner())||
                    candidate.proof.driverGeneration!=session.driver->geometryGeneration()||
                    candidate.touch.space!=Coordinate::Space::TouchPixels||!std::isfinite(candidate.touch.x)||
                    !std::isfinite(candidate.touch.y)||std::floor(candidate.touch.x)!=candidate.touch.x||
                    std::floor(candidate.touch.y)!=candidate.touch.y)return U::Code::Unverified;
                if(!mapped){pinned=candidate;mapped=true;}
                else if(!mappingMatches(pinned,candidate))return U::Code::ContextChanged;
                out=candidate.proof;return U::Code::OK;
            };
            const auto hit=[&](U::Point p,U::HitProof &out){return session.hit(token,p,out);};
            const auto admission=U::proveTap(result.snapshot,context,session.endpoint,point,hit,input,
                session.inputAuthority,stop,clock,session.foregroundSceneBinding);
            return admission.admitted&&!admission.dispatched?admission.code:
                admission.code==U::Code::OK?U::Code::Unverified:admission.code;
        };
        code=prove();if(code!=U::Code::OK||!mapped)return batchFailure(code==U::Code::OK?U::Code::Unverified:code);
        GuardedDriver driver(*session.driver,prove);
        const auto opened=driver.beginOperation(Operation::TouchTap);
        if(opened!=T::Code::OK)return batchFailure(U::Code::BackendUnavailable);
        struct End {GuardedDriver &driver;~End(){try{driver.endOperation();}catch(...){}}} end{driver};
        double width=0,height=0;
        if(!driver.geometry(width,height))return batchFailure(U::Code::BackendUnavailable);
        T::Command cmd;cmd.operation=Operation::TouchTap;cmd.durationMs=50;cmd.points.push_back(pinned.touch);
        T::Plan plan;
        if(T::prepareCoordinates({cmd},width,height,plan)!=T::Code::OK)return batchFailure(U::Code::Unverified);
        result.effect=T::execute(plan,pinned.owner,driver);
        result.effectAttempted=result.effect.started;
        // Never replay an effect or discard uncertainty. The caller boxes
        // the original broker outcome including cleanup and injected frames.
        return result;
    }catch(...){return batchFailure(U::Code::BackendUnavailable);}
}
}}
