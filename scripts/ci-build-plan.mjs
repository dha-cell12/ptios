import assert from 'node:assert/strict';
import {appendFileSync} from 'node:fs';
import {resolve} from 'node:path';
import {pathToFileURL} from 'node:url';

const fullRuntimes = Object.freeze(['rootfull', 'roothide', 'rootless']);
const fullLicenseModes = 'observe enforced';
const autoEvents = new Set(['push', 'pull_request']);
const manual = 'workflow_dispatch';

const rootModes = Object.freeze(['dev-fast','rootfull','rootless','trollstore','release-full']);
function choice(value, fallback, allowed) {
  const mode = value === '' || value == null ? fallback : value;
  assert.ok(allowed.includes(mode), 'Unknown CI mode');
  return mode;
}

// One selector; developer builds are Observe-only and never a full release
// qualification. Automatic push/PR cannot request a downscoped build.
export function rootBuildPlan({event, mode=''}={}) {
  assert.ok(event === manual || autoEvents.has(event), 'Unsupported Root CI event');
  const isManual = event === manual;
  const selected = isManual ? choice(mode,'dev-fast',rootModes) : 'release-full';
  const full = selected === 'release-full';
  const runtimes = full ? fullRuntimes : selected === 'trollstore' ? [] : [selected === 'dev-fast' ? 'roothide' : selected];
  return {
    mode:selected, release_full:full, root_enabled:runtimes.length>0,
    root_matrix:{include:runtimes.map(package_runtime => ({package_runtime, license_modes:full ? fullLicenseModes : 'observe'}))},
    trollstore:isManual && (full || selected === 'trollstore'),
    trollstore_mode:full ? 'release-full' : 'dev-fast',
  };
}

export function trollstoreBuildPlan({event,mode=''}={}) {
  assert.ok(event === manual || event === 'workflow_call' || autoEvents.has(event), 'Unsupported TrollStore CI event');
  const selected = autoEvents.has(event) ? 'release-full' : choice(mode,'release-full',['dev-fast','release-full']);
  return {mode:selected, release_full:selected === 'release-full', license_modes:selected === 'release-full' ? fullLicenseModes : 'observe'};
}

export function githubOutput(plan) {
  return Object.entries(plan).map(([key,value]) =>
    key+'='+(typeof value === 'object' ? JSON.stringify(value) : String(value))
  ).join('\n')+'\n';
}

if(process.argv[1] && import.meta.url===pathToFileURL(resolve(process.argv[1])).href) {
  assert.equal(process.argv.length,3,'Usage: node scripts/ci-build-plan.mjs root|trollstore');
  const input={event:process.env.CI_EVENT,mode:process.env.CI_MODE};
  const selected=process.argv[2];
  assert.ok(selected==='root'||selected==='trollstore','Unknown CI planner target');
  const plan=selected==='root'?rootBuildPlan(input):trollstoreBuildPlan(input);
  assert.ok(process.env.GITHUB_OUTPUT,'GITHUB_OUTPUT is required');
  appendFileSync(process.env.GITHUB_OUTPUT,githubOutput(plan),'utf8');
  console.log(JSON.stringify(plan,null,2));
}
