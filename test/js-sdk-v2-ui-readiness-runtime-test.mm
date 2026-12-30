#import <Foundation/Foundation.h>
#import <JavaScriptCore/JavaScriptCore.h>
#include "../shared/jsruntime/TLinkJSUIReadinessBindings.h"
#include "../shared/jsruntime/TLinkJSUISelectorCompatBindings.h"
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
    // The V1 selector matcher is used on an explicitly approved public descriptor,
    // never on the excluded native candidates or on live raw AX attributes.
    namespace C=TLinkJSSDK::UISelectorCompat;
    C::Descriptor descriptor;
    descriptor.context=expected;
    descriptor.proof={U::Classification::Public,998877,expected.observationGeneration,expected.authorityEpoch,expected.privacyEpoch};
    descriptor.visible=U::Proof::Verified;descriptor.clickable=U::Proof::Verified;
    descriptor.label={true,u8"\u0110\u1ed3ng \u00fd"};descriptor.value={true,""};descriptor.identifier={true,"public.confirm"};
    const auto named=C::findNative(@{@"text":@"\u0110\u1ed2NG",@"match":@"prefix",@"role":@"button"},captured.snapshot,expected,endpoint,{descriptor},stop,clock);
    assert(named.code==U::Code::OK&&named.state==C::State::Present&&named.selectedRow==U::MaxRows);
    NSDictionary *selectorReply=C::box(named,expected,endpoint,stop,clock);
    assert([selectorReply[@"ok"] isEqual:@YES]&&[selectorReply[@"value"][@"state"] isEqual:@"present"]&&
        !selectorReply[@"value"][@"candidate"]&&!selectorReply[@"value"][@"matchCount"]);
    NSData *selectorBytes=[NSJSONSerialization dataWithJSONObject:selectorReply options:0 error:nil];
    NSString *selectorJSON=[[NSString alloc] initWithData:selectorBytes encoding:NSUTF8StringEncoding];
    assert([selectorJSON rangeOfString:@"public.confirm"].location==NSNotFound);
    const auto absent=C::findNative(@{@"identifier":@"missing",@"match":@"exact"},captured.snapshot,expected,endpoint,{descriptor},stop,clock);
    assert(absent.state==C::State::Unknown&&!C::wait(absent,true).satisfied);
    for(NSDictionary *bad in @[@{},@{@"role":@"button",@"index":@YES},@{@"text":@"a",@"index":@1.5},
            @{@"text":@"a",@"caseSensitive":@1},@{@"text":@"a",@"extra":@YES},@{@"role":@"button",@"match":@"bad"}])
        assert(C::findNative(bad,captured.snapshot,expected,endpoint,{descriptor},stop,clock).code==U::Code::InvalidArgument);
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
