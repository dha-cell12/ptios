import assert from 'node:assert/strict';
import {restoreSDKV2TouchRPC} from './js-sdk-v2-touch-rpc-baseline.mjs';
import {restoreSDKV2Frame} from './js-sdk-v2-frame-baseline.mjs';
import {restoreSDKV2ExamplesImport} from './js-sdk-v2-examples-import-baseline.mjs';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';

export const sdkV2AdoptionSpecs = JSON.parse(readFileSync(new URL('./js-sdk-v2-adoption-specs.json', import.meta.url), 'utf8'));
const hash = source => createHash('sha256').update(source).digest('hex');

// Exact inverse of the S1 integration delta for historical comparison guards.
// Actual SDK tests/builds always compile current production files/components.
// This is deliberately not a marker stripper: any unrelated change must fail.
export function restoreSDKV2Adoption(source, path) {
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
