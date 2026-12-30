#include "../shared/jsruntime/TLinkJSUILocalHostCore.h"
#include <cassert>
#include <cstdio>
#include <stdexcept>

namespace L=TLinkJSSDK::UILocalHost;
namespace U=TLinkJSSDK::UIReady;
using U::Code;using U::Classification;using U::Role;
static U::Context nativeContext(){
    U::Context c;
    c.owner={"fixture-session","fixture-run",1};c.target="com.tlinkauto.testhost";
    c.pid=123;c.birth=11;c.scene=2;c.sceneGeneration=3;c.observationGeneration=4;
    c.authorityEpoch=5;c.privacyEpoch=6;c.geometry={200,300,7};
    c.ready=c.authorized=c.unlocked=c.foreground=c.readOnlyNoActivation=c.secureClassifier=c.ordinaryApp=U::Proof::Verified;
    return c;
}
struct Fixture {
    U::Context context=nativeContext();
    bool main=true;
    unsigned liveCalls=0,classifications=0,reads=0;
    Classification privacy=Classification::Public;
    std::function<void()> onClassify,onRead;
    std::shared_ptr<L::Registry> make(){
        return L::Registry::create(context,[this](U::Context &out){++liveCalls;out=context;return Code::OK;},
            [this]{return main;});
    }
    U::Token add(const std::shared_ptr<L::Registry> &registry,Classification *value=nullptr,Role role=Role::Button){
        U::Token token=0;
        assert(registry->registerView([this,value](Classification &out){
            ++classifications;if(onClassify)onClassify();out=value?*value:privacy;return Code::OK;
        },[this,value,role](U::PublicRow &out){
            assert((value?*value:privacy)==Classification::Public);
            ++reads;if(onRead)onRead();out={role,{5,10,40,30}};return Code::OK;
        },token)==Code::OK&&token);
        return token;
    }
};
static const U::Stop ready=[]{return Code::OK;};
static const U::Clock fixtureClock=[] {return uint64_t(100);};
static void scope(){
    Fixture f;
    auto registry=f.make();assert(registry);
    Classification secure=Classification::Secure,secret=Classification::Private,unknown=Classification::Unknown;
    const auto pub=f.add(registry);
    const auto first=f.add(registry,&secure);
    const auto second=f.add(registry,&secret),third=f.add(registry,&unknown);
    assert(pub!=first&&first!=second&&second!=third&&f.classifications==0&&f.reads==0);
    const auto expected=registry->context();auto endpoint=registry->endpoint(true);
    assert(endpoint&&endpoint->identity==expected.provider&&expected.provider!=0);
    U::Token denied=99;
    assert(registry->registerView({}, {},denied)==Code::ContextChanged&&!denied);
    assert(registry->endpoint(true)==endpoint&&!registry->endpoint(false));
    U::ClassificationProof fabricated{Classification::Public,pub,expected.observationGeneration,expected.authorityEpoch,expected.privacyEpoch};
    U::PublicRow row;
    assert(endpoint->readPublic(pub,fabricated,row)==Code::Unverified&&f.reads==0);
    auto capture=U::capture(expected,endpoint,ready,fixtureClock);
    assert(capture.code==Code::OK&&capture.snapshot&&capture.snapshot->rows().size()==1&&capture.snapshot->excluded()==3);
    assert(!capture.snapshot->complete()&&f.reads==1&&f.classifications==5);
    auto match=U::find(capture.snapshot,expected,endpoint,{Role::Link,false,{}},ready,fixtureClock);
    assert(match.code==Code::OK&&match.state==U::MatchState::Unknown);
    U::ClassificationProof proof;
    assert(endpoint->classify(pub,proof)==Code::OK&&U::publicProof(proof,pub,expected));
    assert(endpoint->readPublic(pub,proof,row)==Code::OK&&row.role==Role::Button);
    assert(endpoint->readPublic(pub,proof,row)==Code::Unverified&&row.role==Role::Invalid);
    assert(f.reads==2);
    U::Next next;
    assert(endpoint->next(5,next)==Code::InvalidArgument);
    assert(endpoint->classify(UINT64_MAX,proof)==Code::OwnerMismatch);
}
static void revocation(){
    {
        Fixture f;auto registry=f.make();const auto token=f.add(registry);auto endpoint=registry->endpoint(true);
        U::ClassificationProof proof;U::PublicRow row;
        assert(endpoint->classify(token,proof)==Code::OK);
        f.privacy=Classification::Secure; // change after public receipt, before role/geometry
        assert(endpoint->readPublic(token,proof,row)==Code::Unverified&&f.reads==0&&row.role==Role::Invalid);
        U::Context current;assert(endpoint->current(current)==Code::Cancelled);
    }
    for(unsigned mode=0;mode<7;++mode){
        Fixture f;auto registry=f.make();const auto token=f.add(registry);auto endpoint=registry->endpoint(true);
        U::ClassificationProof proof;U::PublicRow row;
        assert(endpoint->classify(token,proof)==Code::OK);
        if(mode==0)++f.context.privacyEpoch;
        if(mode==1)++f.context.authorityEpoch;
        if(mode==2)++f.context.observationGeneration;
        if(mode==3)++f.context.sceneGeneration;
        if(mode==4)++f.context.geometry.generation;
        if(mode==5)f.context.foreground=U::Proof::Denied;
        if(mode==6)f.context.unlocked=U::Proof::Unknown;
        assert(endpoint->readPublic(token,proof,row)!=Code::OK&&f.reads==0&&row.role==Role::Invalid);
        f.context=nativeContext(); // No ABA restoration of an observed revoked endpoint.
        U::Context current;assert(endpoint->current(current)==Code::Cancelled);
    }
    {
        Fixture f;auto registry=f.make();f.add(registry);
        auto endpoint=registry->endpoint(true);
        f.onRead=[&]{registry->close();}; // in-flight result must not escape
        auto result=U::capture(registry->context(),endpoint,ready,fixtureClock);
        assert(result.code==Code::Cancelled&&!result.snapshot&&f.reads==1);
    }
    {
        Fixture f;auto registry=f.make();f.add(registry);
        auto endpoint=registry->endpoint(true);
        f.onClassify=[&]{++f.context.privacyEpoch;};
        auto result=U::capture(registry->context(),endpoint,ready,fixtureClock);
        assert(result.code==Code::ContextChanged&&!result.snapshot&&f.reads==0);
    }
}
static void lifetime(){
    {
        Fixture f;f.main=false;assert(!f.make()&&f.liveCalls==0);
        f.main=true;f.context.provider=9;assert(!f.make()&&f.liveCalls==0);
        f.context=nativeContext();f.context.ready=U::Proof::Unknown;assert(!f.make());
    }
    {
        Fixture f;auto registry=f.make();auto token=f.add(registry);auto endpoint=registry->endpoint();
        const unsigned before=f.liveCalls;
        std::thread foreign([&]{
            U::Context sample;U::ClassificationProof proof;
            assert(endpoint->current(sample)==Code::OwnerMismatch&&endpoint->classify(token,proof)==Code::OwnerMismatch);
        });foreign.join();
        assert(f.liveCalls==before&&f.classifications==0&&f.reads==0);
        std::thread revoke([&]{registry->close();});revoke.join();
        U::Context sample;assert(endpoint->current(sample)==Code::Cancelled);
    }
    {
        Fixture f;U::Token token=0;U::EndpointPtr stale;
        {
            auto registry=f.make();token=f.add(registry);stale=registry->endpoint();
        }
        U::ClassificationProof proof;U::PublicRow row;
        assert(stale->classify(token,proof)==Code::Cancelled&&stale->readPublic(token,proof,row)==Code::Cancelled);
        assert(f.classifications==0&&f.reads==0);
        auto registry=f.make();auto next=f.add(registry);
        assert(next!=token&&registry->endpoint()->identity!=stale->identity);
    }
    {
        Fixture f;auto registry=f.make();
        for(size_t i=0;i<L::MaxRegistered;++i)f.add(registry);
        U::Token token=99;
        assert(registry->registerView([](Classification &){return Code::OK;},[](U::PublicRow &){return Code::OK;},token)==Code::OutputLimit&&!token);
        auto endpoint=registry->endpoint(true);
        auto result=U::capture(registry->context(),endpoint,ready,fixtureClock);
        assert(result.code==Code::OK&&result.snapshot&&result.snapshot->complete()&&result.snapshot->rows().size()==L::MaxRegistered);
        assert(f.reads==L::MaxRegistered&&f.classifications==2*L::MaxRegistered);
    }
    {
        Fixture f;auto registry=f.make();f.add(registry);auto endpoint=registry->endpoint(false);
        auto result=U::capture(registry->context(),endpoint,ready,fixtureClock);
        assert(result.code==Code::OK&&result.snapshot&&!result.snapshot->complete());
    }
    {
        Fixture f;auto registry=f.make();f.add(registry);auto endpoint=registry->endpoint(true);
        f.onRead=[] {throw std::runtime_error("fixture fault");};
        auto result=U::capture(registry->context(),endpoint,ready,fixtureClock);
        assert(result.code==Code::BackendUnavailable&&!result.snapshot);
    }
}
int main(){
    scope();revocation();lifetime();
    puts("SDK v2 local UI host: explicit sealed public scope only, exact native token/epoch rejoin, revoke/stale/foreign fail closed.");
}
