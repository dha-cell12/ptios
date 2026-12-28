#include "../shared/jsruntime/TLinkJSAppCore.h"
#include "fixtures/app-query-index-reference.h"
#include <random>
#include <cassert>
#include <cstdio>
#include <stdexcept>
using namespace TLinkJSSDK;
using namespace TLinkJSSDK::App;
namespace Q=TLinkAppQueries;namespace B=TLinkAppQueriesBackend;
static B::Registration registration(const std::string &bid,const std::string &directory){
    B::Registration r;r.bundleId=bid;r.directory=directory;r.executableName="Runner";r.primary=true;
    r.directoryStamp.inode=1;r.infoStamp.inode=2;r.infoStamp.size=128;return r;
}
struct Backend {
    Q::Support support=Q::Support::Reported;unsigned inventories=0,rechecks=0;
    std::vector<B::Registration> rows{::registration("test.b","/private/B.app"),::registration("test.a","/private/A.app")};
    std::function<void()> registryHook;
    std::function<void(B::Registration &)> freshHook;
    std::string failedRegistration;std::vector<std::string> lookupOrder;
    Q::Support registry(std::vector<B::Registration> &out,const std::function<bool()> &){++inventories;out=rows;if(registryHook)registryHook();return support;}
    bool registration(const std::string &bid,B::Registration &out,const std::function<bool()> &){
        ++rechecks;lookupOrder.push_back(bid);for(const auto &row:rows)if(row.bundleId==bid){out=row;if(freshHook)freshHook(out);return bid!=failedRegistration;}return false;
    }
};
static void observations(){
    Catalog out;const std::function<bool()> live=[]{return false;};
    {Backend b;assert(observeCatalog(b,64,out,live)==CatalogOutcome::Reported&&valid(out,64));
        assert((out.bundles==std::vector<std::string>{"test.a","test.b"})&&b.rechecks==2&&!out.truncated);}
    {Backend b;assert(observeCatalog(b,1,out,live)==CatalogOutcome::Reported&&out.truncated&&out.bundles.size()==1&&b.rechecks==1);}
    {Backend b;b.rows.clear();assert(observeCatalog(b,64,out,live)==CatalogOutcome::Reported&&out.bundles.empty()&&!out.truncated);}
    {Backend b;b.rows.push_back(b.rows[0]);assert(observeCatalog(b,64,out,live)==CatalogOutcome::Reported&&out.bundles.size()==2&&out.ambiguous==0);}
    {Backend b;auto conflicting=b.rows[0];++conflicting.infoStamp.inode;b.rows.push_back(conflicting);
        assert(observeCatalog(b,64,out,live)==CatalogOutcome::Reported&&out.bundles.size()==1&&out.ambiguous==2);}
    {Backend b;b.rows[1].directory=b.rows[0].directory;
        assert(observeCatalog(b,64,out,live)==CatalogOutcome::Reported&&out.bundles.empty()&&out.ambiguous==2&&b.rechecks==0);}
    {Backend b;b.rows[0].primary=false;assert(observeCatalog(b,64,out,live)==CatalogOutcome::Reported&&out.rejected==1&&out.bundles.size()==1);}
    {Backend b;b.rows.resize(Q::MaxCandidates+1,b.rows[0]);assert(observeCatalog(b,64,out,live)==CatalogOutcome::Unavailable&&b.rechecks==0);}
    {Backend b;b.support=Q::Support::Unsupported;assert(observeCatalog(b,64,out,live)==CatalogOutcome::Unsupported);}
    {Backend b;b.support=Q::Support::Unavailable;assert(observeCatalog(b,64,out,live)==CatalogOutcome::Unavailable);}
    {Backend b;b.freshHook=[](B::Registration &r){++r.infoStamp.inode;};assert(observeCatalog(b,64,out,live)==CatalogOutcome::Changed&&out.bundles.empty());}
    {Backend b;b.failedRegistration="test.b";assert(observeCatalog(b,64,out,live)==CatalogOutcome::Changed&&out.bundles.empty()&&b.rechecks==2);}
    {Backend b;bool stop=false;b.failedRegistration="test.a";b.freshHook=[&](B::Registration &){stop=true;};
        assert(observeCatalog(b,64,out,[&]{return stop;})==CatalogOutcome::Stopped&&out.bundles.empty()&&b.rechecks==1);}
    {Backend b;assert(observeCatalog(b,0,out,live)==CatalogOutcome::Invalid&&b.inventories==0);}
    {Backend b;assert(observeCatalog(b,65,out,live)==CatalogOutcome::Invalid&&b.inventories==0);}
    {Backend b;assert(observeCatalog(b,64,out,[]{return true;})==CatalogOutcome::Stopped&&b.inventories==0);}
    {Backend b;bool stop=false;b.registryHook=[&]{stop=true;};assert(observeCatalog(b,64,out,[&]{return stop;})==CatalogOutcome::Stopped&&b.rechecks==0);}
    {Backend b;bool stop=false;b.freshHook=[&](B::Registration &){stop=true;};assert(observeCatalog(b,64,out,[&]{return stop;})==CatalogOutcome::Stopped&&out.bundles.empty());}
    Catalog bad;bad.bundles={"test.b","test.a"};assert(!valid(bad,64));bad.bundles={"test.a","test.a"};assert(!valid(bad,64));
    bad.bundles.clear();bad.truncated=true;assert(!valid(bad,64));bad.truncated=false;bad.rejected=Q::MaxCandidates;bad.ambiguous=1;assert(!valid(bad,64));
}
static void profileCatalog(){
    namespace P=TLinkAppQueryProfile;
    Backend b;auto invalid=b.rows.front();invalid.primary=false;b.rows.push_back(invalid);
    Catalog out;P::Scope scope;const std::function<bool()> live=[]{return false;};
    assert(observeCatalog(b,64,out,live)==CatalogOutcome::Reported);
    const auto snap=scope.finish();
    const auto counter=[&](P::Counter c){return snap.counters[size_t(c)];};
    const auto calls=[&](P::Stage stage){return snap.stages[size_t(stage)].calls;};
    assert(counter(P::Counter::RegistryRows)==3&&counter(P::Counter::CatalogRows)==2&&
        counter(P::Counter::RejectedRows)==1&&counter(P::Counter::RegistrationRechecks)==2&&
        calls(P::Stage::Registry)==1&&calls(P::Stage::Index)==1&&calls(P::Stage::RegistrationRecheck)==2);
}
static void differentialCatalog(){
    auto compare=[](Backend &source,size_t limit,unsigned cancelAt){
        Backend before=source,after=source;Catalog oldResult,newResult;
        unsigned oldChecks=0,newChecks=0;
        auto oldStop=[&]{return cancelAt&&++oldChecks>=cancelAt;};
        auto newStop=[&]{return cancelAt&&++newChecks>=cancelAt;};
        const auto oldCode=observeCatalogReference(before,limit,oldResult,oldStop);
        const auto newCode=observeCatalog(after,limit,newResult,newStop);
        assert(oldCode==newCode&&before.inventories==after.inventories&&before.rechecks==after.rechecks&&
            before.lookupOrder==after.lookupOrder&&oldChecks==newChecks);
        assert(oldResult.bundles==newResult.bundles&&oldResult.rejected==newResult.rejected&&
            oldResult.ambiguous==newResult.ambiguous&&oldResult.truncated==newResult.truncated);
    };
    std::mt19937 random(0x6138u);
    for(unsigned seed=0;seed<800;++seed){
        Backend b;b.rows.clear();const size_t count=seed%40==0?Q::MaxCandidates:random()%96;
        for(size_t n=0;n<count;++n){
            const unsigned key=random()%20,dir=random()%25;
            auto row=registration("test.app"+std::to_string(seed%3==0?n:key),
                "/private/"+std::string(seed%19==0?240:1,'a')+std::to_string(seed%3==0?n:dir)+".app");
            switch(random()%12){
                case 0:row.primary=false;break;case 1:row.infoStamp.inode=0;break;
                case 2:row.executableName="Other";break;case 3:++row.directoryStamp.inode;break;
                case 4:if(!b.rows.empty())row=b.rows[random()%b.rows.size()];break;
                default:break;
            }
            b.rows.push_back(std::move(row));
        }
        std::shuffle(b.rows.begin(),b.rows.end(),random);
        const size_t limit=std::array<size_t,3>{{1,16,64}}[seed%3];
        if(seed%7==0&&!b.rows.empty())b.failedRegistration=b.rows[random()%b.rows.size()].bundleId;
        compare(b,limit,0);compare(b,limit,1+random()%120);
    }
    // Unique long-common-prefix rows at the exact maximum force the full
    // worst-case old scan, including groups beyond the reply limit.
    Backend large;large.rows.clear();
    for(size_t n=0;n<Q::MaxCandidates;++n)large.rows.push_back(registration("test.long"+std::to_string(n),
        "/private/"+std::string(400,'a')+std::to_string(n)+".app"));
    compare(large,64,0);
    // A nonrepresentative row of an already conflicting bundle must still
    // poison any other bundle claiming that directory.
    Backend hidden;hidden.rows={registration("test.a","/private/A.app"),registration("test.z","/private/Z.app"),
        registration("test.z","/private/A.app"),registration("test.b","/private/B.app")};
    compare(hidden,1,0);compare(hidden,64,0);
}
struct Rig {
    Code licensed=Code::OK,stopped=Code::OK,supported=Code::OK;uint64_t clock=100;unsigned calls=0;
    Catalog value;ProviderPtr provider;std::function<void(const std::function<bool()> &)> hook;
    explicit Rig(Platform platform){
        value.bundles={"test.fixture"};Endpoint endpoint;endpoint.platform=platform;
        endpoint.authorizeList=[this]{return licensed;};endpoint.support=[this](Operation op){assert(op==Operation::AppList);return supported;};
        endpoint.list=[this](size_t,Catalog &out,const std::function<bool()> &stop){++calls;if(hook)hook(stop);out=value;return Code::OK;};
        installEndpoint(std::move(endpoint));provider=nativeProvider(platform==Platform::Rootfull?"rootfull":"trollstore","native");assert(provider);
    }
    Result run(size_t limit=64){return provider->list(limit,[this]{return stopped;},[this]{return clock;});}
};
int main(){
    observations();differentialCatalog();profileCatalog();
    for(Platform platform:{Platform::Rootfull,Platform::TrollStore}){
        Rig rig(platform);assert(rig.provider->availability(Operation::AppList)==Code::OK&&rig.provider->availability()==Code::Unsupported);
        assert(rig.provider->availability(Operation::AppInfo)==Code::Unsupported&&rig.provider->availability(Operation::AppState)==Code::Unsupported);
        assert(!nativeProvider("rootfull","helper")&&!nativeProvider("trollstore","helper"));
        assert(rig.run().code==Code::OK&&rig.calls==1);assert(rig.run(0).code==Code::InvalidArgument&&rig.run(65).code==Code::InvalidArgument&&rig.calls==1);
        rig.supported=Code::Unsupported;assert(rig.run().code==Code::Unsupported&&rig.calls==1);rig.supported=Code::OK;
        rig.licensed=Code::LicenseRequired;assert(rig.run().code==Code::LicenseRequired&&rig.calls==1);rig.licensed=Code::OK;
        rig.stopped=Code::OwnerMismatch;assert(rig.run().code==Code::OwnerMismatch&&rig.calls==1);rig.stopped=Code::OK;
        assert(rig.provider->list(64,Stop{}).code==Code::Cancelled&&rig.calls==1);
        {Q::BindingAdmission a,b;assert(rig.run().code==Code::Busy&&rig.calls==1);}
        {Q::Admission a,b;assert(rig.run().code==Code::Busy&&rig.calls==1);}
        rig.value.bundles={"test.b","test.a"};assert(rig.run().code==Code::BackendUnavailable);rig.value.bundles.clear();assert(rig.run().code==Code::OK);
        rig.hook=[&](const std::function<bool()> &stop){rig.licensed=Code::LicenseRequired;assert(stop());rig.licensed=Code::OK;};assert(rig.run().code==Code::LicenseRequired);
        rig.hook=[&](const std::function<bool()> &stop){rig.stopped=Code::Cancelled;assert(stop());rig.stopped=Code::OK;};assert(rig.run().code==Code::Cancelled);
        rig.hook=[&](const std::function<bool()> &){rig.clock+=1999;};const auto near=rig.run();
        assert(near.code==Code::OK&&near.completedMs-near.startedMs==1999);
        rig.hook=[&](const std::function<bool()> &stop){rig.clock+=2000;assert(stop());};assert(rig.run().code==Code::Timeout);
        rig.hook=[&](const std::function<bool()> &){--rig.clock;};assert(rig.run().code==Code::BackendUnavailable);
        rig.hook=[](const std::function<bool()> &){throw std::runtime_error("fixture");};assert(rig.run().code==Code::BackendUnavailable);
        assert(!Q::pending()&&!Q::bindingPending());
        rig.hook=[&](const std::function<bool()> &){rig.provider->close();};assert(rig.run().code==Code::Cancelled);
        const auto old=rig.calls;assert(rig.run().code==Code::Cancelled&&rig.calls==old);
    }
    {Rig old(Platform::Rootfull);Rig next(Platform::Rootfull);assert(old.run().code==Code::ContextChanged&&old.calls==0);}
    assert(!Q::pending()&&!Q::bindingPending());
    puts("SDK v2 app.list bounded catalog sorting/dedup/conflicts/freshness, admission and run lifecycle PASS; device unqualified.");
}
