import assert from 'node:assert/strict';
import {restoreSDKV2TouchRPC} from './js-sdk-v2-touch-rpc-baseline.mjs';
import {restoreSDKV2Frame} from './js-sdk-v2-frame-baseline.mjs';
import {restoreSDKV2ExamplesImport} from './js-sdk-v2-examples-import-baseline.mjs';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';

export const sdkV2AdoptionSpecs = JSON.parse(readFileSync(new URL('./js-sdk-v2-adoption-specs.json', import.meta.url), 'utf8'));
const hash = source => createHash('sha256').update(source).digest('hex');

// Reverse only the newly reviewed same-image probe linkage in the two native
// target Makefiles; the preceding whole-file hashes remain frozen.
function restoreExistingReadLaneFlag(source,path){
  const flag=' -DTLINK_SDK_AX_EXISTING_READ_LANE=1';
  if(!source.includes('TLINK_SDK_AX_EXISTING_READ_LANE'))return source;
  const targets={'pccontrol/Makefile':'pccontrol','stream-app/streamd/Makefile':'streamd'};
  const target=targets[path];assert.ok(target, 'unexpected SDK v2 read lane flag '+path);
  source=source.replaceAll('\r\n','\n');
  const before=target+'_CCFLAGS = -std=c++14\n';
  const current=target+'_CCFLAGS = -std=c++14'+flag+'\n';
  assert.equal(source.split(current).length-1,1,'exact SDK v2 read lane target flag '+path);
  assert.equal(source.split('TLINK_SDK_AX_EXISTING_READ_LANE').length-1,1,'single SDK v2 read lane flag '+path);
  const restored=source.replace(current,before);
  assert.equal(hash(restored),sdkV2AdoptionSpecs.files[path].currentHash,
    'complete C1b clipboard bindings SDK v2 adoption '+path);
  return restored;
}

// Exact inverse of the S1 integration delta for historical comparison guards.
// Actual SDK tests/builds always compile current production files/components.
// This is deliberately not a marker stripper: any unrelated change must fail.
export function restoreSDKV2Adoption(source, path) {
  source = restoreExistingReadLaneFlag(source,path);
  source = restoreSDKV2ExamplesImport(source, path);
  source = restoreSDKV2TouchRPC(restoreSDKV2Frame(source,path), path);
  const spec = sdkV2AdoptionSpecs.files[path];
  if (!spec) return source;
  source = source.replaceAll('\r\n', '\n');
  if (!source.includes(spec.marker)) return source;
  assert.equal(hash(source), spec.currentHash, `complete C1b clipboard bindings SDK v2 adoption ${path}`);
  for (const edit of [...spec.edits].reverse()) {
    assert.equal(source.slice(edit.offset, edit.offset + edit.current.length), edit.current, `exact SDK v2 delta ${path}`);
    source = source.slice(0, edit.offset) + edit.before + source.slice(edit.offset + edit.current.length);
  }
  assert.equal(hash(source), spec.beforeHash, `complete preceding SDK v2 adoption ${path}`);
  return source;
}
