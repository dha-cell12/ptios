#pragma once
#include "TLinkJSDeferredReadinessCore.h"
#include "TLinkJSUIReadinessCore.h"
#include "TLinkJSClipboardReadinessCore.h"
#include "TLinkJSStorageRemovalCore.h"
#import <Foundation/Foundation.h>

namespace TLinkJSSDK { namespace DeferredReadiness {
// Production capability publication: this closed gate is evaluated before
// generic capability discovery. It invokes no provider and grants no method.
inline NSDictionary *closedFeature(Operation operation){
    const auto *gate=closedGate(operation);if(!gate)return nil;
    NSMutableArray *proofs=[NSMutableArray arrayWithCapacity:gate->proofCount];
    for(size_t i=0;i<gate->proofCount;++i)[proofs addObject:[NSString stringWithUTF8String:gate->proofs[i]]];
    NSDictionary *bounds=nil;
    switch(gate->family){
        case Family::UI:bounds=@{ @"maxRows":@(UIReady::MaxRows),@"maxScanned":@(UIReady::MaxScanned),
            @"snapshotTTLms":@(UIReady::SnapshotTTLms),@"observationDeadlineMs":@(UIReady::MaxDeadlineMs) };break;
        case Family::StorageRemoval:bounds=@{ @"maxReceipts":@(StorageRemoval::MaxReceipts),
            @"receiptTTLms":@(StorageRemoval::ReceiptTTL),@"operationBudgetMs":@(StorageRemoval::OperationBudget) };break;
        case Family::ClipboardMetadata:bounds=@{ @"maxReceiptAgeMs":@(ClipboardReadiness::MaxReceiptAgeMs),
            @"maxItems":@(TLinkClipboardMetadata::MaxItems),@"maxTypes":@(TLinkClipboardMetadata::MaxTypes) };break;
    }
    NSDictionary *readiness=@{ @"schema":@"sdk_v2_provider_readiness_v1",@"version":@1,
        @"contract":[NSString stringWithUTF8String:gate->contract],
        @"prerequisite":[NSString stringWithUTF8String:gate->prerequisite],@"requiredProofs":[proofs copy],@"controlledBounds":bounds,
        @"productionGateOpen":@NO,@"controlledFixtureOnly":@YES,@"noFallback":@YES,@"deviceQualified":@NO };
    return @{ @"apiAvailable":@NO,@"backendAvailable":@NO,@"authorized":@NO,@"qualification":@"not_run",
        @"reason":@"provider_not_migrated",@"authorizationCode":@"permission_denied",@"readiness":readiness };
}
}}
