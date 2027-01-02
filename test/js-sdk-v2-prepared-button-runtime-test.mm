#import <Foundation/Foundation.h>
#include "../shared/TLinkAXV1ButtonBindings.h"
#include "../shared/TLinkAXSnapshotOutput.h"
#include <cassert>
#include <cstdio>

namespace L=TLinkAXExistingReadLane;
using Status=L::PreparedButtonResult;
static unsigned contexts=0,queries=0;
static int scenario=0;
static std::shared_ptr<TLinkNativeCancellation> cancellation;
static const pid_t FixturePID=42;
NSDictionary *TLinkAXCopyFrontmostContext(void){
    ++contexts;
    return @{@"ok":@YES,@"bundle_id":@"com.apple.calculator",
        @"pid":@(scenario==6&&contexts==2?FixturePID+1:FixturePID)};
}
BOOL TLinkAXResultSucceeded(NSDictionary *reply){return [reply[@"ok"] isEqual:@YES];}
BOOL TLinkAXResultCompleteForAction(NSDictionary *reply){
    return TLinkAXResultSucceeded(reply)&&[reply[@"partial"] isEqual:@NO]&&[reply[@"truncated"] isEqual:@NO];
}
NSDictionary *TLinkAXFindElement(pid_t pid,NSString *bundle,NSDictionary *selector){
    ++queries;
    assert(pid==FixturePID&&[bundle isEqual:@"com.apple.calculator"]);
    assert([selector[@"text"] isEqual:@"7"]&&[selector[@"role"] isEqual:@"button"]&&
        [selector[@"match"] isEqual:@"exact"]&&[selector[@"allowLocked"] isEqual:@NO]&&
        [selector[@"visibleOnly"] isEqual:@YES]&&[selector[@"clickableOnly"] isEqual:@YES]);
    // Real V1 charges base64 snapshot estimates, not the eventual one-row
    // projection. The previous 64 KiB fake never reproduced this failure.
    size_t total=0,wire=0;
    for(size_t row=0;row<24;++row){
        size_t next=0;
        assert(TLinkAXSnapshotOutput::AppendRow(800,total,next,wire));
        assert(TLinkNativeOutputAllowed(wire));
        total=next;
    }
    assert(wire>2048&&!TLinkCurrentNativeBudget()->capturesResponse());
    if(scenario==10){
        assert(!TLinkNativeOutputAllowed(TLinkNativeBudget::AXSnapshotScratchLimit+1));
        return @{@"ok":@NO,@"partial":@YES};
    }
    if(scenario==7)cancellation->cancel();
    if(scenario==8)@throw [NSException exceptionWithName:@"fixture" reason:nil userInfo:nil];
    if(scenario==9)return @{@"ok":@NO};
    const BOOL absent=scenario==1;
    return @{@"ok":@YES,@"bundle_id":bundle,@"pid":@(pid),@"context_changed":@NO,
        @"partial":@(scenario==2),@"truncated":@NO,@"found":@(!absent),
        @"match_count":@(absent?0:scenario==3?2:1),
        @"element":@{@"label":scenario==4?@"8":@"7",@"role":@"button",
            @"visible":@YES,@"clickable":@(scenario!=5)}};
}
static Status query(NSString *bundle=@"com.apple.calculator",NSString *digit=@"7"){
    return static_cast<Status>(TLinkAXReadPreparedCalculatorButton(FixturePID,bundle,digit));
}
int main(){
    @autoreleasepool {
        cancellation=std::make_shared<TLinkNativeCancellation>();
        auto budget=std::make_shared<TLinkNativeBudget>(cancellation,TLinkNativeDeadline(30),65536);
        TLinkNativeBudgetScope scope(budget);
        assert(query()==Status::NotPrepared&&contexts==0&&queries==0);
        assert(query(@"com.apple.mobiletimer")==Status::Failed&&queries==0);
        assert(query(@"com.apple.calculator",@"7\n")==Status::Failed&&queries==0);
        {auto initialized=L::preparationGate().enterLegacy();assert(initialized.owns_lock());}
        for(scenario=0;scenario<=10;++scenario){
            cancellation=std::make_shared<TLinkNativeCancellation>();
            auto parent=std::make_shared<TLinkNativeBudget>(cancellation,TLinkNativeDeadline(2),2048);
            TLinkNativeBudgetScope iteration(parent);
            contexts=queries=0;
            const Status expected[]={Status::Found,Status::Absent,Status::Incomplete,Status::Ambiguous,Status::Failed,
                Status::Failed,Status::ContextChanged,Status::Failed,Status::Failed,Status::Failed,Status::OutputLimit};
            assert(query()==expected[scenario]&&queries==1);
            assert(TLinkCurrentNativeBudget()==parent);
            if(scenario!=7)assert(!parent->stopped()&&parent->outputAllowed(2048));
        }
        contexts=queries=0;
        auto stopped=std::make_shared<TLinkNativeCancellation>();stopped->cancel();
        TLinkNativeBudgetScope cancelled(std::make_shared<TLinkNativeBudget>(stopped,TLinkNativeDeadline(2),65536));
        assert(query()==Status::Failed&&queries==0&&contexts==0);
    }
    std::puts("SDK v2 prepared native V1 selector: scoped validation, exactly one query, complete unique match, stale/context/stop/fault refusal PASS; controlled fixture only.");
}
