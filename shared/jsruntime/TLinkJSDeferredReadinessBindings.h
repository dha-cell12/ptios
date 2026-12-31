#pragma once
#include "TLinkJSDeferredReadinessCore.h"
#include "TLinkJSUIReadinessCore.h"
#include "TLinkJSUISelectorCompatBindings.h"
#include "TLinkJSClipboardReadinessCore.h"
#include "TLinkJSStorageRemovalCore.h"
#import <Foundation/Foundation.h>

// Enable the strong reference only in targets that compile the shared backend
// in the same image. Helper and standalone consumers never reference it.
#if defined(TLINK_SDK_AX_EXISTING_READ_LANE) && TLINK_SDK_AX_EXISTING_READ_LANE == 1
FOUNDATION_EXPORT NSDictionary *TLinkAXInspectExistingReadLane(void);
#endif

namespace TLinkJSSDK { namespace DeferredReadiness {
// Production capability publication: this closed gate is evaluated before
// generic capability discovery. A symbol-only diagnostic grants no method.
inline id strictBooleanClaim(NSDictionary *claims,NSString *key){
    id value=claims[key];return [value isKindOfClass:NSNumber.class]&&
        CFGetTypeID((__bridge CFTypeRef)value)==CFBooleanGetTypeID()?value:[NSNull null];
}
inline NSDictionary *existingReadLaneEvidence(){
#if defined(TLINK_SDK_AX_EXISTING_READ_LANE) && TLINK_SDK_AX_EXISTING_READ_LANE == 1
    @try { try {
            NSDictionary *observed=TLinkAXInspectExistingReadLane();
            if([observed[@"schema"] isEqual:@"ui_existing_read_lane_v1"] &&
               [observed[@"ok"] isEqual:@YES]&&
               [observed[@"activation_performed"] isEqual:@NO]&&[observed[@"metadata_read"] isEqual:@NO]&&
               [observed[@"authorization_verified"] isEqual:@NO]&&[observed[@"privacy_classifier_verified"] isEqual:@NO]){
                // Explicit projection of code-signing Booleans, not effective grants.
                NSDictionary *claims=[observed[@"self_signed_claims"] isKindOfClass:NSDictionary.class]?observed[@"self_signed_claims"]:@{};
                return @{@"schema":@"ui_existing_read_lane_v1",
                    @"selfSignedClaims":@{@"inspection":strictBooleanClaim(claims,@"com.apple.private.accessibility.inspection"),
                        @"accessibilityAPI":strictBooleanClaim(claims,@"com.apple.accessibility.api"),
                        @"lookupSetup":strictBooleanClaim(claims,@"com.apple.private.accessibility.look-me-up-setup")},
                    @"probeAvailable":@YES,
                    @"frameworkAlreadyLoaded":@([observed[@"framework_already_loaded"] isEqual:@YES]),
                    @"snapshotSymbols":@([observed[@"snapshot_symbols"] isEqual:@YES]),
                    @"timeoutSymbol":@([observed[@"timeout_symbol"] isEqual:@YES]),
                    @"hitTestSymbol":@([observed[@"hit_test_symbol"] isEqual:@YES]),
                    @"activationPerformed":@NO,@"metadataRead":@NO,
                    @"authorizationVerified":@NO,@"privacyClassifierVerified":@NO};
            }
    } catch(...) {} } @catch(__unused NSException *exception) {}
#endif
    return @{@"schema":@"ui_existing_read_lane_v1",@"probeAvailable":@NO,
        @"activationPerformed":@NO,@"metadataRead":@NO,
        @"authorizationVerified":@NO,@"privacyClassifierVerified":@NO};
}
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
    // One process-local, no-activation check on the snapshot capability only.
    if([readiness[@"contract"] isEqual:@"ui_owner_sanitized_snapshot_v1"]){
        NSMutableDictionary *withLegacy=[readiness mutableCopy];
        withLegacy[@"legacyReadLane"]=existingReadLaneEvidence();
        readiness=[withLegacy copy];
    }
    return @{ @"apiAvailable":@NO,@"backendAvailable":@NO,@"authorized":@NO,@"qualification":@"not_run",
        @"reason":@"provider_not_migrated",@"authorizationCode":@"permission_denied",@"readiness":readiness };
}
}}
