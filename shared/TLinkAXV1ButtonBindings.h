#pragma once
#include "TLinkAXExistingReadLane.h"
#include "TLinkNativeBudget.h"
#import "TLinkAccessibilityTree.h"

// The only direct V2 compatibility entry into the original native selector.
// V1 preparation must have finished before this entry can run. Its lock is
// not held across the legacy serialized queue. Existing V1 code is unchanged.
inline NSInteger TLinkAXReadPreparedCalculatorButton(pid_t pid, NSString *bundleID, NSString *digit)
{
    using namespace TLinkAXExistingReadLane;
    const auto result=[](PreparedButtonResult status){return static_cast<NSInteger>(status);};
    if(pid<=0||![bundleID isEqual:@"com.apple.calculator"]||![digit isKindOfClass:NSString.class]||
        digit.length!=1||!calculatorDigit(digit.UTF8String?:"")||TLinkNativeStopped())return result(PreparedButtonResult::Failed);
    {
        ReadLease lease(preparationGate());
        const auto admission=lease.admission();
        if(admission==ReadAdmission::Busy)return result(PreparedButtonResult::Busy);
        if(admission!=ReadAdmission::LegacyPrepared)return result(PreparedButtonResult::NotPrepared);
    }
    auto budget=TLinkCurrentNativeBudget();
    if(!budget||budget->stopped())return result(PreparedButtonResult::Failed);
    @try {
        const auto current=[&]{
            if(TLinkNativeStopped())return false;
            NSDictionary *front=TLinkAXCopyFrontmostContext();
            return !TLinkNativeStopped()&&TLinkAXResultSucceeded(front)&&
                [front[@"bundle_id"] isEqual:bundleID]&&[front[@"pid"] intValue]==pid;
        };
        if(!current())return result(PreparedButtonResult::ContextChanged);
        NSDictionary *found=nil;
        auto scratch=std::make_shared<TLinkNativeBudget>(TLinkNativeBudget::AXSnapshotScratch{},budget);
        {
            TLinkNativeBudgetScope internal(scratch);
            found=TLinkAXFindElement(pid,bundleID,@{
                @"text":digit,@"role":@"button",@"match":@"exact",@"visibleOnly":@YES,
                @"clickableOnly":@YES,@"allowLocked":@NO,@"maxElements":@128,
                @"maxScannedElements":@512,@"timeoutMs":@1000});
        }
        // Caller cancellation, expiry and output failure retain precedence.
        if(TLinkNativeStopped())return result(PreparedButtonResult::Failed);
        if(scratch->reason()==TLinkNativeStop::OutputLimit)return result(PreparedButtonResult::OutputLimit);
        if(scratch->stopped())return result(PreparedButtonResult::Failed);
        if(!current())return result(PreparedButtonResult::ContextChanged);
        if(!TLinkAXResultSucceeded(found)||![found[@"bundle_id"] isEqual:bundleID]||
            [found[@"pid"] intValue]!=pid||![found[@"context_changed"] isEqual:@NO])
            return result(PreparedButtonResult::Failed);
        if(!TLinkAXResultCompleteForAction(found))return result(PreparedButtonResult::Incomplete);
        id present=found[@"found"],count=found[@"match_count"];
        if(![present isKindOfClass:NSNumber.class]||CFGetTypeID((__bridge CFTypeRef)present)!=CFBooleanGetTypeID()||
            ![count isKindOfClass:NSNumber.class]||CFGetTypeID((__bridge CFTypeRef)count)==CFBooleanGetTypeID())
            return result(PreparedButtonResult::Failed);
        const NSUInteger n=[count unsignedIntegerValue];
        if(n>128||![count isEqual:@(n)])return result(PreparedButtonResult::Failed);
        id row=found[@"element"];
        const BOOL exact=[row isKindOfClass:NSDictionary.class]&&[row[@"label"] isEqual:digit]&&
            [row[@"role"] isEqual:@"button"]&&[row[@"visible"] isEqual:@YES]&&[row[@"clickable"] isEqual:@YES];
        if(TLinkNativeStopped())return result(PreparedButtonResult::Failed);
        // Only a typed match state leaves the backend. No label/value,
        // identifier, raw tree, activation point, or unknown row is exported.
        return result(buttonDecision(true,[present boolValue],n,exact));
    } @catch (__unused NSException *exception) {
        return result(PreparedButtonResult::Failed);
    }
}
