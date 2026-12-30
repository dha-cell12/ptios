import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {bundleNames,sourceInventory} from './js-sdk-v2-examples.mjs';
import {helperCases} from './js-sdk-v2-qualification-preflight.mjs';

const groups={
  baseline:['Runtime','SystemInfo','StorageRead','StorageHandle','StorageStat','StorageDigest','StorageList','FileReadAt','Wait'],
  storage:['StorageCreate'],
  apps:['AppInfo','AppList','AppState','RunningApps','FrontmostApp','WaitApp','WaitForegroundApp'],
  device:['Battery','ScreenSize','ScreenGeometry','ScreenCoordinateBasis','SettingsRead','SystemStatus'],
  pixels:['FrameCapture','FrameColors','FrameSearch','FrameMultiColor','FrameCrop','FrameMatch','FrameGeometry','ImageOpen'],
  visual:['FrameOCR','ScreenDescribe','ScreenDescribeContext','Screenshot','WaitColor','WaitImage','WaitText'],
  input:['Touch','Zoom'], launch:['AppOpen'], scheme:['AppURLSupport'], feedback:['Alert','Dialog','Toast']
};
const faultChecks={
  requiredCapability:['refusedBeforeEntry','noBackendEffects'],
  invalidArguments:['invalidArgument','noBackendEffects'],
  stop:['cancelled','noLateEffects','cleanupComplete'],
  deadline:['timeout','noLateEffects','cleanupComplete'],
  exception:['failedTerminal','cleanupComplete'],
  licenseRevoke:['authorizationRefused','noLateEffects','cleanupComplete'],
  ownership:['foreignHandleRefused','unrelatedResourcesPreserved'],
  expiry:['expiredHandleRefused','noImplicitRecapture'],
  contention:['boundedAdmission','unrelatedOwnerPreserved','cleanupComplete'],
  soak20:['twentyRuns','zeroOwnedHandlesAtTerminal','noHeldTouches','noGrowingResourceBaseline']
};
export const lanes=Object.freeze([
  {id:'rootfull-native',platform:'rootfull',sdkRuntime:'rootfull',execution:'native'},
  {id:'rootfull-helper',platform:'rootfull',sdkRuntime:'rootfull',execution:'helper'},
  {id:'roothide-native',platform:'roothide',sdkRuntime:'rootfull',execution:'native'},
  {id:'rootless-native',platform:'rootless',sdkRuntime:'rootfull',execution:'native'},
  {id:'trollstore-native',platform:'trollstore',sdkRuntime:'trollstore',execution:'native'}
]);
const sha=bytes=>createHash('sha256').update(bytes).digest('hex');
const digest=value=>sha(Buffer.from(JSON.stringify(value)));
const hash=value=>typeof value==='string'&&/^[a-f0-9]{64}$/.test(value);
const text=value=>typeof value==='string'&&value.length>0&&value.length<=256&&!/[\r\n\0]/.test(value);
const evidence=value=>text(value)&&!value.startsWith('/')&&!value.includes('\\')&&!value.split('/').some(x=>!x||x==='.'||x==='..')&&/^[A-Za-z0-9_./ -]+$/.test(value);
const keys=(value,wanted)=>value&&typeof value==='object'&&!Array.isArray(value)&&
  Object.keys(value).length===wanted.length&&wanted.every(k=>Object.hasOwn(value,k));
export async function createPlan(candidate){
  assert.ok(/^[a-f0-9]{40}$/.test(candidate.head)&&typeof candidate.dirty==='boolean','Invalid candidate identity');
  const source=await sourceInventory();
  assert.equal(bundleNames.length,45);assert.equal(Object.values(groups).flat().length,45);
  const artifacts=['rootfull','roothide','rootless','trollstore'].flatMap(platform=>['observe','enforced'].map(mode=>({id:platform+'/'+mode,platform,licenseMode:mode})));
  const cases=[];
  for(const lane of lanes)for(const mode of ['observe','enforced'])for(const bundle of bundleNames){
    const name=bundle.slice(0,-3),group=Object.keys(groups).find(g=>groups[g].includes(name));assert.ok(group,'Example group missing');
    const manifest=JSON.parse(source.files.get(bundle+'/manifest.json'));
    const denied=lane.execution==='helper'&&manifest.execution==='native';
    const feedbackUnsupported=group==='feedback'&&lane.platform==='trollstore';
    const launchUnsupported=group==='launch'&&lane.platform==='trollstore';
    const schemeUnsupported=group==='scheme'&&lane.platform==='trollstore';
    const providerUnsupported=feedbackUnsupported||launchUnsupported||schemeUnsupported;
    const scenario=source.files.has(bundle+'/scenario.json');
    const checks=denied?['preflightUnsupported','entryNotExecuted','noBackendEffects']:
      ['runtimeIdentity','requiredCapabilities','expectedResult','normalTerminal','cleanupComplete'];
    if(providerUnsupported)checks.splice(0,checks.length,'runtimeIdentity','capabilityUnsupported','entryRefusedWithoutFallback','noBackendEffects','normalTerminal','cleanupComplete');
    if(!denied&&!providerUnsupported&&scenario)checks.push('previewNoEffects','configuredScenarioGroundTruth');
    if(group==='feedback'&&!denied&&!feedbackUnsupported){
      checks.push('controlledTestHost','exactEffectCount');
      if(name==='Toast')checks.push('queuedNotRenderedClaim','independentDisplayAndExpiry');
      else checks.push('explicitOperatorResponse','actualResponseMatchesScenario','independentDisplayAndDismissal','noAutomaticRetry');
    }
    if(group==='launch'&&!denied&&!providerUnsupported)checks.push('controlledAuthorizedTarget','exactSingleLaunchAttempt','acceptedNotForegroundClaim','independentForegroundObservation','noAutomaticRetry');
    if(!denied&&['pixels','visual','input'].includes(group))checks.push('controlledTestHost','exactEffectCount','stopCleanup');
    if(name==='Zoom'&&!denied)checks.push('atomicPairFrames','independentPinchEffect','noAutomaticRetry');
    if(name==='StorageStat')checks.push('metadataOnly','exactSizeDecimal','pathHandleParity','ownedHandleClosed');
    if(name==='StorageDigest')checks.push('exactKnownSHA256','exactSizeDecimal','noContentsReturned');
    if(name==='StorageList')checks.push('exactManagedListing','sortedLimitAndTruncation','noRecursionOrContents');
    if(name==='FileReadAt')checks.push('exactPositionalBytes','cursorPreserved','ownedHandleClosed','eofContract');
    if(group==='scheme'&&!denied&&!schemeUnsupported)checks.push('fixedSchemeOnly','positiveOrUnknown','noURLOrAppLaunch','noHandlerIdentityOutput');
    if(name==='ScreenCoordinateBasis'&&!denied)checks.push('observedUIFixedBasis','noFrameOrTouchMappingClaim');
    if(name==='FrameGeometry'&&!denied)checks.push('exactOwnedCaptureGeometry','noImplicitRecapture','noFrameOrTouchMappingClaim');
    if(group==='storage'&&!denied)checks.push('exclusiveCreate','existingDestinationRefused');
    cases.push({id:lane.id+'/'+mode+'/'+name,lane:lane.id,sdkRuntime:lane.sdkRuntime,artifact:lane.platform+'/'+mode,bundle,group,
      execution:lane.execution,expected:denied||providerUnsupported?'unsupported':'observation',
      helperSmoke:lane.execution==='helper'&&helperCases.includes(name),
      requiresManualProvisioning:false,
      requiresScenarioConfiguration:scenario&&!denied&&!providerUnsupported,checks});
  }
  const lifecycle=lanes.flatMap(l=>['observe','enforced'].flatMap(mode=>Object.entries(faultChecks).map(([fault,checks])=>({
    id:l.id+'/'+mode+'/fault/'+fault,lane:l.id,artifact:l.platform+'/'+mode,fault,
    checks:fault==='licenseRevoke'&&mode==='observe'?['observePolicyReported','noUnexpectedPrivilegeChange','cleanupComplete']:checks}))));
  const body={schema:'sdk_v2_qualification_plan_v1',candidate:{head:candidate.head,dirty:candidate.dirty,indexHiddenFlags:!!candidate.indexHiddenFlags},
    canonicalInventory:source.evidence.sha256,exampleCount:45,artifacts,lanes,cases,lifecycle,
    gates:['PC_COMPONENTS','APPLE_COMPONENTS','PACKAGE_BUILD','REAL_RUNNER_SMOKE','DEVICE_GROUND_TRUTH','STOP_AND_SOAK'],
    soakIterations:20,deviceQualified:false,
    limits:['RootHide/Rootless UI import and helper smoke remain unsupported.',
      'Root packages provision v2 and retire only exact historical v1 bundles during package installation.',
      'RootHide/Rootless are package flavors; their shared SDK identity remains rootfull.',
      'Observe license mode reports policy without requiring enforced-mode refusal.',
      'Preview success alone does not pass an enabled scenario.',
      'Package/installed SHA and TestHost ground truth require independent operator verification.',
      'No device transfer, install, script start, permission change or automatic touch is performed.']};
  return {...body,planSHA256:digest(body)};
}
export function verifyPlan(plan){
  assert.ok(plan&&typeof plan==='object','Invalid plan');
  const {planSHA256,...body}=plan;
  assert.ok(hash(planSHA256)&&digest(body)===planSHA256,'Plan digest mismatch');
  assert.ok(plan.schema==='sdk_v2_qualification_plan_v1'&&plan.exampleCount===45&&plan.deviceQualified===false,'Invalid plan schema');
  assert.ok(/^[a-f0-9]{40}$/.test(plan.candidate?.head)&&typeof plan.candidate.dirty==='boolean'&&typeof plan.candidate.indexHiddenFlags==='boolean'&&hash(plan.canonicalInventory),'Invalid plan candidate');
  assert.ok(plan.artifacts.length===8&&plan.cases.length===450&&new Set(plan.cases.map(c=>c.id)).size===450,'Invalid plan matrix');
  assert.ok(plan.lifecycle.length===100&&new Set(plan.lifecycle.map(c=>c.id)).size===100,'Invalid lifecycle matrix');
  return plan;
}
export function resultTemplate(plan){
  verifyPlan(plan);
  const pending=c=>({id:c.id,status:'NOT_RUN',artifactSHA256:null,inputSHA256:null,elapsedMs:null,samplesMs:[],evidence:null,
    checks:Object.fromEntries(c.checks.map(k=>[k,null]))});
  return {schema:'sdk_v2_manual_results_v1',planSHA256:plan.planSHA256,candidateSHA:plan.candidate.head,
    canonicalInventory:plan.canonicalInventory,deviceQualified:false,
    artifacts:plan.artifacts.map(a=>({id:a.id,status:'NOT_RUN',sha256:null,evidence:null})),
    cases:plan.cases.map(pending),lifecycle:plan.lifecycle.map(pending)};
}
export function reviewResults(plan,data){
  verifyPlan(plan);
  assert.ok(keys(data,['schema','planSHA256','candidateSHA','canonicalInventory','deviceQualified','artifacts','cases','lifecycle']),'Unknown/missing report fields');
  assert.ok(data.schema==='sdk_v2_manual_results_v1'&&data.deviceQualified===false,'Invalid report schema/qualification claim');
  assert.ok(data.planSHA256===plan.planSHA256&&data.candidateSHA===plan.candidate.head&&data.canonicalInventory===plan.canonicalInventory,'Report candidate/inventory mismatch');
  assert.ok(Array.isArray(data.artifacts)&&data.artifacts.length===8&&Array.isArray(data.cases)&&data.cases.length===450,'Incomplete report matrix');
  assert.ok(Array.isArray(data.lifecycle)&&data.lifecycle.length===100,'Incomplete lifecycle report');
  const artifactMap=new Map(),seen=new Set();
  let artifactFailures=0,artifactPending=0;
  for(const a of data.artifacts){
    assert.ok(keys(a,['id','status','sha256','evidence'])&&plan.artifacts.some(p=>p.id===a.id)&&!artifactMap.has(a.id),'Invalid/duplicate artifact');
    assert.ok(['PASS','FAIL','NOT_RUN','BLOCKED_ENV'].includes(a.status),'Invalid artifact status');
    if(a.status==='PASS')assert.ok(hash(a.sha256)&&evidence(a.evidence),'Artifact PASS requires hash/evidence');
    else if(a.status==='FAIL')++artifactFailures;else ++artifactPending;
    artifactMap.set(a.id,a);
  }
  const counts={PASS:0,FAIL:0,UNSUPPORTED:0,NOT_RUN:0,BLOCKED_ENV:0};
  const timings=[];
  for(const [rows,items] of [[data.cases,plan.cases],[data.lifecycle,plan.lifecycle]])for(const row of rows){
    assert.ok(keys(row,['id','status','artifactSHA256','inputSHA256','elapsedMs','samplesMs','evidence','checks']),'Unknown/missing case fields');
    const item=items.find(c=>c.id===row.id);assert.ok(item&&!seen.has(row.id),'Unknown/duplicate case');seen.add(row.id);
    assert.ok(Object.hasOwn(counts,row.status),'Invalid case status');++counts[row.status];
    assert.ok(keys(row.checks,item.checks)&&Object.values(row.checks).every(v=>v===null||typeof v==='boolean'),'Invalid case checks');
    assert.ok(Array.isArray(row.samplesMs)&&row.samplesMs.length<=20&&row.samplesMs.every(v=>Number.isSafeInteger(v)&&v>=0),'Invalid timing samples');
    if(row.status==='PASS'||row.status==='UNSUPPORTED'){
      assert.ok(!plan.candidate.dirty&&!plan.candidate.indexHiddenFlags,'Dirty candidate or hidden index flags cannot complete device evidence');
      assert.ok((row.status==='UNSUPPORTED')===(item.expected==='unsupported'),'Unexpected unsupported/PASS classification');
      const artifact=artifactMap.get(item.artifact);
      assert.ok(artifact.status==='PASS'&&row.artifactSHA256===artifact.sha256&&hash(row.inputSHA256),'Case artifact/input identity missing');
      assert.ok(Number.isSafeInteger(row.elapsedMs)&&row.elapsedMs>=0&&evidence(row.evidence),'Case timing/evidence missing');
      assert.ok(Object.values(row.checks).every(v=>v===true),'Case PASS requires every ground-truth/cleanup check');
      if(item.fault==='soak20'){
        assert.ok(row.samplesMs.length===20&&row.elapsedMs>=row.samplesMs.reduce((a,b)=>a+b,0),'Soak requires twenty actual bounded timing samples');
        const values=[...row.samplesMs].sort((a,b)=>a-b),p=n=>values[Math.ceil(values.length*n)-1];
        timings.push({case:item.id,samples:20,p50Ms:p(.5),p95Ms:p(.95),p99Ms:p(.99)});
      }
    }
  }
  const pending=counts.NOT_RUN+counts.BLOCKED_ENV+artifactPending;
  const failed=counts.FAIL+artifactFailures;
  return {schema:'sdk_v2_qualification_review_v1',candidateSHA:plan.candidate.head,planSHA256:plan.planSHA256,
    status:failed?'FAIL':pending?'INCOMPLETE':'OPERATOR_EVIDENCE_COMPLETE',counts,artifactFailures,artifactPending,
    timings,
    deviceQualified:false,artifactAuthenticityVerified:false,installedRuntimeSHAVerified:false,
    evidence:'structurally_checked_operator_reports_not_independent_device_attestation'};
}
export function renderChecklist(plan){
  const lines=['# SDK v2 qualification checklist',`Candidate: ${plan.candidate.head}; dirty: ${plan.candidate.dirty}`,
    `45 examples; 8 package variants; ${plan.cases.length} example/runtime/license and ${plan.lifecycle.length} lifecycle cases.`,
    'All device cases start NOT_RUN. Complete both preview and configured enabled ground truth where required.',
    'PC/Apple component success does not complete package/device gates. Keep real log references and independent artifact/installed identity evidence.',
    '',...plan.limits.map(x=>'- '+x),'',
    '| Case | Expected | Manual setup | Required checks |','|---|---|---|---|'];
  for(const c of plan.cases)lines.push(`| ${c.id} | ${c.expected} | ${c.requiresManualProvisioning||c.requiresScenarioConfiguration?'yes':'no'} | ${c.checks.join(', ')} |`);
  lines.push('','## Stop, failure and soak cases','','| Case | Required checks |','|---|---|');
  for(const c of plan.lifecycle)lines.push(`| ${c.id} | ${c.checks.join(', ')} |`);
  return lines.join('\n')+'\n';
}
