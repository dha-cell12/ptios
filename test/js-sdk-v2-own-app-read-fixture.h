#pragma once
#include "../shared/jsruntime/TLinkJSOwnAppReadSession.h"
#include <cassert>
namespace FixtureOwnApp {
namespace U=TLinkJSSDK::UIReady;namespace L=TLinkJSSDK::UILocalHost;namespace R=TLinkJSSDK::OwnAppRead;
struct Fixture {
    U::Context context;
    uint64_t tick=100;bool main=true,consenting=true;int publicReads=0,privateReads=0;
    std::shared_ptr<L::Registry> registry;U::EndpointPtr endpoint;U::Token buttonToken=0,secureToken=0;
    Fixture(bool mixed=false,bool complete=true,int64_t pid=123){
        context.owner={"OWN_SESSION_CANARY","OWN_RUN_CANARY",1};context.target="com.example.own-app";context.pid=pid;context.birth=86753;
        context.scene=11;context.sceneGeneration=context.observationGeneration=context.authorityEpoch=context.privacyEpoch=1;
        context.geometry={320,480,1};
        context.ready=context.authorized=context.unlocked=context.foreground=context.readOnlyNoActivation=context.secureClassifier=context.ordinaryApp=U::Proof::Verified;
        registry=L::Registry::create(context,[this](U::Context &out){out=context;return consenting?U::Code::OK:U::Code::PermissionDenied;},[this]{return main;});assert(registry);
        U::Token t=0;assert(registry->registerView([](U::Classification &out){out=U::Classification::Public;return U::Code::OK;},
            [this](U::PublicRow &out){++publicReads;out={U::Role::Button,{2,4,20,10}};return U::Code::OK;},t)==U::Code::OK);
        buttonToken=t;
        if(mixed){assert(registry->registerView([](U::Classification &out){out=U::Classification::Secure;return U::Code::OK;},
            [this](U::PublicRow &){++privateReads;return U::Code::Unverified;},t)==U::Code::OK);secureToken=t;}
        endpoint=registry->endpoint(complete);assert(endpoint);
    }
    U::Stop stop(){return [this]{return consenting?U::Code::OK:U::Code::PermissionDenied;};}
    U::Clock clock(){return [this]{return tick;};}
    auto open(uint64_t deadline=150){return R::Session::open(registry,context.owner,endpoint,stop(),clock(),deadline);}
};
}
