import assert from 'node:assert/strict';
import {mkdir,mkdtemp,readFile,rm,writeFile} from 'node:fs/promises';
import {spawnSync} from 'node:child_process';
import {tmpdir} from 'node:os';
import {basename,dirname,join,resolve} from 'node:path';
import {root} from '../scripts/lib/js-sdk-v2-contract.mjs';
import {createPlan,resultTemplate,reviewResults} from '../scripts/lib/sdk-v2-qualification.mjs';

const plan=await createPlan({head:'a'.repeat(40),dirty:false});
assert.equal(plan.artifacts.length,8);assert.equal(plan.cases.length,450);assert.equal(plan.lifecycle.length,100);
assert.equal(plan.cases.filter(c=>c.helperSmoke).length,10);
assert.equal(plan.cases.filter(c=>c.expected==='unsupported').length,80);
assert.equal(plan.cases.filter(c=>c.requiresScenarioConfiguration).length,96);
assert.equal(plan.cases.filter(c=>c.bundle==='Toast.tl'&&c.expected==='unsupported').length,4);
for(const bundle of ['Alert.tl','Dialog.tl']){
  assert.equal(plan.cases.filter(c=>c.bundle===bundle&&c.expected==='unsupported').length,4);
  assert.ok(plan.cases.filter(c=>c.bundle===bundle&&c.lane==='trollstore-native').every(c=>c.checks.includes('capabilityUnsupported')&&!c.requiresScenarioConfiguration));
  assert.ok(plan.cases.filter(c=>c.bundle===bundle&&c.expected==='observation').every(c=>c.checks.includes('actualResponseMatchesScenario')&&c.checks.includes('independentDisplayAndDismissal')&&c.checks.includes('explicitOperatorResponse')));
}
assert.ok(plan.cases.filter(c=>c.bundle==='Toast.tl'&&c.lane==='trollstore-native').every(c=>c.checks.includes('capabilityUnsupported')&&!c.requiresScenarioConfiguration));
assert.equal(plan.cases.filter(c=>c.bundle==='AppOpen.tl'&&c.expected==='unsupported').length,4);
assert.ok(plan.cases.filter(c=>c.bundle==='AppOpen.tl'&&c.expected==='observation').every(c=>c.checks.includes('exactSingleLaunchAttempt')&&c.checks.includes('acceptedNotForegroundClaim')&&c.checks.includes('independentForegroundObservation')&&c.checks.includes('noAutomaticRetry')));
assert.equal(plan.cases.filter(c=>c.bundle==='AppOpen.tl'&&c.expected==='observation').length,6);
assert.equal(plan.cases.filter(c=>c.bundle==='Zoom.tl'&&c.expected==='unsupported').length,2);
assert.ok(plan.cases.filter(c=>c.bundle==='Zoom.tl'&&c.expected==='observation').every(c=>c.checks.includes('atomicPairFrames')&&c.checks.includes('independentPinchEffect')&&c.requiresScenarioConfiguration));
assert.equal(plan.cases.filter(c=>c.bundle==='StorageStat.tl'&&c.expected==='observation').length,10);
assert.ok(plan.cases.filter(c=>c.bundle==='StorageStat.tl').every(c=>c.checks.includes('metadataOnly')&&c.checks.includes('pathHandleParity')&&!c.helperSmoke));
assert.equal(plan.cases.filter(c=>c.bundle==='StorageDigest.tl'&&c.expected==='observation').length,10);
assert.ok(plan.cases.filter(c=>c.bundle==='StorageDigest.tl').every(c=>c.checks.includes('exactKnownSHA256')&&c.checks.includes('noContentsReturned')&&!c.helperSmoke));
assert.equal(plan.cases.filter(c=>c.bundle==='AppURLSupport.tl'&&c.expected==='unsupported').length,4);
assert.ok(plan.cases.filter(c=>c.bundle==='AppURLSupport.tl'&&c.expected==='observation').every(c=>c.checks.includes('positiveOrUnknown')&&c.checks.includes('noURLOrAppLaunch')));
for(const [bundle,check] of [['StorageList.tl','noRecursionOrContents'],['FileReadAt.tl','cursorPreserved']]){
  const cases=plan.cases.filter(c=>c.bundle===bundle);
  assert.equal(cases.length,10);assert.ok(cases.every(c=>c.expected==='observation'&&c.checks.includes(check)&&!c.helperSmoke));
}
for(const bundle of ['ScreenCoordinateBasis.tl','FrameGeometry.tl']){
  const cases=plan.cases.filter(c=>c.bundle===bundle);
  assert.equal(cases.filter(c=>c.expected==='unsupported').length,2);
  assert.ok(cases.filter(c=>c.expected==='observation').every(c=>c.checks.includes('noFrameOrTouchMappingClaim')));
}
assert.ok(plan.cases.filter(c=>c.bundle==='AppOpen.tl'&&c.lane==='trollstore-native').every(c=>c.checks.includes('capabilityUnsupported')&&!c.requiresScenarioConfiguration));
assert.ok(plan.cases.filter(c=>c.bundle==='AppOpen.tl'&&c.lane==='rootfull-helper').every(c=>c.checks.includes('preflightUnsupported')&&!c.requiresScenarioConfiguration));
assert.ok(plan.cases.filter(c=>c.bundle==='Toast.tl'&&c.expected==='observation').every(c=>c.checks.includes('queuedNotRenderedClaim')&&c.checks.includes('independentDisplayAndExpiry')));
assert.ok(plan.cases.filter(c=>c.lane.startsWith('roothide')||c.lane.startsWith('rootless')).every(c=>c.sdkRuntime==='rootfull'));
assert.deepEqual(plan.lifecycle.find(c=>c.id==='rootfull-native/observe/fault/licenseRevoke').checks,['observePolicyReported','noUnexpectedPrivilegeChange','cleanupComplete']);
assert.ok(plan.lifecycle.find(c=>c.id==='rootfull-native/enforced/fault/licenseRevoke').checks.includes('authorizationRefused'));
const blank=resultTemplate(plan),initial=reviewResults(plan,blank);
assert.equal(initial.status,'INCOMPLETE');assert.equal(initial.counts.NOT_RUN,550);assert.equal(initial.artifactPending,8);
function completed(){
  const data=resultTemplate(plan);
  for(const [i,a] of data.artifacts.entries())Object.assign(a,{status:'PASS',sha256:(i+1).toString(16).repeat(64),evidence:'packages/'+i+'.json'});
  for(const [rows,items] of [[data.cases,plan.cases],[data.lifecycle,plan.lifecycle]])for(const row of rows){
    const spec=items.find(c=>c.id===row.id),a=data.artifacts.find(a=>a.id===spec.artifact);
    Object.assign(row,{status:spec.expected==='unsupported'?'UNSUPPORTED':'PASS',artifactSHA256:a.sha256,
      inputSHA256:'f'.repeat(64),elapsedMs:20,evidence:'logs/example.json',checks:Object.fromEntries(spec.checks.map(k=>[k,true]))});
    if(spec.fault==='soak20')row.samplesMs=Array(20).fill(1);
  }
  return data;
}
const good=completed(),review=reviewResults(plan,good);
assert.equal(review.status,'OPERATOR_EVIDENCE_COMPLETE');assert.equal(review.counts.PASS,470);assert.equal(review.counts.UNSUPPORTED,80);
assert.equal(review.deviceQualified,false);assert.equal(review.installedRuntimeSHAVerified,false);assert.equal(review.artifactAuthenticityVerified,false);
assert.equal(review.timings.length,10);assert.equal(review.timings[0].p95Ms,1);
for(const mutate of [
  d=>d.candidateSHA='b'.repeat(40),d=>d.deviceQualified=true,d=>d.planSHA256='0'.repeat(64),
  d=>d.cases.pop(),d=>d.cases[1].id=d.cases[0].id,d=>d.cases[0].status='UNSUPPORTED',
  d=>d.cases[0].checks.cleanupComplete=false,d=>d.cases[0].artifactSHA256='e'.repeat(64),
  d=>d.cases[0].evidence='../outside.json',d=>d.cases[0].inputSHA256=null,
  d=>d.cases[0].elapsedMs=NaN,d=>d.cases[0].rawOCR='PRIVATE',
  d=>d.artifacts[1].id=d.artifacts[0].id,d=>d.artifacts[0].status='NOT_RUN',
  d=>d.lifecycle.pop(),d=>d.lifecycle.find(c=>c.id.endsWith('/soak20')).samplesMs.pop(),
  d=>{const c=d.cases.find(c=>Object.hasOwn(c.checks,'configuredScenarioGroundTruth'));c.checks.configuredScenarioGroundTruth=false;}
]){const data=completed();mutate(data);assert.throws(()=>reviewResults(plan,data));}
const fail=completed();fail.cases[0].status='FAIL';assert.equal(reviewResults(plan,fail).status,'FAIL');
const blocked=completed();blocked.cases[0].status='BLOCKED_ENV';assert.equal(reviewResults(plan,blocked).status,'INCOMPLETE');
const dirty=await createPlan({head:'a'.repeat(40),dirty:true}),dirtyData=completed();dirtyData.planSHA256=dirty.planSHA256;
assert.throws(()=>reviewResults(dirty,dirtyData),/Dirty candidate/);
const hidden=await createPlan({head:'a'.repeat(40),dirty:false,indexHiddenFlags:true}),hiddenData=completed();hiddenData.planSHA256=hidden.planSHA256;
assert.throws(()=>reviewResults(hidden,hiddenData),/hidden index flags/);

const temp=await mkdtemp(join(tmpdir(),'ptios-qualification-cli-'));
const cli=(...args)=>spawnSync(process.execPath,['scripts/run-sdk-v2-qualification.mjs',...args],{cwd:root,encoding:'utf8',timeout:30000});
try{
  const out=join(temp,'plan');assert.equal(cli('--phase','plan','--out',out).status,0);
  const actual=JSON.parse(await readFile(join(out,'test-plan.json'),'utf8'));
  const results=JSON.parse(await readFile(join(out,'device-results.template.json'),'utf8'));
  assert.equal(actual.cases.length,450);assert.equal(results.lifecycle.length,100);
  const before=await readFile(join(out,'summary.json'));assert.notEqual(cli('--phase','plan','--out',out).status,0);
  assert.deepEqual(await readFile(join(out,'summary.json')),before);
  assert.notEqual(cli('--phase','plan','--phase','pc').status,0);
  assert.notEqual(cli('--phase','device').status,0);
  assert.notEqual(cli('--phase','plan','--jobs','8').status,0);
  assert.notEqual(cli('--phase','review').status,0);
  const reviewOut=join(temp,'review');
  assert.equal(cli('--phase','review','--plan',join(out,'test-plan.json'),'--results',join(out,'device-results.template.json'),'--out',reviewOut).status,2);
  if(process.platform!=='darwin'){
    const apple=join(temp,'apple');assert.equal(cli('--phase','apple','--out',apple).status,2);
    assert.equal(JSON.parse(await readFile(join(apple,'summary.json'),'utf8')).status,'BLOCKED_ENV');
  }
  const duplicate=join(temp,'duplicate.json');await writeFile(duplicate,'{"schema":1,"schema":2}');
  assert.notEqual(cli('--phase','review','--plan',join(out,'test-plan.json'),'--results',duplicate,'--out',join(temp,'invalid')).status,0);
}finally{assert.equal(dirname(resolve(temp)),resolve(tmpdir()));assert.ok(basename(temp).startsWith('ptios-qualification-cli-'));await rm(temp,{recursive:true,force:true});}
console.log('SDK v2 qualification plan/report PASS: 8 artifacts, 450 examples, 100 lifecycle cases, no implicit device PASS, strict evidence/soak/identity and exclusive offline CLI.');
