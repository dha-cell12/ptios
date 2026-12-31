#import <Foundation/Foundation.h>
#import <JavaScriptCore/JavaScriptCore.h>
#include "../shared/jsruntime/TLinkJSUILocalHostCore.h"
#include "../shared/jsruntime/TLinkJSUIReadinessBindings.h"
#include "../shared/jsruntime/TLinkJSDeferredReadinessBindings.h"
#include <cassert>
#include <cstdio>

namespace U=TLinkJSSDK::UIReady;
namespace L=TLinkJSSDK::UILocalHost;
namespace D=TLinkJSSDK::DeferredReadiness;

#if defined(TLINK_SDK_AX_EXISTING_READ_LANE) && TLINK_SDK_AX_EXISTING_READ_LANE == 1
// Controlled linked-symbol fixture, never an AX or device provider.
static unsigned readLaneCalls=0;
static bool invalidEvidence=false;
FOUNDATION_EXPORT NSDictionary *TLinkAXInspectExistingReadLane(void) {
    ++readLaneCalls;
    return @{@"schema":@"ui_existing_read_lane_v1",@"ok":@YES,
        @"self_signed_claims":@{@"com.apple.private.accessibility.inspection":@YES,
            @"com.apple.accessibility.api":@NO,@"com.apple.private.accessibility.look-me-up-setup":@1,
            @"fixture_private_key":@"must not publish"},
        @"framework_already_loaded":@YES,@"snapshot_symbols":@YES,@"timeout_symbol":@YES,@"hit_test_symbol":@NO,
        @"activation_performed":@(invalidEvidence),@"metadata_read":@NO,@"authorization_verified":@NO,@"privacy_classifier_verified":@NO};
}
#endif

static void shippingUIClosed(){
    using O=TLinkJSSDK::Operation;
#if defined(TLINK_SDK_AX_EXISTING_READ_LANE) && TLINK_SDK_AX_EXISTING_READ_LANE == 1
    const unsigned before=readLaneCalls;
#endif
    for(const O operation:{O::UISnapshot,O::UIFind,O::UIAt,O::UITap,O::WaitElement,O::WaitElementGone}){
        NSDictionary *gate=D::closedFeature(operation);
        assert(gate&&![gate[@"apiAvailable"] boolValue]&&![gate[@"backendAvailable"] boolValue]&&![gate[@"authorized"] boolValue]&&
            [gate[@"reason"] isEqual:@"provider_not_migrated"]&&![gate[@"readiness"][@"productionGateOpen"] boolValue]);
        if(operation==O::UISnapshot){
            NSDictionary *probe=gate[@"readiness"][@"legacyReadLane"];
            assert([probe[@"schema"] isEqual:@"ui_existing_read_lane_v1"] &&
                [probe[@"activationPerformed"] isEqual:@NO] &&
                [probe[@"metadataRead"] isEqual:@NO] && [probe[@"authorizationVerified"] isEqual:@NO] &&
                [probe[@"privacyClassifierVerified"] isEqual:@NO]);
#if defined(TLINK_SDK_AX_EXISTING_READ_LANE) && TLINK_SDK_AX_EXISTING_READ_LANE == 1
            NSDictionary *claims=probe[@"selfSignedClaims"];
            assert([probe[@"probeAvailable"] isEqual:@YES]&&[probe[@"frameworkAlreadyLoaded"] isEqual:@YES]&&
                [probe[@"snapshotSymbols"] isEqual:@YES]&&[probe[@"timeoutSymbol"] isEqual:@YES]&&
                [probe[@"hitTestSymbol"] isEqual:@NO]&&claims.count==3&&[claims[@"inspection"] isEqual:@YES]&&
                [claims[@"accessibilityAPI"] isEqual:@NO]&&claims[@"lookupSetup"]==[NSNull null]);
#else
            assert([probe[@"probeAvailable"] isEqual:@NO]&&probe.count==6&&!probe[@"selfSignedClaims"]);
#endif
        }else assert(!gate[@"readiness"][@"legacyReadLane"]);
    }
#if defined(TLINK_SDK_AX_EXISTING_READ_LANE) && TLINK_SDK_AX_EXISTING_READ_LANE == 1
    assert(readLaneCalls==before+1);
    invalidEvidence=true;
    NSDictionary *denied=D::existingReadLaneEvidence();
    assert([denied[@"probeAvailable"] isEqual:@NO]&&denied.count==6&&!denied[@"selfSignedClaims"]&&
        [denied[@"activationPerformed"] isEqual:@NO]&&[denied[@"authorizationVerified"] isEqual:@NO]);
    invalidEvidence=false;
#endif
}
static U::Context context(){
    U::Context c;
    c.owner={"LOCAL_SESSION_CANARY","LOCAL_RUN_CANARY",7};
    c.target="com.tlinkauto.testhost";c.pid=12345;c.birth=87654321;
    c.scene=101;c.sceneGeneration=102;c.observationGeneration=103;
    c.authorityEpoch=104;c.privacyEpoch=105;c.geometry={414,736,106};
    c.ready=c.authorized=c.unlocked=c.foreground=c.readOnlyNoActivation=c.secureClassifier=c.ordinaryApp=U::Proof::Verified;
    return c; // Provider is assigned by the in-process registry, never script.
}
int main(){@autoreleasepool{
    shippingUIClosed(); // Positive local admission is not an SDK capability grant.
    U::Context live=context();uint64_t now=100;
    U::Stop stop=[]{return U::Code::OK;};U::Clock clock=[&]{return now;};
    auto current=[&](U::Context &out){out=live;return U::Code::OK;};
    auto main=[](){return NSThread.isMainThread;};
    auto host=L::Registry::create(live,current,main);assert(host);
    unsigned publicReads=0,privateReads=0,publicClassifications=0;
    U::Token first=0;
    assert(host->registerView([&](U::Classification &out){++publicClassifications;out=U::Classification::Public;return U::Code::OK;},
        [&](U::PublicRow &out){++publicReads;out={U::Role::Button,{10,20,40,30}};return U::Code::OK;},first)==U::Code::OK&&first);
    for(const auto classification:{U::Classification::Secure,U::Classification::Private,U::Classification::Unknown}){
        U::Token opaque=0;
        assert(host->registerView([classification](U::Classification &out){out=classification;return U::Code::OK;},
            [&](U::PublicRow &out){++privateReads;out={U::Role::StaticText,{80,90,30,20}};return U::Code::OK;},opaque)==U::Code::OK&&opaque&&opaque!=first);
    }
    auto endpoint=host->endpoint(true);assert(endpoint);
    const U::Context expected=host->context();
    auto captured=U::capture(expected,endpoint,stop,clock);
    assert(captured.code==U::Code::OK&&captured.snapshot&&captured.snapshot->rows().size()==1&&!captured.snapshot->complete());
    assert(publicReads==1&&publicClassifications>=2&&privateReads==0);
    NSDictionary *actual=U::boxSnapshot(captured,expected,endpoint,stop,clock);
    assert([actual[@"ok"] boolValue]);
    NSDictionary *value=actual[@"value"];
    assert([value[@"partial"] boolValue]&&![value[@"completePublicScope"] boolValue]&&[value[@"count"] isEqual:@1]);
    assert(!value[@"scanned"]&&!value[@"excluded"]&&!value[@"rejected"]&&![value[@"deviceQualified"] boolValue]);
    JSContext *js=[JSContext new];js[@"snapshot"]=actual;
    assert([[js evaluateScript:@"Object.keys(snapshot.value.rows[0]).sort().join(',')==='bounds,index,role' && snapshot.value.rows[0].role==='button' && snapshot.value.rows[0].bounds.x===10 && snapshot.value.partial===true"] toBool]&&!js.exception);
    NSData *encoded=[NSJSONSerialization dataWithJSONObject:actual options:0 error:nil];assert(encoded);
    NSString *json=[[NSString alloc] initWithData:encoded encoding:NSUTF8StringEncoding];assert(json);
    for(NSString *canary in @[@"LOCAL_SESSION_CANARY",@"LOCAL_RUN_CANARY",@"com.tlinkauto.testhost",@"12345",@"87654321"])
        assert(![json containsString:canary]);
    const U::Selector button{U::Role::Button,false,{}},missing{U::Role::Link,false,{}};
    auto found=U::find(captured.snapshot,expected,endpoint,button,stop,clock);
    assert(found.code==U::Code::OK&&found.state==U::MatchState::Candidate&&found.indexes.size()==1);
    auto at=U::at(captured.snapshot,expected,endpoint,{20,25},stop,clock);
    assert(at.code==U::Code::OK&&at.state==U::MatchState::Candidate&&at.indexes==found.indexes);
    auto wait=U::waitElement(captured.snapshot,expected,endpoint,button,false,stop,clock);
    assert(wait.code==U::Code::OK&&wait.state==U::WaitState::Present&&wait.satisfied);
    wait=U::waitElement(captured.snapshot,expected,endpoint,missing,true,stop,clock);
    assert(wait.code==U::Code::OK&&wait.state==U::WaitState::Unknown&&!wait.satisfied);
    const auto tap=U::proveTap(captured.snapshot,expected,endpoint,{20,25},{},{},{},stop,clock);
    assert(tap.code==U::Code::Unsupported&&!tap.admitted&&!tap.dispatched);
    assert(privateReads==0);
    host->close();
    actual=U::boxSnapshot(captured,expected,endpoint,stop,clock);
    assert(![actual[@"ok"] boolValue]&&!actual[@"value"]);

    live.observationGeneration++;live.authorityEpoch++;
    auto publicOnly=L::Registry::create(live,current,main);assert(publicOnly);
    U::Token token=0;
    assert(publicOnly->registerView([](U::Classification &out){out=U::Classification::Public;return U::Code::OK;},
        [](U::PublicRow &out){out={U::Role::StaticText,{60,70,20,10}};return U::Code::OK;},token)==U::Code::OK);
    const auto completeEndpoint=publicOnly->endpoint(true);assert(completeEndpoint);
    const auto completeContext=publicOnly->context();
    const auto complete=U::capture(completeContext,completeEndpoint,stop,clock);
    assert(complete.code==U::Code::OK&&complete.snapshot&&complete.snapshot->complete());
    wait=U::waitElement(complete.snapshot,completeContext,completeEndpoint,button,true,stop,clock);
    assert(wait.code==U::Code::OK&&wait.state==U::WaitState::AbsentInCompletePublicScope&&wait.satisfied);
    live.sceneGeneration++;
    actual=U::boxSnapshot(complete,completeContext,completeEndpoint,stop,clock);
    assert(![actual[@"ok"] boolValue]&&!actual[@"value"]);
    publicOnly->close();
    shippingUIClosed(); // Actual shared production gate is unchanged after the local lifecycle.
    std::puts("Local UI registration Foundation/JSC PASS: exact owned registered endpoint, public-only metadata, partial/complete wait, tap refusal, closure/scene drift; no UIKit/device claim.");
}return 0;}
