import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
const hash=text=>createHash('sha256').update(text).digest('hex');
const read=name=>readFileSync(new URL('../../'+name,import.meta.url),'utf8').replaceAll('\r\n','\n');
export const selectorBeforeSharedMode=read('test/fixtures/ax-selector-before-c05af.inc');
export const selectorPlanBeforeCopy=read('test/fixtures/ax-selector-plan-before-c05af.inc');
// SDK v2 UI parity: invert only the four exact, reviewed source changes.
function restoreExistingReadLane(source){
    const edits = [
        ["        auto legacyPreparation = TLinkAXExistingReadLane::preparationGate().enterLegacy();\n", ''],
        ["#include \"TLinkAXExistingReadLane.h\"\n", ''],
        ["        const auto readSymbols = TLinkAXExistingReadLane::resolve(ax, [](void *handle, const char *name) {\n            return dlsym(handle, name);\n        });\n        sTLinkAXCreateApp = (TLinkAXCreateAppFn)readSymbols.createApp;\n        sTLinkAXCopyAttribute = (TLinkAXCopyAttributeFn)readSymbols.copyAttribute;\n        sTLinkAXSetTimeout = (TLinkAXSetTimeoutFn)readSymbols.setTimeout;\n        sTLinkAXValueGetValue = (TLinkAXValueGetValueFn)readSymbols.valueGet;\n        sTLinkAXHitTest = (TLinkAXHitTestFn)readSymbols.hitTest;", "        sTLinkAXCreateApp = (TLinkAXCreateAppFn)dlsym(ax, \"_AXUIElementCreateAppElementWithPid\");\n        sTLinkAXCopyAttribute = (TLinkAXCopyAttributeFn)dlsym(ax, \"AXUIElementCopyAttributeValue\");\n        sTLinkAXSetTimeout = (TLinkAXSetTimeoutFn)dlsym(ax, \"AXUIElementSetMessagingTimeout\");\n        sTLinkAXValueGetValue = (TLinkAXValueGetValueFn)dlsym(ax, \"AXValueGetValue\");\n        sTLinkAXHitTest = (TLinkAXHitTestFn)dlsym(ax, \"AXUIElementCopyElementAtPosition\");"],
        ["// This probe never initializes AX or changes the current process/requesting\n// client. NOLOAD deliberately reports an unloaded backend as unknown. It does\n// not inspect an app, read AX metadata, or infer actual authorization.\nNSDictionary *TLinkAXInspectExistingReadLane(void)\n{\n    if (TLinkNativeStopped()) return @{@\"ok\": @NO, @\"error\": @\"ui_cancelled_or_timed_out\"};\n    void *handle = dlopen(\"/System/Library/PrivateFrameworks/AXRuntime.framework/AXRuntime\",\n                         RTLD_NOLOAD | RTLD_LAZY | RTLD_LOCAL);\n    CFTypeRef selfTask = NULL;\n    @try {\n        const auto symbols = TLinkAXExistingReadLane::resolve(handle, [](void *library, const char *name) {\n            return dlsym(library, name);\n        });\n        if (TLinkNativeStopped()) return @{@\"ok\": @NO, @\"error\": @\"ui_cancelled_or_timed_out\"};\n        // Read only the current process's declared entitlement values. A\n        // missing/non-Boolean value remains unknown, never grant evidence.\n        NSMutableDictionary *signedClaims = [NSMutableDictionary dictionary];\n        for (NSString *name in @[@\"com.apple.private.accessibility.inspection\",\n                                  @\"com.apple.accessibility.api\",\n                                  @\"com.apple.private.accessibility.look-me-up-setup\"]) {\n            id value = TLinkAXEntitlementValue(name, &selfTask);\n            if (TLinkNativeStopped()) return @{@\"ok\": @NO, @\"error\": @\"ui_cancelled_or_timed_out\"};\n            signedClaims[name] = ([value isKindOfClass:NSNumber.class] &&\n                CFGetTypeID((__bridge CFTypeRef)value) == CFBooleanGetTypeID()) ? value : [NSNull null];\n        }\n        return @{\n            @\"ok\": @YES, @\"schema\": @\"ui_existing_read_lane_v1\",\n            @\"self_signed_claims\": [signedClaims copy],\n            @\"framework_already_loaded\": @(handle != NULL),\n            @\"snapshot_symbols\": @(symbols.snapshotAvailable()),\n            @\"timeout_symbol\": @(symbols.setTimeout != NULL),\n            @\"hit_test_symbol\": @(symbols.hitTest != NULL),\n            @\"activation_performed\": @NO, @\"metadata_read\": @NO,\n            @\"authorization_verified\": @NO, @\"privacy_classifier_verified\": @NO,\n        };\n    } @finally {\n        if (selfTask) CFRelease(selfTask);\n        if (handle) dlclose(handle);\n    }\n}\n\n", ''],
    ];
    for(const [current,previous] of edits){
        assert.equal(source.split(current).length-1,1,'exact existing-read-lane delta');
        source=source.replace(current,previous);
    }
    assert.equal(hash(source),"5d8573b92dcbdff4589c330a2fd4e8a7b3bf0cc2c3d8adf05883433ab2d7eae8",'exact pre-parity AX source');
    return source;
}
export function restoreSelectorMode(source){
    source=restoreExistingReadLane(source);
    const current='    TLinkAXSelectorPlan::Mode sharedMode(mode),exactMode(@"exact");\n    TLinkAXSelectorPlan::Text identifierPlan(identifier, sharedMode, caseSensitive);\n    TLinkAXSelectorPlan::Text rolePlan(role, exactMode, caseSensitive);\n    TLinkAXSelectorPlan::Text textPlan(text, sharedMode, caseSensitive);';
    const previous='    TLinkAXSelectorPlan::Text identifierPlan(identifier, mode, caseSensitive);\n    TLinkAXSelectorPlan::Text rolePlan(role, @"exact", caseSensitive);\n    TLinkAXSelectorPlan::Text textPlan(text, mode, caseSensitive);';
    assert.equal(source.split(current).length-1,1);source=source.replace(current,previous);
    assert.equal(hash(source),'8090db54fc12ed08e94c931a40cd2906b5a78fc406617f6d31b14d5a81cf81cc','complete preceding AX source with unshared modes');return source;
}
export function checkSelectorModeCore(){assert.equal(hash(read('shared/TLinkAXSelectorMode.h')),'b5b3247017dfc362876999a54f169cbb767ce2fa494d86b715ba13a6cb1dc784','complete selector mode state');}
