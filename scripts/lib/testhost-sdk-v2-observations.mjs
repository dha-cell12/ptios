import assert from 'node:assert/strict';
import {join,resolve} from 'node:path';
import {createHash} from 'node:crypto';
import {createRequire} from 'node:module';
import {sourceRoot,cases,readBounded,strictJSON,expectedManifest} from './testhost-sdk-v2-observation-source.mjs';
export {sourceRoot,cases,readBounded,strictJSON,sourceFiles,prepare} from './testhost-sdk-v2-observation-source.mjs';

// The existing explicit report reviewer/controlled tests validate the actual
// lab schema module. Source staging/preflight imports only the data helper.
export const contract=createRequire(import.meta.url)(join(sourceRoot,'common','observation.js'));
for(const name of cases){
  const cfg=contract.configuration(name);
  assert.deepEqual(expectedManifest(name).requiredCapabilities,
    ['runtime.info',cfg.capability,...(cfg.additionalCapabilities||[]),'storage.exists','storage.writeJSON']);
}
const sha=bytes=>createHash('sha256').update(bytes).digest('hex');

export async function review(path){
  const bytes=await readBounded(resolve(path),contract.MAX_REPORT_BYTES),report=strictJSON(bytes);
  const name=cases.find(n=>report&&report.schema===contract.configuration(n).schema);
  assert.ok(name,'Unknown SDK v2 observation report schema');
  const validated=contract.validateReport(name,report);
  return {structuralValid:true,status:validated.status,case:name,runtime:validated.runtime,
    errors:validated.errors,device_verified:false,qualification_complete:false,runtime_sha_verified:false,
    independent_comparison:'pending',eligible_for_qualification:false,report_sha256:sha(bytes)};
}
