#import <Foundation/Foundation.h>
#import <JavaScriptCore/JavaScriptCore.h>
#include "../shared/jsruntime/TLinkJSUIReadinessBindings.h"
#include <cassert>
#include <cstdio>
namespace U=TLinkJSSDK::UIReady;
int main(){@autoreleasepool{
    U::Context expected;expected.owner={"PRIVATE_SESSION_CANARY","PRIVATE_RUN_CANARY",1};expected.target="PRIVATE_BUNDLE_CANARY";
    expected.pid=7654321;expected.birth=2233445566;expected.provider=1001;expected.scene=1002;expected.sceneGeneration=1003;
    expected.observationGeneration=1004;expected.authorityEpoch=1006;expected.privacyEpoch=1007;expected.geometry={414,736,1005};
    expected.ready=expected.authorized=expected.unlocked=expected.foreground=expected.readOnlyNoActivation=
        expected.secureClassifier=expected.ordinaryApp=U::Proof::Verified;
    U::Context live=expected;uint64_t time=100;unsigned metadata=0,classified=0;
    U::Stop stop=[]{return U::Code::OK;};U::Clock clock=[&]{return time;};
    auto provider=std::make_shared<U::Endpoint>();provider->identity=expected.provider;
    provider->current=[&](U::Context &out){out=live;return U::Code::OK;};
    provider->next=[](size_t index,U::Next &out){
        if(index>=3)out={U::NextKind::End,0,U::Proof::Verified};
        else out={U::NextKind::Entry,998877+uint64_t(index),U::Proof::Unknown};
        return U::Code::OK;
    };
    provider->classify=[&](U::Token token,U::ClassificationProof &out){
        ++classified;out={token==998877?U::Classification::Public:token==998878?U::Classification::Secure:U::Classification::Unknown,
            token,live.observationGeneration,live.authorityEpoch,live.privacyEpoch};return U::Code::OK;
    };
    provider->readPublic=[&](U::Token token,const U::ClassificationProof &proof,U::PublicRow &out){
        if(token!=998877||!U::publicProof(proof,token,live))return U::Code::Unverified;
        ++metadata;out={U::Role::Button,{10,20,30,40}};return U::Code::OK;
    };
    const U::EndpointPtr endpoint=provider;
    const auto captured=U::capture(expected,endpoint,stop,clock);
    assert(captured.code==U::Code::OK&&captured.snapshot&&classified==3&&metadata==1&&!captured.snapshot->complete());
    NSDictionary *reply=U::boxSnapshot(captured,expected,endpoint,stop,clock);
    assert([reply[@"ok"] boolValue]);
    NSDictionary *value=reply[@"value"];
    assert([value[@"rows"] count]==1&&[value[@"count"] unsignedIntegerValue]==1&&!value[@"excluded"]&&!value[@"scanned"]&&!value[@"rejected"]&&[value[@"partial"] boolValue]&&
        ![value[@"completePublicScope"] boolValue]&&![value[@"hitVerified"] boolValue]&&![value[@"deviceQualified"] boolValue]);
    NSData *encoded=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];
    NSString *json=[[NSString alloc] initWithData:encoded encoding:NSUTF8StringEncoding];
    for(NSString *canary in @[@"PRIVATE_SESSION_CANARY",@"PRIVATE_RUN_CANARY",@"PRIVATE_BUNDLE_CANARY",@"7654321",@"2233445566",@"998877",@"998878",@"1004",@"1006",@"1007"])
        assert([json rangeOfString:canary].location==NSNotFound);
    JSContext *context=[JSContext new];context[@"controlledSnapshot"]=reply;
    JSValue *result=[context evaluateScript:@"Object.keys(controlledSnapshot.value.rows[0]).sort().join(',')"];
    assert([[result toString] isEqual:@"bounds,index,role"]&&!context.exception);
    assert([[context evaluateScript:@"controlledSnapshot.value.rows[0].bounds.width===30 && controlledSnapshot.value.rows[0].role==='button' && !controlledSnapshot.value.completePublicScope"] toBool]);
    {auto parent=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(5),8);TLinkNativeBudgetScope scope(parent);
        NSDictionary *denied=U::boxSnapshot(captured,expected,endpoint,stop,clock);
        assert([denied[@"code"] isEqual:@"output_limit"]&&!denied[@"value"]);}
    live.sceneGeneration++;
    reply=U::boxSnapshot(captured,expected,endpoint,stop,clock);assert([reply[@"code"] isEqual:@"context_changed"]&&!reply[@"value"]);
    live=expected;time+=U::SnapshotTTLms+1;
    reply=U::boxSnapshot(captured,expected,endpoint,stop,clock);assert([reply[@"code"] isEqual:@"expired"]&&!reply[@"value"]);
    puts("UI readiness controlled Foundation/JSC sanitized numeric/role serializer PASS; no shipping provider or device qualification.");
}return 0;}
