import assert from 'node:assert/strict';
import {appendFileSync} from 'node:fs';
import {resolve} from 'node:path';
import {pathToFileURL} from 'node:url';

const fullRuntimes = Object.freeze(['rootfull', 'roothide', 'rootless']);
const fullLicenseModes = 'observe enforced';
const autoEvents = new Set(['push', 'pull_request']);
const manual = 'workflow_dispatch';

function choice(value, fallback) {
  const mode = value === '' || value == null ? fallback : value;
  assert.ok(mode === 'dev-fast' || mode === 'release-full', 'Unknown CI mode');
  return mode;
}
function bool(value) {
  assert.ok([true, false, '', undefined, null, 'true', 'false'].includes(value), 'Invalid CI boolean input');
  return value === true || value === 'true';
}

// Pure deterministic planner. Workflow inputs arrive as environment values,
// never as interpolated shell code. Automatic Root trigger keeps the previous
// full Root matrix; TrollStore remains its independent path-filtered workflow.
export function rootBuildPlan({event, mode='', testhost='', trollstore=''}={}) {
  assert.ok(event === manual || autoEvents.has(event), 'Unsupported Root CI event');
  const isManual = event === manual;
  const selected = isManual ? choice(mode,'dev-fast') : 'release-full';
  const full = selected === 'release-full';
  const requestedTestHost = bool(testhost), requestedTroll = bool(trollstore);
  return {
    mode:selected,
    root_matrix:{include:(full ? fullRuntimes : ['roothide']).map(package_runtime => ({
      package_runtime, license_modes:full ? fullLicenseModes : 'observe'
    }))},
    testhost:isManual && requestedTestHost,
    trollstore:isManual && (full || requestedTroll),
  };
}

export function trollstoreBuildPlan({event,mode=''}={}) {
  assert.ok(event === manual || event === 'workflow_call' || autoEvents.has(event), 'Unsupported TrollStore CI event');
  // GitHub reusable workflows see the caller event_name; the Root caller is
  // explicitly manual and passes its selected mode. Standalone dispatch keeps
  // its old full-release default. Push/PR can never be downscoped.
  const selected = autoEvents.has(event) ? 'release-full' : choice(mode,'release-full');
  return {mode:selected, license_modes:selected === 'release-full' ? fullLicenseModes : 'observe'};
}

export function githubOutput(plan) {
  return Object.entries(plan).map(([key,value]) =>
    key+'='+(typeof value === 'object' ? JSON.stringify(value) : String(value))
  ).join('\n')+'\n';
}

if(process.argv[1] && import.meta.url===pathToFileURL(resolve(process.argv[1])).href) {
  assert.equal(process.argv.length,3,'Usage: node scripts/ci-build-plan.mjs root|trollstore');
  const input={event:process.env.CI_EVENT,mode:process.env.CI_MODE,
    testhost:process.env.CI_TESTHOST,trollstore:process.env.CI_TROLLSTORE};
  const selected=process.argv[2];
  assert.ok(selected==='root'||selected==='trollstore','Unknown CI planner target');
  const plan=selected==='root'?rootBuildPlan(input):trollstoreBuildPlan(input);
  assert.ok(process.env.GITHUB_OUTPUT,'GITHUB_OUTPUT is required');
  appendFileSync(process.env.GITHUB_OUTPUT,githubOutput(plan),'utf8');
  console.log(JSON.stringify(plan,null,2));
}
