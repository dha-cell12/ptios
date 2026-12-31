import assert from 'node:assert/strict';
import {access} from 'node:fs/promises';
import {resolve} from 'node:path';
import {createHash} from 'node:crypto';
import {restoreSDKV2Recording} from './lib/js-sdk-v2-recording-baseline.mjs';
import {root, readSource, parseRegistry, bindingSources, extractBindings,
  validateMapping, checkerInventory, collectJavaScriptConsumers, between} from './lib/js-sdk-v2-contract.mjs';

const baseline = JSON.parse(await readSource('test/js-sdk-v2-baseline.json'));
const operations = parseRegistry(await readSource('shared/jsruntime/TLinkJSContract.def'));
const sources = Object.fromEntries(await Promise.all(Object.entries(bindingSources).map(async ([runtime, path]) =>
  [runtime, await readSource(path)])));
const bindings = Object.fromEntries(Object.entries(sources).map(([runtime, source]) => [runtime, extractBindings(runtime, source)]));
validateMapping(baseline, operations, bindings);
assert.deepEqual(bindings, baseline.nativeMethods, 'Binding inventory changed: review migration and caller evidence explicitly');
for (const [runtime, names] of Object.entries(bindings)) assert.equal(names.length, baseline.nativeMethodCounts[runtime]);

// Historical line numbers remain pinned to the exact pre-S5c source. Current
// native exports are independently compared above; the S5c inverse covers
// only the audited recorder/lifecycle change and refuses unrelated edits.
const evidenceSources={...sources,trollstore:restoreSDKV2Recording(sources.trollstore,bindingSources.trollstore)};
for (const method of baseline.methods) for (const evidence of method.bindingEvidence) {
  const line = evidenceSources[evidence.runtime].split('\n')[evidence.line - 1];
  assert.ok(line?.includes(evidence.runtime === 'rootfull' ? method.name : `device[@"${method.name}"]`),
    `Stale binding location for ${method.name} (${evidence.runtime})`);
}
const inventory = await checkerInventory();
for (const checker of baseline.checkerInventory) assert.ok(inventory.includes(checker), `Removed baseline checker: ${checker}`);
for (const entry of baseline.retainedInterfaces) {
  for (const path of entry.paths) await access(resolve(root, path));
  for (const checker of entry.checkers) assert.ok(baseline.checkerInventory.includes(checker), `Unknown retain-list check: ${checker}`);
}
const consumers = await collectJavaScriptConsumers();
assert.equal(consumers.files.length, baseline.consumerScan.files, 'JavaScript suite changed: update the explicit consumer audit');
for (const method of baseline.methods) {
  assert.deepEqual(consumers.calls.get(method.name) ?? [], method.directJavaScriptCalls, `Consumer audit drift: ${method.name}`);
  assert.equal(method.directJavaScriptCallCount, method.directJavaScriptCalls.length);
}
for (const internal of baseline.internalJavaScriptConsumers) {
  const current = await readSource(internal.path);
  const source=restoreSDKV2Recording(current,internal.path);
  if(internal.symbol==='TLinkRecordingReplaySource'){
    assert.ok(!current.includes('static NSString *TLinkRecordingReplaySource('),'New recordings must not generate a v1 replay script');
    assert.match(current,/TLinkRecordedArtifact::Writer::create/);
    assert.match(current,/TLinkRunRecordedReplay\(session,run\)/);
  }
  const section = between(source, `static NSString *${internal.symbol}(`, '\nstatic ');
  for (const name of internal.calls) assert.match(section, new RegExp(`device\\.${name}\\(`), `Missing recorded consumer: ${name}`);
}
for (const entry of baseline.protectedBoundaries ?? []) {
  const source = await readSource(entry.path);
  const section = entry.begin ? between(source, entry.begin, entry.end) : source;
  assert.equal(createHash('sha256').update(section).digest('hex'), entry.sha256,
    `Independent contract changed: ${entry.name}. Review and update evidence; never auto-refresh.`);
}

await import('../test/js-sdk-v2-contract-test.mjs');
// The existing Ubuntu plan must also catch historical source-link deltas
// before assigning a scarce macOS runner.
await import('../test/js-sdk-v2-adoption-test.mjs');
console.log(`SDK v2 S0 PASS: ${operations.length} operations; 103/113/75 bindings mapped; ` +
  `${baseline.checkerInventory.length} existing checkers retained; ${consumers.files.length} JS consumers audited.`);
console.log('This gate audits the retained legacy surface and the v2 contract. Staged runner behavior, Apple builds and device qualification require separate gates.');
