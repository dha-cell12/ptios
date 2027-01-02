#include "../shared/jsruntime/TLinkJSAXPublicControlCore.h"
// Mirror the native bootstrap include order: UIReady::failure is visible before
// UIBatchCore, and ADL must not pick the Foundation serializer's overload.
namespace TLinkJSSDK { namespace UIReady { int failure(Code); } }
#include "../shared/jsruntime/TLinkJSUIBatchCore.h"
#include <cassert>
#include <cstdio>

namespace U=TLinkJSSDK::UIReady;
namespace S=TLinkJSSDK::UISelectorCompat;
namespace B=TLinkJSSDK::UIBatch;
namespace A=TLinkJSSDK::AXPublicControl;
namespace T=TLinkJSSDK::Touch;
using TLinkJSSDK::Operation;
struct Driver final:T::Driver {
    T::Owner who{1,2,3}; bool leased=false;unsigned downs=0,ups=0;uint64_t time=100;
    std::function<void()> afterAcquire;
    T::Code availability()override{return T::Code::OK;}
    T::Owner owner()override{return who;}
    bool geometry(double &w,double &h)override{w=h=100;return true;}
    uint64_t geometryGeneration()override{return 9;}
    T::Code check(const T::Owner &o,double w,double h)override{
        return T::same(who,o)&&w==100&&h==100?T::Code::OK:T::Code::ContextChanged;}
    T::Code acquire(const T::Owner &o,uint32_t fingers,uint64_t &lease)override{
        assert(T::same(o,who)&&fingers==1&&!leased);leased=true;lease=42;if(afterAcquire)afterAcquire();return T::Code::OK;}
    T::Delivery emit(const T::Owner &o,uint64_t lease,T::Phase p,unsigned finger,const T::Point &point,bool cleanup)override{
        assert(T::same(o,who)&&lease==42&&leased&&finger==0&&point.x==20&&point.y==20);
        if(p==T::Phase::Down){assert(!cleanup);++downs;}else{assert(p==T::Phase::Up&&cleanup);++ups;}
        return T::Delivery::Accepted;}
    T::Code waitUntil(const T::Owner &,uint64_t,uint64_t ns)override{time=ns;return T::Code::OK;}
    bool release(const T::Owner &o,uint64_t lease)override{assert(T::same(o,who)&&lease==42&&leased);leased=false;return true;}
    uint64_t now()override{return time;}
};
static void privacy(){
    A::Traits p;p.verified=true;p.button=1;p.link=2;p.image=4;p.heading=8;p.adjustable=16;p.staticText=32;
    p.secure=64;p.textEntry=128;p.editing=256;p.keyboard=512;p.search=1024;p.web=2048;
    p.safeModifiers=4096;p.disabled=4096;
    assert(A::valid(p));assert(A::classify(p,1).role==U::Role::Button);
    assert(A::classify(p,0).kind==U::Classification::OutsidePublicRoles);
    assert(A::classify(p,p.safeModifiers).kind==U::Classification::OutsidePublicRoles);
    assert(A::classify(p,3).kind==U::Classification::Unknown);
    assert(A::classify(p,8192).kind==U::Classification::Unknown);
    assert(A::explicitNoValue(-25212,false));
    for(int fault:{0,-25202,-25204,-25205,-25211,-25215})
        assert(!A::explicitNoValue(fault,false));
    assert(!A::explicitNoValue(-25212,true));
    for(uint64_t bits:{0ULL,3ULL,8193ULL,64ULL|1,128ULL|1,256ULL|1,512ULL|1,1024ULL|1,2048ULL|1})
        assert(A::classify(p,bits).kind!=U::Classification::Public);
    unsigned reads=0,checks=0;uint64_t traits=1;
    A::Fields out;
    const A::TraitRead readTrait=[&](uint64_t &value){value=traits;return U::Code::OK;};
    const A::FieldRead readField=[&](A::Attribute,S::Field &v){++reads;v={true,"approved"};return U::Code::OK;};
    const U::Stop stop=[&]{++checks;return U::Code::OK;};
    assert(A::readFields(p,U::Role::Button,readTrait,readField,stop,true,true,out)==U::Code::OK);
    assert(reads==2&&out.label.known&&out.identifier.known&&checks>=10);
    traits=65;reads=0;assert(A::readFields(p,U::Role::Button,readTrait,readField,stop,true,true,out)==U::Code::Unverified);
    assert(reads==0&&!out.label.known);
    traits=1;auto changing=[&](A::Attribute,S::Field &v){++reads;v={true,"approved"};traits=65;return U::Code::OK;};
    assert(A::readFields(p,U::Role::Button,readTrait,changing,stop,true,true,out)==U::Code::Unverified);
    assert(reads==1&&!out.label.known&&!out.identifier.known);
    p.verified=false;assert(A::readFields(p,U::Role::Button,readTrait,readField,stop,true,true,out)==U::Code::Unsupported);
}
// Exact on-device V1 evidence (RootHide iPhone8,2): Calculator 8 and
// Clock Stopwatch, with their UIKit point bounds. Keep input traits denied
// unless the exact app-scoped keypad proof is supplied.
static void observedProfiles(){
    const auto bit=[](unsigned n){return uint64_t(1)<<n;};
    A::Traits p;p.verified=true;p.button=bit(0);p.link=bit(1);p.image=bit(2);p.heading=bit(16);
    p.adjustable=bit(12);p.staticText=bit(6);p.secure=bit(24);p.keyboard=bit(5);
    p.textEntry=bit(18);p.editing=bit(21);p.search=bit(10);p.web=bit(17);
    p.safeModifiers=bit(4)|bit(28)|bit(33)|bit(8);p.disabled=bit(8);p.keypadModifiers=bit(4)|bit(33);
    const uint64_t key=0x200000031ULL,tab=0x210000001ULL;
    assert(A::valid(p)&&A::classify(p,tab).role==U::Role::Button&&!A::classify(p,tab).keypad);
    assert(A::classify(p,key).kind==U::Classification::Private);
    assert(A::classify(p,key,true).role==U::Role::Button&&A::classify(p,key,true).keypad);
    S::Selector exact;exact.role=U::Role::Button;exact.mode=S::Mode::Exact;exact.text="8";
    assert(A::clickableProof(p,A::classify(p,key,true),key,exact)==U::Proof::Verified);
    assert(A::clickableProof(p,A::classify(p,key,false),key,exact)==U::Proof::Unknown);
    exact.mode=S::Mode::Prefix;assert(A::clickableProof(p,A::classify(p,key,true),key,exact)==U::Proof::Unknown);
    exact.mode=S::Mode::Exact;exact.identifier="key";assert(A::clickableProof(p,A::classify(p,key,true),key,exact)==U::Proof::Unknown);
    assert(A::clickableProof(p,A::classify(p,tab|p.disabled),tab|p.disabled,exact)==U::Proof::Denied);
    for(auto bad:{key|p.secure,key|p.textEntry,key|p.editing,key|p.search,key|p.web,key|bit(29),key|bit(47),key|p.disabled,key|p.staticText,p.keyboard,p.keyboard|p.button})
        assert(A::classify(p,bad,true).kind!=U::Classification::Public);
    auto missing=p;missing.safeModifiers&=~bit(33);missing.keypadModifiers=0;
    assert(A::classify(missing,tab).kind!=U::Classification::Public&&A::classify(missing,key,true).kind!=U::Classification::Public);
    unsigned reads=0;uint64_t live=key;bool owned=true;A::Fields fields;
    const A::TraitRead read=[&](uint64_t &v){v=live;return U::Code::OK;};
    const A::FieldRead field=[&](A::Attribute a,S::Field &v){assert(a==A::Attribute::Label);++reads;v={true,"8"};return U::Code::OK;};
    const U::Stop stop=[](){return U::Code::OK;};
    const A::AppKeypadProof proof=[&](uint64_t){return owned;};
    assert(A::readFields(p,U::Role::Button,read,field,stop,true,false,fields,proof,true)==U::Code::OK);
    assert(reads==1&&fields.label.known&&!fields.identifier.known);
    reads=0;assert(A::readFields(p,U::Role::Button,read,field,stop,true,true,fields,proof,true)==U::Code::Unverified&&reads==0);
    owned=false;assert(A::readFields(p,U::Role::Button,read,field,stop,true,false,fields,proof,true)==U::Code::Unverified&&reads==0);
    owned=true;const A::FieldRead revoked=[&](A::Attribute,S::Field &v){++reads;v={true,"8"};owned=false;return U::Code::OK;};
    assert(A::readFields(p,U::Role::Button,read,revoked,stop,true,false,fields,proof,true)==U::Code::Unverified&&!fields.label.known);
    owned=true;live=tab;reads=0;assert(A::readFields(p,U::Role::Button,read,field,stop,true,false,fields,proof,true)==U::Code::Unverified&&reads==0);
    const U::Geometry screen{414,736,1};
    assert(U::validRect({115,338,85,85},screen)&&U::validRect({209,688,100,48},screen));
    assert(!U::validRect({209,689,100,48},screen)&&!U::validRect({115,338,850,85},screen));
    assert(U::outsideVisible({-20,30,20,10},screen)&&U::outsideVisible({414,0,5,9},screen)&&U::outsideVisible({2,2,0,10},screen));
    assert(!U::outsideVisible({-2,1,10,10},screen)&&!U::outsideVisible({0,0,-1,2},screen)&&
        !U::outsideVisible({0,0,std::numeric_limits<double>::infinity(),2},screen));
}
struct Rig {
    U::Owner owner{"test-session","test-run",1};U::Context context,live;
    U::Code stopped=U::Code::OK;std::shared_ptr<Driver> driver=std::make_shared<Driver>();
    bool incomplete=false,mapping=true,hit=true,denied=false,processScope=false,publicEnumeration=false;
    bool sceneBound=false,sceneCurrent=true;
    U::Classification excludedClass=U::Classification::Secure;
    bool staleExclusion=false,changedList=false,changedExclusion=false;
    U::Rect excludedRect{101,10,10,10};bool changedGeometry=false;unsigned geometryReads=0;
    unsigned exclusionReads=0;
    unsigned fields=0,opens=0;std::string label;
    B::Factory factory(){return [this](const U::Owner &o,const std::string &bundle,const U::Stop &,B::Session &s){
        ++opens;if(denied)return U::Code::PermissionDenied;
        context={};context.owner=o;context.target=bundle;context.pid=123;context.birth=456;
        context.provider=1;context.scene=2;context.sceneGeneration=3;context.observationGeneration=4;
        context.authorityEpoch=5;context.privacyEpoch=6;context.geometry={100,100,7};
        context.ready=context.authorized=context.unlocked=context.foreground=context.readOnlyNoActivation=
            context.secureClassifier=context.ordinaryApp=U::Proof::Verified;
        if(processScope){context.scope=U::Scope::ForegroundProcess;context.scene=context.sceneGeneration=0;}
        live=context;
        label=bundle=="example.one"?"Seven":"Start";
        auto endpoint=std::make_shared<U::Endpoint>();endpoint->identity=context.provider;
        endpoint->publicEnumeration=publicEnumeration;
        endpoint->confirmPublicEnumeration=[this](bool &same){same=!changedList;return U::Code::OK;};
        exclusionReads=0;geometryReads=0;
        endpoint->current=[this](U::Context &out){out=live;return U::Code::OK;};
        endpoint->next=[this](size_t i,U::Next &out){
            if(i==0)out={U::NextKind::Entry,1,U::Proof::Unknown};
            else if(i==1&&incomplete)out={U::NextKind::Entry,2,U::Proof::Unknown};
            else out={U::NextKind::End,0,U::Proof::Verified};
            return U::Code::OK;};
        endpoint->classify=[this](U::Token token,U::ClassificationProof &out){
            out={token==1?U::Classification::Public:excludedClass,token,
                context.observationGeneration,context.authorityEpoch,context.privacyEpoch};
            if(token!=1){
                ++exclusionReads;
                if(staleExclusion)out.privacyEpoch++;
                if(changedExclusion&&exclusionReads>1)out.classification=U::Classification::Public;
                if(out.classification==U::Classification::Unknown)out.issue=U::ClassificationIssue::UnrecognizedTrait;
            }
            return U::Code::OK;};
        endpoint->readPublic=[this](U::Token token,const U::ClassificationProof &p,U::PublicRow &row){
            assert(U::publicProof(p,token,context));
            if(token==1)row={U::Role::Button,{10,10,20,20}};
            else{assert(token==2);++geometryReads;row={U::Role::Button,changedGeometry&&geometryReads>1?U::Rect{5,5,10,10}:excludedRect};}
            return U::Code::OK;};
        s.context=context;s.endpoint=endpoint;
        s.descriptor=[this](U::Token token,const U::ClassificationProof &p,U::Role role,const S::Selector &,S::Descriptor &d){
            assert(token==1&&role==U::Role::Button&&U::publicProof(p,token,context));++fields;
            d.context=context;d.proof=p;d.label={true,label};d.value={true,""};d.identifier={true,"button"};
            d.visible=d.clickable=U::Proof::Verified;return U::Code::OK;};
        s.hit=[this](U::Token token,U::Point,U::HitProof &proof){
            proof={hit?U::Proof::Verified:U::Proof::Denied,token,context};return U::Code::OK;};
        s.map=[this](U::Point point,B::Mapping &m){
            if(!mapping)return U::Code::Unsupported;
            m.proof={U::Proof::Verified,U::Proof::Verified,context,point,8,9,10};
            m.owner=driver->owner();m.touch={20,20,TLinkJSSDK::Coordinate::Space::TouchPixels};return U::Code::OK;
        };
        s.inputAuthority=[](){return U::Code::OK;};s.driver=driver;
        if(sceneBound)s.foregroundSceneBinding=[this](){return sceneCurrent?U::Code::OK:U::Code::ContextChanged;};
        s.raster=[this](B::RasterObservation &out){
            out.basis.ui={100,100};out.basis.fixed={100,100};out.scale=2;out.width=out.height=200;
            out.displayGeneration=context.geometry.generation;out.driverGeneration=9;out.sourceVerified=true;return U::Code::OK;
        };
        s.sceneObservation=[](bool &out,B::SceneStage &stage){out=true;stage=B::SceneStage::Verified;return U::Code::OK;};
        return U::Code::OK;
    };}
    B::Result run(B::Kind kind,const std::string &bundle,const std::string &text=""){
        B::Request req;req.kind=kind;req.bundle=bundle;req.selector.role=U::Role::Button;
        req.selector.text=text;req.selector.mode=S::Mode::Exact;req.point={20,20};
        return B::run(owner,req,factory(),[&](S::Criterion,const std::string &field){return field==text;},
            [this]{return stopped;},[]{return uint64_t(100);});
    }
};
static void rasterEvidence(){
    U::Context context;context.geometry={414,736,7};
    B::RasterObservation r;r.basis.ui={414,736};r.basis.fixed={414,736};
    r.scale=3;r.width=1242;r.height=2208;r.displayGeneration=7;r.driverGeneration=9;
    T::Point mapped;U::Point hitPoint;
    assert(B::integralUIHitPoint({115,338,85,85},hitPoint)&&hitPoint.x==158&&hitPoint.y==381);
    assert(B::integralUIHitPoint({10,10,1,1},hitPoint)&&hitPoint.x==10&&hitPoint.y==10);
    assert(!B::integralUIHitPoint({10.1,10.1,.2,.2},hitPoint));
    assert(!B::validRaster(r,context));
    r.sourceVerified=true;assert(B::validRaster(r,context));
    assert(B::exactRasterPoint(r,context,{259,712},mapped)&&mapped.x==777&&mapped.y==2136);
    assert(!B::exactRasterPoint(r,context,{157.5,380.5},mapped));
    r.width=1080;r.height=1920;assert(!B::validRaster(r,context)); // physical screen, not injector raster
    r.width=1242;r.height=2208;r.displayGeneration++;assert(!B::validRaster(r,context));
    r.displayGeneration=7;r.basis.ui={736,414};r.basis.turn=TLinkJSSDK::CoordinateBasis::QuarterTurn::Clockwise90;
    context.geometry={736,414,7};assert(B::validRaster(r,context));
    assert(B::exactRasterPoint(r,context,{100,200},mapped)&&mapped.x==642&&mapped.y==300);
    assert(!B::exactRasterPoint(r,context,{100,0},mapped)); // transformed right edge
    r.driverGeneration=0;assert(!B::validRaster(r,context));
}
static void streamingWitness(){
    Rig r;r.processScope=true;
    unsigned geometry=0,descriptors=0,classified=0,visits=0;
    uint64_t tick=100;bool revoke=false,privateTail=true,missing=false;
    B::Factory factory=[&](const U::Owner &owner,const std::string &bundle,const U::Stop &stop,B::Session &s){
        const auto code=r.factory()(owner,bundle,stop,s);if(code!=U::Code::OK)return code;
        auto endpoint=std::make_shared<U::Endpoint>(*s.endpoint);
        endpoint->next=[&](size_t i,U::Next &out){
            ++visits;if(i<64)out={U::NextKind::Entry,U::Token(i+1),U::Proof::Unknown};
            else out={U::NextKind::End,0,U::Proof::Verified};
            return U::Code::OK;
        };
        endpoint->classify=[&](U::Token token,U::ClassificationProof &out){
            ++classified;
            out={token==64&&privateTail?U::Classification::Secure:U::Classification::Public,token,
                r.context.observationGeneration,r.context.authorityEpoch,r.context.privacyEpoch};return U::Code::OK;
        };
        endpoint->readPublic=[&](U::Token token,const U::ClassificationProof &p,U::PublicRow &row){
            assert((token!=64||!privateTail)&&U::publicProof(p,token,r.context));
            ++geometry;tick+=30;row={U::Role::Button,{10,10,20,20}};return U::Code::OK;
        };
        s.endpoint=endpoint;
        s.descriptor=[&](U::Token token,const U::ClassificationProof &p,U::Role role,const S::Selector &,S::Descriptor &d){
            assert((token!=64||!privateTail)&&role==U::Role::Button&&U::publicProof(p,token,r.context));
            ++descriptors;tick+=80;
            d.context=r.context;d.proof=p;d.label={true,!missing&&token==8?"match":"other"};
            d.value={true,""};d.visible=U::Proof::Verified;
            if(revoke&&token==8)r.live.privacyEpoch++;
            return U::Code::OK;
        };
        return U::Code::OK;
    };
    const auto run=[&](B::Kind kind,size_t index=0){
        geometry=descriptors=classified=visits=0;tick=100;
        B::Request req;req.kind=kind;req.bundle="example.one";req.selector.role=U::Role::Button;
        req.selector.text="match";req.selector.mode=S::Mode::Exact;req.selector.index=index;
        return B::run(r.owner,req,factory,[](S::Criterion,const std::string &value){return value=="match";},
            [&]{return r.stopped;},[&]{return tick;});
    };
    auto result=run(B::Kind::Find);
    assert(result.code==U::Code::OK&&result.found.state==S::State::Present&&!result.found.countComplete&&
        result.found.observedRow==7&&result.found.selectedRow==U::MaxRows&&result.snapshot->truncated());
    assert(geometry==8&&descriptors==8&&classified==8&&visits==8);
    result=run(B::Kind::WaitElement);
    assert(result.wait.satisfied&&geometry==8&&descriptors==8);
    result=run(B::Kind::WaitElementGone);
    assert(result.wait.state==U::WaitState::Present&&!result.wait.satisfied&&geometry==8);
    revoke=true;assert(run(B::Kind::WaitElement).code==U::Code::ContextChanged);revoke=false;
    // Ordinal and absent cases cannot accept the early witness. A slow
    // suffix must time out, never claim disappearance or dispatch input.
    auto late=run(B::Kind::Find,1);assert(late.code==U::Code::Timeout);
    missing=true;assert(run(B::Kind::WaitElementGone).code==U::Code::Timeout);
    assert(r.driver->downs==0&&!r.driver->leased);
}
int main(){
    privacy();observedProfiles();rasterEvidence();streamingWitness();Rig r;
    for(const auto &target:{std::string("example.one"),std::string("example.two")}){
        const std::string label=target=="example.one"?"Seven":"Start";
        assert(r.run(B::Kind::Snapshot,target).snapshot->complete());
        assert(r.run(B::Kind::Find,target,label).found.selectedRow==0);
        assert(r.run(B::Kind::At,target).at.state==U::MatchState::Candidate);
        assert(r.run(B::Kind::WaitElement,target,label).wait.satisfied);
        assert(r.run(B::Kind::WaitElementGone,target,"missing").wait.satisfied);
        const auto tap=r.run(B::Kind::Tap,target,label);
        assert(tap.code==U::Code::OK&&tap.effect.code==T::Code::OK&&tap.effect.completed==1&&tap.effectAttempted);
    }
    assert(r.driver->downs==2&&r.driver->ups==2&&!r.driver->leased);
    r.processScope=true;
    assert(r.run(B::Kind::Find,"example.two","Start").found.state==S::State::Present);
    auto readOnly=r.run(B::Kind::At,"example.two");
    assert(readOnly.hitVerified&&readOnly.inputRasterObserved&&readOnly.inputPointExact&&readOnly.sceneObserved&&r.driver->downs==2);
    r.hit=false;assert(!r.run(B::Kind::At,"example.two").hitVerified&&r.driver->downs==2);r.hit=true;
    assert(r.run(B::Kind::WaitElementGone,"example.two","missing").wait.satisfied);
    r.incomplete=true;assert(!r.run(B::Kind::WaitElementGone,"example.two","missing").wait.satisfied);
    r.publicEnumeration=true;
    assert(r.run(B::Kind::WaitElementGone,"example.two","missing").wait.satisfied);
    r.excludedClass=U::Classification::Private;
    assert(r.run(B::Kind::WaitElementGone,"example.two","missing").wait.satisfied);
    r.excludedClass=U::Classification::OutsidePublicRoles;
    auto outside=r.run(B::Kind::WaitElementGone,"example.two","missing");
    assert(outside.wait.satisfied&&outside.snapshot->coverage()==0&&r.geometryReads==0);
    r.excludedClass=U::Classification::Public;
    outside=r.run(B::Kind::WaitElementGone,"example.two","missing");
    assert(outside.wait.satisfied&&outside.snapshot->complete()&&r.geometryReads==2);
    r.changedGeometry=true;
    outside=r.run(B::Kind::WaitElementGone,"example.two","missing");
    assert(!outside.wait.satisfied&&(outside.snapshot->coverage()&U::coverageBit(U::Coverage::ExclusionChanged)));
    r.changedGeometry=false;r.excludedRect={95,10,10,10};
    outside=r.run(B::Kind::WaitElementGone,"example.two","missing");
    assert(!outside.wait.satisfied&&(outside.snapshot->coverage()&U::coverageBit(U::Coverage::Geometry)));
    r.excludedRect={101,10,10,10};r.excludedClass=U::Classification::Private;
    r.staleExclusion=true;assert(!r.run(B::Kind::WaitElementGone,"example.two","missing").wait.satisfied);
    r.staleExclusion=false;r.changedList=true;
    auto changed=r.run(B::Kind::WaitElementGone,"example.two","missing");
    assert(!changed.wait.satisfied&&(changed.snapshot->coverage()&U::coverageBit(U::Coverage::MembershipChanged)));r.changedList=false;
    r.changedExclusion=true;assert(!r.run(B::Kind::WaitElementGone,"example.two","missing").wait.satisfied);r.changedExclusion=false;
    r.excludedClass=U::Classification::Unknown;
    auto unknown=r.run(B::Kind::WaitElementGone,"example.two","missing");
    assert(!unknown.wait.satisfied&&(unknown.snapshot->coverage()&U::coverageBit(U::Coverage::Classification))&&
        (unknown.snapshot->coverage()&U::coverageBit(U::Coverage::UnrecognizedTrait)));
    r.excludedClass=U::Classification::Secure;r.incomplete=false;r.publicEnumeration=false;
    assert(r.run(B::Kind::Tap,"example.two","Start").code==U::Code::Unsupported&&r.driver->downs==2);
    r.processScope=false;
    r.incomplete=true;
    auto witness=r.run(B::Kind::Find,"example.one","Seven");
    assert(witness.found.state==S::State::Present&&!witness.found.countComplete&&witness.found.observedRow==0&&witness.found.selectedRow==U::MaxRows);
    auto partial=r.run(B::Kind::WaitElementGone,"example.one","missing");
    assert(partial.wait.state==U::WaitState::Unknown&&!partial.wait.satisfied);
    assert(r.run(B::Kind::Tap,"example.one","Seven").code==U::Code::Unverified);
    r.incomplete=false;r.mapping=false;assert(r.run(B::Kind::Tap,"example.one","Seven").code==U::Code::Unsupported);
    r.mapping=true;r.hit=false;assert(r.run(B::Kind::Tap,"example.one","Seven").code==U::Code::Unverified);
    r.hit=true;r.driver->afterAcquire=[&]{r.live.sceneGeneration++;};
    auto stale=r.run(B::Kind::Tap,"example.one","Seven");
    assert(stale.effect.code!=T::Code::OK&&!stale.effect.started&&r.driver->downs==2&&!r.driver->leased);
    r.denied=true;assert(r.run(B::Kind::Snapshot,"example.one").code==U::Code::PermissionDenied);
    assert(r.run(B::Kind::Snapshot,"com.apple.springboard").code==U::Code::InvalidArgument);
    // Process scope cannot dispatch without a separate pinned scene proof.
    Rig effect;effect.processScope=true;effect.sceneBound=true;
    auto proof=effect.run(B::Kind::Tap,"example.one","Seven");
    assert(proof.effect.code==T::Code::OK&&proof.effectAttempted&&effect.driver->downs==1&&effect.driver->ups==1);
    effect.driver->afterAcquire=[&]{effect.sceneCurrent=false;};
    proof=effect.run(B::Kind::Tap,"example.one","Seven");
    assert(!proof.effect.started&&effect.driver->downs==1&&!effect.driver->leased);
    effect.sceneCurrent=true;effect.driver->afterAcquire=[&]{effect.label="Changed";};
    proof=effect.run(B::Kind::Tap,"example.one","Seven");
    assert(!proof.effect.started&&effect.driver->downs==1&&!effect.driver->leased);
    auto snap=effect.run(B::Kind::Snapshot,"example.one").snapshot;
    assert(snap->freshForEffect(1100)&&!snap->freshForEffect(1101)&&snap->fresh(1101));
    std::puts("SDK UI batch: common dynamic target, five typed reads/waits, classified attributes, broker hit/tap and stale/cancel/partial refusals PASS (controlled provider only).");
}
