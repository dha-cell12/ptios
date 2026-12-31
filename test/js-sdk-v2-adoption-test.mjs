import assert from 'node:assert/strict';
import {readSource} from '../scripts/lib/js-sdk-v2-contract.mjs';
import {sdkV2AdoptionSpecs, restoreSDKV2Adoption} from '../scripts/lib/js-sdk-v2-adoption-baseline.mjs';
import {restoreClipboardBindings} from '../scripts/lib/clipboard-bindings-baseline.mjs';
import {restoreTouchProfileFile} from '../scripts/lib/touch-profile-baseline.mjs';
import {restoreSettingMutationMakefile} from '../scripts/lib/setting-mutation-makefile-baseline.mjs';

for (const path of Object.keys(sdkV2AdoptionSpecs.files)) {
  const source = await readSource(path), prior = restoreSDKV2Adoption(source, path);
  assert.notEqual(source, prior, `Production S1 integration present: ${path}`);
  assert.equal(restoreSDKV2Adoption(prior, path), prior, 'Exact inverse is idempotent');
  assert.throws(() => restoreSDKV2Adoption(source + '\n// unrelated mutation\n', path), /complete .*SDK v2 adoption/);
}
// The exact flag inverse must refuse wrong values, duplicate or relocated
// flags, while continuing to reject unrelated edits to the full Makefile.
for(const [path,target] of [['pccontrol/Makefile','pccontrol'],['stream-app/streamd/Makefile','streamd']]){
  const source=await readSource(path);
  const flag=' -DTLINK_SDK_AX_EXISTING_READ_LANE=1';
  const current=target+'_CCFLAGS = -std=c++14'+flag;
  const previous=target+'_CCFLAGS = -std=c++14';
  assert.ok(source.includes(current));
  assert.equal(restoreSDKV2Adoption(source,path),restoreSDKV2Adoption(source.replace(current,previous),path));
  assert.throws(()=>restoreSDKV2Adoption(source.replace(current,current+flag),path),/read lane target flag|single SDK v2 read lane flag/);
  assert.throws(()=>restoreSDKV2Adoption(source.replace(current,current.replace('=1','=0')),path),/read lane target flag/);
  assert.throws(()=>restoreSDKV2Adoption(source.replace(current,previous)+'\n#'+flag+'\n',path),/read lane target flag/);
}
// Exercise the existing chained historical oracles without compiling their
// native fixtures. No current-source compilation is replaced by these copies.
for (const path of ['pccontrol/TLinkautoJSRuntime.mm', 'stream-app/streamd/POCSocketServer.mm',
  'pccontrol/Makefile', 'stream-app/streamd/Makefile']) restoreClipboardBindings(await readSource(path), path);
for (const [kind, path] of [['core', 'pccontrol/jsruntime/TLinkJSRuntimeCore.mm'],
  ['helper', 'tlinkauto-jsd/TLinkJSHelperServer.mm'], ['runtime', 'pccontrol/TLinkautoJSRuntime.mm'],
  ['troll', 'stream-app/streamd/POCSocketServer.mm']]) restoreTouchProfileFile(await readSource(path), kind);
for (const path of ['pccontrol/Makefile', 'stream-app/streamd/Makefile'])
  restoreSettingMutationMakefile(await readSource(path), path);

const [player, root, helper, troll, runtime, bootstrap] = await Promise.all([
  'pccontrol/ScriptPlayer.xm', 'pccontrol/jsruntime/TLinkJSRuntimeCore.mm', 'tlinkauto-jsd/TLinkJSHelperServer.mm',
  'stream-app/streamd/POCSocketServer.mm', 'pccontrol/TLinkautoJSRuntime.mm', 'shared/jsruntime/TLinkJSSDKBootstrap.mm',
].map(readSource));
for (const source of [root, troll]) assert.match(source, /TLinkJSSDKRun\(/, 'Actual native runner invokes the shared SDK');
assert.match(helper,/TLinkJSSDKRunWithTouch\(ctx,sdkBundle,[\s\S]*?,sdkTouch\)/, 'Helper invokes common bootstrap with negotiated remote driver');
for (const source of [root,troll]) assert.doesNotMatch(source,/TLinkJSSDKRunWithTouch\(/,
  'Native runners select registered native provider via common bootstrap');
assert.match(helper,/TLinkJSSDKOpenBundle[\s\S]*RPC::RemoteDriver[\s\S]*TLinkJSSDKPreflightWithTouch[\s\S]*markRunningSessionId/);
assert.ok(root.indexOf('if(sdkBundle){') < root.indexOf('deviceBridge = [[TLinkautoDeviceBridge alloc] init]'));
assert.ok(helper.indexOf('if(sdkBundle){') < helper.indexOf('ctx[@"manifest"] = manifest'));
assert.match(troll, /if\(session.sdkBundle\)\{[\s\S]*TLinkJSSDKRun[\s\S]*\}else\{\s*TLinkConfigureScriptContext/);
assert.match(player, /sdkBundle=TLinkJSSDKAdmitBundle/);
assert.ok(player.indexOf('sdkBundle=TLinkJSSDKAdmitBundle') < player.indexOf('bringAppForeground(session.foregroundApp)'));
assert.match(player, /session.switchApp=NO;/, 'No unsupported foreground effect at staged v2 admission');
assert.match(player, /session.taskContext.sdkBundle = nil/);
assert.match(player, /scriptInfo = failure \|\| sdkV2 \? nil/, 'V2 must not preload plist through the unbounded legacy reader');
assert.match(root, /sdkBudget=context\?\[context nativeBudget\]:TLinkNativeBudgetPtr\{\}/, 'Nil native contexts never receive a nontrivial C++ return message');
assert.match(troll, /session.sdkBundle = nil;\s*session.state = state/);
assert.match(runtime, /sdkV2\?\[manifest\[@"execution"\] isEqual:@"native"\]/);
assert.match(runtime, /sdkV2\?\[manifest\[@"execution"\] isEqual:@"helper"\]/);
assert.match(runtime, /BOOL infrastructureFailure = \[helperError.userInfo\[@"helperFallbackSafe"\] boolValue\]/);
assert.doesNotMatch(bootstrap, /TLinkScriptEffectiveSpeed|TaskLine|executeNativeRPC|runTask|releaseAllFrames|base64EncodedString/);
assert.match(bootstrap, /steady_clock/);
for (const path of ['pccontrol/Makefile', 'tlinkauto-jsd/Makefile', 'stream-app/streamd/Makefile']) {
  const source = await readSource(path);
  assert.match(source, /jsruntime\/TLinkJSManifest.mm.*jsruntime\/TLinkJSSDKBootstrap.mm/);
}
console.log('SDK v2 staged runner wiring and exact historical inverses PASS (source checks; Apple builds not claimed).');
