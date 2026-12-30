#import <Foundation/Foundation.h>
#include "../shared/jsruntime/TLinkJSClipboardReadinessCore.h"
#include "../shared/TLinkClipboardMetadataNative.h"
#include <cassert>
#include <cstdio>

namespace R=TLinkJSSDK::ClipboardReadiness;
namespace M=TLinkClipboardMetadata;
using R::Code;

namespace {
struct Fixture {
    const R::Owner owner{1,2,3};
    R::Evidence evidence;
    uint64_t now=1000;
    unsigned acquisitions=0,getters=0,generationReads=0,probes=0,boxings=0,serializations=0;
    NSInteger items=1;
    NSArray *types=@[@"public.text",@"com.fixture.private.type"];
    bool stopped=false,afterAcquire=false,generationDrift=false,afterIssueRevocation=false;
    bool afterRead=false,afterBox=false,afterSerialize=false;
    unsigned revokeAfterGetter=0,revokeBeforeGetter=0;
    Fixture(){
        evidence.owner=owner;
        evidence.application=evidence.foregroundApplication=evidence.boardOwnerApplication=11;
        evidence.foregroundEpoch=12;evidence.permissionEpoch=13;evidence.boardIdentity=14;evidence.boardEpoch=15;
        evidence.foregroundActive=evidence.explicitUserIntent=true;
        evidence.scope=R::Scope::ControlledAppOwnedNamed;evidence.consent=R::Consent::Explicit;
    }
    void revoke(){evidence.consent=R::Consent::Denied;++evidence.permissionEpoch;}
    R::Probe probe(){return [&]{
        ++probes;
        if(acquisitions&&revokeBeforeGetter&&getters+1==revokeBeforeGetter)revoke();
        return evidence;
    };}
    R::Stop stop(){return [&]{return stopped;};}
    R::Clock clock(){return [&]{return now;};}
    void getter(){
        assert(NSThread.isMainThread);++getters;
        if(getters==revokeAfterGetter)revoke();
    }
};
}
@interface TLinkClipboardReadinessMockBoard:NSObject<TLinkClipboardMetadataBoard>
@property(nonatomic,assign) void *fixture;
@end
@implementation TLinkClipboardReadinessMockBoard
-(NSInteger)changeCount{
    auto &f=*static_cast<Fixture *>(self.fixture);f.getter();
    ++f.generationReads;
    return f.generationDrift&&f.generationReads>1?8:7;
}
-(NSInteger)numberOfItems{
    auto &f=*static_cast<Fixture *>(self.fixture);f.getter();return f.items;
}
-(NSArray *)pasteboardTypes{
    auto &f=*static_cast<Fixture *>(self.fixture);f.getter();return f.types;
}
@end
namespace {
static id controlledBoard(void *context){
    assert(NSThread.isMainThread&&context);
    auto &f=*static_cast<Fixture *>(context);++f.acquisitions;
    TLinkClipboardReadinessMockBoard *board=[TLinkClipboardReadinessMockBoard new];board.fixture=context;
    if(f.afterAcquire)f.revoke();
    return board;
}
struct Read {Code code=Code::BackendUnavailable;NSDictionary *value=nil;};
// Only the controlled synthetic adapter under test uses this positive seam.
// No actual UI board factory, app permission grant, service or runtime binding.
static Read controlledRead(Fixture &f){
    @autoreleasepool{
        const auto issued=R::issue(f.owner,f.probe(),f.stop(),f.clock());
        if(issued.code!=Code::OK)return {issued.code,nil};
        if(f.afterIssueRevocation)++f.evidence.permissionEpoch;
        R::Guard guard(issued.receipt,f.owner,f.probe(),f.stop(),f.clock());
        Code code=guard.check();if(code!=Code::OK)return {code,nil};
        const auto raw=TLinkReadClipboardMetadata([&]{return guard.access();},f.stop(),controlledBoard,&f);
        if(f.afterRead)f.revoke();
        code=guard.check();if(code!=Code::OK)return {code,nil};
        const auto normalized=M::normalize(raw);
        if(!normalized.metadataKnown)return {
            normalized.availability==M::State::Inconsistent?Code::ContextChanged:Code::BackendUnavailable,nil};
        ++f.boxings;
        NSDictionary *value=TLinkClipboardMetadataResult(raw,f.now,f.now);
        if(f.afterBox)f.revoke();
        code=guard.check();if(code!=Code::OK)return {code,nil};
        ++f.serializations;
        NSData *json=[NSJSONSerialization dataWithJSONObject:value options:0 error:nil];
        if(!json||json.length>4096)return {Code::BackendUnavailable,nil};
        if(f.afterSerialize)f.revoke();
        code=guard.check();
        return code==Code::OK?Read{Code::OK,value}:Read{code,nil};
    }
}
static void refused(Fixture &f,Code code,unsigned acquisitions,unsigned getters){
    const auto result=controlledRead(f);
    assert(result.code==code&&!result.value&&f.acquisitions==acquisitions&&f.getters==getters);
}
}
int main(){@autoreleasepool{
    Fixture f;const auto success=controlledRead(f);
    assert(success.code==Code::OK&&success.value&&f.acquisitions==1&&f.getters==5&&f.boxings==1&&f.serializations==1);
    NSDictionary *value=success.value;
    assert([value[@"availability"] isEqual:@"available"]&&[value[@"changeCount"] isEqual:@"7"]&&[value[@"itemCount"] isEqual:@"1"]);
    assert(([value[@"representationKinds"] isEqual:@[@"text",@"other"]]));
    assert([value[@"representationKindsKnown"] boolValue]&&![value[@"reportedEmpty"] boolValue]);
    assert(![value[@"contentIncluded"] boolValue]&&![value[@"rawTypeIdentifiersIncluded"] boolValue]&&
        ![value[@"verified"] boolValue]&&![value[@"deviceQualified"] boolValue]&&![value[@"atomic"] boolValue]);
    NSString *encoded=[[NSString alloc] initWithData:[NSJSONSerialization dataWithJSONObject:value options:0 error:nil] encoding:NSUTF8StringEncoding];
    assert(![encoded containsString:@"com.fixture.private.type"]);
    assert([value[@"imageDimensions"][@"status"] isEqual:@"unsupported"]);
    for(unsigned i=0;i<6;++i){
        Fixture denied;
        Code code=Code::PermissionDenied;
        switch(i){
            case 0:denied.evidence.consent=R::Consent::Denied;break;
            case 1:denied.evidence.consent=R::Consent::Unknown;code=Code::Unsupported;break;
            case 2:denied.evidence.scope=R::Scope::General;code=Code::Unsupported;break;
            case 3:denied.evidence.foregroundApplication++;code=Code::OwnerMismatch;break;
            case 4:denied.afterIssueRevocation=true;code=Code::ContextChanged;break;
            case 5:denied.stopped=true;code=Code::Cancelled;break;
        }
        refused(denied,code,0,0);assert(!denied.boxings&&!denied.serializations);
    }
    Fixture afterAcquire;afterAcquire.afterAcquire=true;
    refused(afterAcquire,Code::PermissionDenied,1,0);assert(!afterAcquire.boxings);
    for(unsigned at=1;at<=5;++at){
        Fixture before;before.revokeBeforeGetter=at;
        refused(before,Code::PermissionDenied,1,at-1);assert(!before.boxings&&!before.serializations);
        Fixture after;after.revokeAfterGetter=at;
        refused(after,Code::PermissionDenied,1,at);assert(!after.boxings&&!after.serializations);
    }
    Fixture readLoss;readLoss.afterRead=true;refused(readLoss,Code::PermissionDenied,1,5);assert(!readLoss.boxings);
    Fixture boxLoss;boxLoss.afterBox=true;refused(boxLoss,Code::PermissionDenied,1,5);assert(boxLoss.boxings==1&&!boxLoss.serializations);
    Fixture serializeLoss;serializeLoss.afterSerialize=true;refused(serializeLoss,Code::PermissionDenied,1,5);
    assert(serializeLoss.boxings==1&&serializeLoss.serializations==1);
    Fixture drift;drift.generationDrift=true;refused(drift,Code::ContextChanged,1,5);assert(!drift.boxings);
    Fixture excessive;excessive.items=M::MaxItems+1;refused(excessive,Code::BackendUnavailable,1,2);
    NSMutableArray *large=[NSMutableArray array];for(size_t i=0;i<M::MaxTypes+1;++i)[large addObject:@"public.text"];
    Fixture excessTypes;excessTypes.types=large;refused(excessTypes,Code::BackendUnavailable,1,3);
    puts("Clipboard readiness Apple stand-in PASS: positive controlled synthetic metadata only, no acquire on denial, revoke before/after each getter/boxing/serialization, no partial publication.");
}}
