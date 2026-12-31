#include "js-sdk-v2-own-app-read-fixture.h"
#include <cstdio>
using namespace FixtureOwnApp;
int main(){
    {Fixture f(true);auto other=f.context.owner;other.run="foreign";
        assert(!R::Session::open(f.registry,other,f.endpoint,f.stop(),f.clock(),150));
        const auto impostor=std::make_shared<U::Endpoint>(*f.endpoint);
        assert(!R::Session::open(f.registry,f.context.owner,impostor,f.stop(),f.clock(),150));
        assert(!f.open(100)&&!f.open(5101));assert(f.publicReads==0&&f.privateReads==0);
        auto session=f.open();assert(session&&session->live());
        auto reject=[](const R::Result &){assert(false);return U::Code::OK;};
        U::Code foreign=U::Code::OK;std::thread wrong([&]{foreign=session->read(R::Query::Snapshot,U::Role::Invalid,{},reject);});wrong.join();
        assert(foreign==U::Code::OwnerMismatch&&!f.publicReads);
        assert(session->read(R::Query::At,U::Role::Invalid,{-1,0},reject)==U::Code::InvalidArgument);
        bool called=false;
        assert(session->read(R::Query::Snapshot,U::Role::Invalid,{},[&](const R::Result &r){
            assert(r.snapshot->rows().size()==1&&!r.snapshot->complete());called=true;
            assert(session->read(R::Query::Snapshot,U::Role::Invalid,{},reject)==U::Code::BackendUnavailable);
            return U::Code::OK;
        })==U::Code::OK&&called);
        for(auto query:{R::Query::Find,R::Query::At})assert(session->read(query,U::Role::Button,{4,6},[](const R::Result &r){
            assert(r.match==U::MatchState::Candidate&&r.indexes.size()==1&&r.indexes[0]==0);return U::Code::OK;
        })==U::Code::OK);
        assert(session->read(R::Query::Present,U::Role::Button,{},[](const R::Result &r){
            assert(r.satisfied&&r.observation==U::WaitState::Present);return U::Code::OK;
        })==U::Code::OK);
        assert(session->read(R::Query::Gone,U::Role::Image,{},[](const R::Result &r){
            assert(!r.satisfied&&r.observation==U::WaitState::Unknown);return U::Code::OK;
        })==U::Code::OK);
        assert(!f.privateReads&&f.publicReads==5);
        session->close();assert(!session->live());
        assert(session->read(R::Query::Find,U::Role::Button,{},reject)==U::Code::Cancelled);
    }
    {Fixture f;auto s=f.open();assert(s);
        for(size_t i=0;i<R::MaxQueries;++i)assert(s->read(R::Query::Gone,U::Role::Image,{},[](const R::Result &r){
            assert(r.satisfied&&r.observation==U::WaitState::AbsentInCompletePublicScope);return U::Code::OK;
        })==U::Code::OK);
        assert(s->read(R::Query::Gone,U::Role::Image,{},[](const R::Result &){return U::Code::OK;})==U::Code::OutputLimit);
        assert(size_t(f.publicReads)==R::MaxQueries);
    }
    for(int fault=0;fault<6;++fault){Fixture f;auto s=f.open();assert(s);
        auto expected=U::Code::ContextChanged;
        if(fault==0)expected=U::Code::Timeout;else if(fault==1)expected=U::Code::PermissionDenied;
        else if(fault==2)expected=U::Code::BackendUnavailable;else if(fault==4)expected=U::Code::Cancelled;else if(fault==5)expected=U::Code::OwnerMismatch;
        const auto result=s->read(R::Query::Snapshot,U::Role::Invalid,{},[&](const R::Result &){
            switch(fault){case 0:f.tick=150;break;case 1:f.consenting=false;break;case 2:f.tick=99;break;
                case 3:++f.context.privacyEpoch;break;case 4:f.registry->close();break;case 5:f.context.owner.run="new-owner";break;}
            return U::Code::OK;
        });assert(result==expected);
    }
    for(bool mixed:{false,true}){
        Fixture f(mixed);auto s=f.open();assert(s);
        namespace C=TLinkJSSDK::UISelectorCompat;
        R::DeclaredFields publicFields;publicFields.token=f.buttonToken;publicFields.visible=U::Proof::Verified;
        publicFields.label={true,"Public button"};publicFields.value={true,""};publicFields.identifier={true,"public-button"};
        std::vector<R::DeclaredFields> declared{publicFields};
        if(mixed){auto secret=publicFields;secret.token=f.secureToken;secret.label={true,"Secret"};declared.push_back(secret);}
        C::Selector query;query.role=U::Role::Button;query.text="Public button";query.mode=C::Mode::Exact;
        auto compare=[&](C::Criterion criterion,const std::string &candidate){
            return candidate==(criterion==C::Criterion::Text?query.text:query.identifier);
        };
        auto publish=[&](const C::Result &r,const U::Context &,const U::EndpointPtr &,const U::Stop &,const U::Clock &){
            assert(r.state==C::State::Present&&r.countComplete==!mixed);
            assert(C::wait(r,false).satisfied&&!C::wait(r,true).satisfied);
            assert(r.selectedRow==(mixed?U::MaxRows:0));return U::Code::OK;
        };
        assert(s->select(query,declared,compare,publish)==U::Code::OK&&f.publicReads==1&&f.privateReads==0);
        query.text="Secret";
        assert(s->select(query,declared,compare,[&](const C::Result &r,const U::Context &,const U::EndpointPtr &,const U::Stop &,const U::Clock &){
            assert(r.state==(mixed?C::State::Unknown:C::State::AbsentInCompleteScope));
            assert(C::wait(r,true).satisfied==!mixed);return U::Code::OK;
        })==U::Code::OK&&f.privateReads==0);
        auto duplicated=declared;duplicated.push_back(publicFields);
        const int reads=f.publicReads;
        assert(s->select(query,duplicated,compare,publish)==U::Code::InvalidArgument&&f.publicReads==reads);
        query.text="Public button";
        assert(s->select(query,declared,compare,[&](const C::Result &,const U::Context &,const U::EndpointPtr &,const U::Stop &,const U::Clock &){
            ++f.context.privacyEpoch;return U::Code::OK;
        })==U::Code::ContextChanged&&f.privateReads==0);
    }
    std::puts("Own-app UI session: sealed capability identity, owner/thread/clock/consent, fresh observations, no protected metadata, quota and final rejoin PASS.");
}
