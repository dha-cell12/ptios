import assert from 'node:assert/strict';
import {spawnSync,execFileSync} from 'node:child_process';
import {link,lstat,mkdir,mkdtemp,readFile,realpath,readdir,rename,rm,symlink,unlink,writeFile} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {join,relative,resolve,sep} from 'node:path';
import {root,readSource} from '../scripts/lib/js-sdk-v2-contract.mjs';
import {sourceInventory,stageSuite,suiteName} from '../scripts/lib/js-sdk-v2-examples.mjs';
import {sourceFiles,prepare,cases} from '../scripts/lib/testhost-sdk-v2-observations.mjs';
import {discoverAppleChecks} from '../scripts/lib/apple-native-diagnostics.mjs';
import {verifyCanonical,stageTessdata,modelCommit} from '../scripts/stage-tesseract-model-package.mjs';
import {candidateInputBlobs,checkoutSnapshot,helperCases,toastProviderInputs,modalProviderInputs,appObservationInputs,appOpenInputs,zoomInputs,storageStatInputs,p3bProviderInputs,managedExpansionInputs,deferredReadinessInputs,uiLocalHostInputs,parseQualificationArgs,reviewHelperSummary,verifyExactTree} from '../scripts/lib/js-sdk-v2-qualification-preflight.mjs';

const expectedSHA='a'.repeat(40),inventory=await sourceInventory(),lab=await sourceFiles(),models=await verifyCanonical();
assert.deepEqual(parseQualificationArgs(['--expected-sha',expectedSHA,'--package','rootfull','one','--package','trollstore','two']).packages,
  [{target:'rootfull',path:'one'},{target:'trollstore',path:'two'}]);
for(const args of [[],['--expected-sha','A'.repeat(40)],['--expected-sha',expectedSHA+'\n'],['--expected-sha',expectedSHA,'--expected-sha',expectedSHA],
  ['--expected-sha',expectedSHA,'--helper-summary','x'],['--expected-sha',expectedSHA,'--helper-repeat','1'],
  ['--expected-sha',expectedSHA,'--helper-summary','x','--helper-repeat','01'],['--expected-sha',expectedSHA,'--helper-summary','x','--helper-repeat','21'],
  ['--expected-sha',expectedSHA,'--package','root-stage','x'],['--expected-sha',expectedSHA,'--package','rootfull','x','--package','rootfull','x'],
  ['--expected-sha',expectedSHA,'--lab-dir','-bad'],['--expected-sha',expectedSHA,'--lab-dir','x\0'],['--expected-sha',expectedSHA,'--unknown','x']]){
  assert.throws(()=>parseQualificationArgs(args));
}
const uid=n=>'00000000-0000-0000-0000-'+String(n).padStart(12,'0');
function helperReport(repeat=2){
  const results=Array.from({length:repeat*5},(_,i)=>({ok:true,state:'completed',apiVersion:2,execution:'helper',helperInstanceId:uid(1),
    sessionId:uid(i+10),runId:uid(i+1000),runLogVerified:true,workerRetired:true,nativeRPCCount:0,test:helperCases[i%5],iteration:Math.floor(i/5)+1}));
  return {ok:true,suite:'sdk-v2-readonly',repeat,planned:repeat*5,attempted:repeat*5,passed:repeat*5,failed:0,notRun:0,results,
    evidence:'local_helper_runtime_smoke_not_device_qualification',fixtureInventorySHA256:inventory.evidence.sha256,deviceQualified:false};
}
function review(data,repeat=2){return reviewHelperSummary(data,inventory.evidence.sha256,repeat);}
const positive=review(helperReport());assert.equal(positive.status,'STRUCTURAL_SMOKE_COMPLETE');assert.equal(positive.passed,10);
assert.equal(positive.runtimeSHAVerified,false);assert.equal(positive.runLogsReverified,false);
assert.equal(review({ok:false,error:'helper_handshake_failed_or_incompatible'}).status,'BLOCKED_BEFORE_SUITE');
assert.equal(review({ok:false,error:'canonical_fixture_unavailable_or_changed',test:'Runtime',
  hint:'Import current SDK v2 Examples into a fresh managed folder first. No scripts were started.'}).status,'BLOCKED_BEFORE_SUITE');
const failed=helperReport();failed.ok=false;failed.results=failed.results.slice(0,3);
failed.results[2]={ok:false,error:'PRIVATE_DIAGNOSTIC_CANARY',startRetried:false,startAcknowledged:false,test:'StorageHandle',iteration:1};
Object.assign(failed,{attempted:3,passed:2,failed:1,notRun:7});
assert.equal(review(failed).status,'BLOCKED_CASE_FAILED');
assert.ok(!JSON.stringify(review(failed)).includes('PRIVATE_DIAGNOSTIC_CANARY'));
for(const mutate of [v=>v.repeat=1,v=>v.planned=9,v=>v.attempted=9,v=>v.passed=9,v=>v.failed=1,v=>v.notRun=1,v=>v.ok=false,
  v=>v.deviceQualified=true,v=>v.fixtureInventorySHA256='f'.repeat(64),v=>v.evidence='device_pass',v=>v.extra='secret',
  v=>v.results[0].test='Wait',v=>v.results[0].iteration=2,v=>v.results[0].apiVersion=true,v=>v.results[0].execution='native',
  v=>v.results[0].runLogVerified=false,v=>v.results[0].workerRetired=false,v=>v.results[0].state='running',v=>v.results[0].nativeRPCCount=1,
  v=>v.results[0].helperInstanceId=uid(2),v=>v.results[0].runId=v.results[1].runId,v=>v.results[0].sessionId=v.results[1].sessionId,
  v=>v.results[0].runId='bad',v=>v.results[0].rawLog='PRIVATE_DIAGNOSTIC_CANARY',v=>v.results.pop()]){
  const data=helperReport();mutate(data);assert.throws(()=>review(data));
}
for(const mutate of [v=>v.results[2].startRetried=true,v=>v.results[2].startAcknowledged=true,v=>v.results[2].error='x'.repeat(1025),
  v=>v.results[2].state='completed',v=>v.failed=0,v=>{v.results.push(helperReport().results[3]);v.attempted++;v.notRun--;v.passed++;}]){
  const data=structuredClone(failed);mutate(data);assert.throws(()=>review(data));
}
assert.throws(()=>review(helperReport(),1));
assert.throws(()=>review({ok:true,error:'invented'}));
assert.throws(()=>review({ok:false,error:'bad',test:'unknown',hint:'not valid'}));

const temp=await realpath(await mkdtemp(join(tmpdir(),'ptios-sdk-v2-qualification-preflight-'))),repo=join(temp,'candidate');
const gitEnv=Object.fromEntries(Object.entries(process.env).filter(([k])=>!/^GIT_/i.test(k)));
gitEnv.GIT_TERMINAL_PROMPT='0';
function git(args){return execFileSync('git',['-c','core.autocrlf=false','-c','commit.gpgsign=false','-c','core.hooksPath='+join(temp,'no-hooks'),...args],
  {cwd:repo,env:gitEnv,encoding:'utf8',timeout:30000,stdio:['ignore','pipe','pipe']}).trim();}
async function put(base,path,bytes){
  const target=join(base,...path.split('/'));await mkdir(join(target,'..'),{recursive:true});await writeFile(target,bytes,{flag:'wx'});
}
const invoke=(...args)=>spawnSync(process.execPath,[join(repo,'scripts','preflight-js-sdk-v2-qualification.mjs'),...args],
  {cwd:repo,encoding:'utf8',timeout:30000,maxBuffer:1024*1024,env:gitEnv});
function output(result,status,reason){
  if(result.error)throw result.error;
  assert.equal(result.status,status,result.stderr+' '+result.stdout);const data=JSON.parse(result.stdout);
  assert.equal(data.reason,reason);assert.equal(data.evidence.device_verified,false);assert.equal(data.evidence.qualification_complete,false);
  assert.equal(data.evidence.runtimeSHAVerified,false);assert.equal(data.evidence.artifactAuthenticityVerified,false);
  assert.equal(data.evidence.appleQ1,'not_run_by_preflight');assert.equal(data.evidence.runtimeQ2,'not_run_by_preflight');assert.equal(data.evidence.deviceQ3,'not_run_by_preflight');
  assert.ok(!result.stdout.includes('PRIVATE_DIAGNOSTIC_CANARY')&&!result.stdout.includes(uid(1))&&!result.stdout.includes(temp.replaceAll('\\','\\\\')));
  return data;
}
try{
  await mkdir(repo);
  // A tiny isolated fixture repo contains the actual offline CLI/source/checker
  // declaration bytes only. No user repo commit, checkout, fetch or push.
  const files=new Map();
  for(const [p,data] of inventory.files)files.set(suiteName+'/'+p,data);
  for(const [name,data] of models)files.set('third_party/tessdata_fast/4.1.0/'+name,data);
  for(const name of cases)for(const leaf of ['main.js','manifest.json'])
    files.set('Qualification-JavaScript-v2/'+name+'/'+leaf,lab.files.get(name+'.tl/'+leaf));
  files.set('Qualification-JavaScript-v2/common/observation.js',lab.files.get(cases[0]+'.tl/lib/observation.js'));
  files.set('Qualification-JavaScript-v2/common/storage-README.txt',lab.files.get(cases[0]+'.tl/storage/qualification/README.txt'));
  files.set('Qualification-JavaScript-v2/README.md',await readFile(join(root,'Qualification-JavaScript-v2','README.md')));
  for(const path of ['.gitattributes','shared/jsruntime/TLinkJSExamplesInventory.h','shared/jsruntime/TLinkJSHelperV2Qualification.h',
    'shared/jsruntime/TLinkJSContract.def','tlinkauto-jsd/TLinkJSHelperV2QualificationNative.h','scripts/preflight-js-sdk-v2-qualification.mjs','scripts/prepare-testhost-sdk-v2-observations.mjs',
    'shared/TLinkManagedTessdataInventory.h','scripts/stage-tesseract-model-package.mjs',
    ...['js-sdk-v2-qualification-preflight','js-sdk-v2-contract','js-sdk-v2-examples','js-sdk-v2-example-inventory','testhost-sdk-v2-observations','testhost-sdk-v2-observation-source','apple-native-diagnostics'].map(x=>'scripts/lib/'+x+'.mjs'),
    '.github/workflows/build.yml','.github/workflows/stream-app.yml','.github/workflows/test-host.yml']){
    files.set(path,Buffer.from(await readSource(path),'utf8'));
  }
  assert.equal(toastProviderInputs.length,10);
  assert.equal(modalProviderInputs.length,7);
  assert.equal(appObservationInputs.length,18);
  assert.equal(appOpenInputs.length,3);
  assert.equal(zoomInputs.length,6);assert.equal(storageStatInputs.length,9);
  for(const path of [...toastProviderInputs,...modalProviderInputs,...appObservationInputs,...appOpenInputs,...zoomInputs,...storageStatInputs,...p3bProviderInputs,...managedExpansionInputs,...deferredReadinessInputs,...uiLocalHostInputs])files.set(path,Buffer.from(await readSource(path),'utf8'));
  const checks=await discoverAppleChecks(root);assert.equal(checks.checks.length,110);assert.equal(checks.unsupported.length,0);
  for(const c of checks.checks)files.set('scripts/'+c.name,Buffer.from(await readSource('scripts/'+c.name),'utf8'));
  files.set('fixture-marker.txt',Buffer.from('clean\n'));
  for(const [path,bytes] of files)await put(repo,path,bytes);
  git(['init','--template=','--object-format=sha1','-q']);git(['add','--all']);
  git(['-c','user.name=Qualification Fixture','-c','user.email=fixture@example.invalid','commit','-qm','test-only local fixture']);
  const candidate=git(['rev-parse','HEAD']),arg=['--expected-sha',candidate];
  const clean=await checkoutSnapshot(repo);assert.equal(clean.head,candidate);assert.equal(clean.dirty,false);assert.equal(clean.indexHiddenFlags,false);
  assert.equal(candidateInputBlobs(repo,candidate,new Map([['fixture-marker.txt',Buffer.from('clean\n')]])).matches,true);
  assert.equal(candidateInputBlobs(repo,candidate,new Map([['fixture-marker.txt',Buffer.from('tamper\n')]])).matches,false);
  assert.equal(candidateInputBlobs(repo,candidate,new Map([['absent.txt',Buffer.from('untracked')]])).matches,false);
  const base=output(invoke(...arg),0,'local_structural_preflight_only');
  assert.equal(base.status,'READY_FOR_MANUAL_QUALIFICATION');assert.equal(base.candidateInputs.matchedCount,257);assert.equal(base.candidateInputs.fileCount,257);
  assert.equal(base.inventories.canonical.sha256,inventory.evidence.sha256);assert.equal(base.inventories.lab.sha256,lab.evidence.sha256);
  assert.deepEqual(base.inventories.ocrModels,{modelCommit,modelCount:2,fileCount:5,compiledInventoryMatches:true});
  assert.equal(base.inventories.helper.fileCount,15);assert.equal(base.checkers.independent,110);assert.equal(base.checkers.executed,false);
  assert.equal(base.checks.lab,'NOT_PROVIDED');assert.equal(base.checks.helperSummary,'NOT_PROVIDED');assert.deepEqual(base.checks.packages,[]);
  output(invoke('--expected-sha','f'.repeat(40)),1,'candidate_sha_mismatch');
  assert.equal(invoke('--expected-sha',candidate,'--helper-summary','bad').status,2);
  const marker=join(repo,'fixture-marker.txt'),untracked=join(repo,'private-untracked.txt');
  await writeFile(untracked,'PRIVATE_DIAGNOSTIC_CANARY',{flag:'wx'});
  let dirty=output(invoke(...arg),1,'checkout_dirty');assert.equal(dirty.checkout.dirty,true);assert.equal(dirty.candidateInputs.matches,true);
  await unlink(untracked);
  // A changed typed toast provider cannot be mistaken for the candidate even
  // when the canonical examples and generated inventory remain identical.
  const toastPath=join(repo,'shared/jsruntime/TLinkJSFeedbackCore.h'),toastBytes=await readFile(toastPath);
  await writeFile(toastPath,Buffer.concat([toastBytes,Buffer.from('\n// test-only mutation\n')]));
  const toastDirty=output(invoke(...arg),1,'checkout_dirty');
  assert.equal(toastDirty.candidateInputs.matches,false);assert.equal(toastDirty.candidateInputs.matchedCount,base.candidateInputs.fileCount-1);
  await writeFile(toastPath,toastBytes);
  const modalPath=join(repo,'shared/jsruntime/TLinkJSModalCore.h'),modalBytes=await readFile(modalPath);
  await writeFile(modalPath,Buffer.concat([modalBytes,Buffer.from('\n// test-only modal mutation\n')]));
  const modalDirty=output(invoke(...arg),1,'checkout_dirty');
  assert.equal(modalDirty.candidateInputs.matches,false);assert.equal(modalDirty.candidateInputs.matchedCount,base.candidateInputs.fileCount-1);
  await writeFile(modalPath,modalBytes);
  const appGuardPath=join(repo,'shared/TLinkLicenseHotState.h'),appGuardBytes=await readFile(appGuardPath);
  await writeFile(appGuardPath,Buffer.concat([appGuardBytes,Buffer.from('\n// test-only app guard mutation\n')]));
  const appGuardDirty=output(invoke(...arg),1,'checkout_dirty');
  assert.equal(appGuardDirty.candidateInputs.matches,false);assert.equal(appGuardDirty.candidateInputs.matchedCount,base.candidateInputs.fileCount-1);
  await writeFile(appGuardPath,appGuardBytes);
  const appOpenPath=join(repo,'shared/jsruntime/TLinkJSAppOpenCore.h'),appOpenBytes=await readFile(appOpenPath);
  await writeFile(appOpenPath,Buffer.concat([appOpenBytes,Buffer.from('\n// test-only app open mutation\n')]));
  const appOpenDirty=output(invoke(...arg),1,'checkout_dirty');
  assert.equal(appOpenDirty.candidateInputs.matches,false);assert.equal(appOpenDirty.candidateInputs.matchedCount,base.candidateInputs.fileCount-1);
  await writeFile(appOpenPath,appOpenBytes);
  // Check every named source independently against its committed Git blob.
  // Then dirty only this exact set in the isolated checkout and verify that the
  // actual CLI's matched count decreases by *all* unique inputs. This proves
  // source-list coverage without rescanning all 257 blobs for each single byte.
  const inputPaths=['shared/jsruntime/TLinkJSZoomCore.h','shared/jsruntime/TLinkJSStorageStatCore.h','shared/jsruntime/TLinkJSCoordinateBasisCore.h','shared/jsruntime/TLinkJSFrameGeometryBindings.h','shared/jsruntime/TLinkJSStorageDigestCore.h','shared/jsruntime/TLinkJSStorageListCore.h','shared/jsruntime/TLinkJSFileReadAtCore.h','shared/jsruntime/TLinkJSAppURLCore.h','pccontrol/jsruntime/TLinkSDKAppURLRoot.inc','shared/jsruntime/TLinkJSDeferredReadinessCore.h','shared/jsruntime/TLinkJSAXProbeCore.h','shared/jsruntime/TLinkJSAXProbeBindings.h','shared/TLinkAccessibilityTree.h','shared/TLinkAccessibilityTree.mm','shared/TLinkAXExistingReadLane.h','shared/TLinkAXV1ButtonBindings.h','shared/TLinkNativeBudget.h','shared/TLinkAXSnapshotOutput.h','shared/jsruntime/TLinkJSAXPublicControlCore.h','shared/jsruntime/TLinkJSAXPublicControlBindings.h','shared/jsruntime/TLinkJSUIBatchCore.h','shared/jsruntime/TLinkJSUIBatchBindings.h','shared/jsruntime/TLinkJSUIForegroundDarwin.h','shared/TLinkAXSelectorPlan.h','shared/TLinkAXSelectorMode.h','shared/TLinkAXSelectorPolicy.h','shared/TLinkUTF8TailWindow.h','shared/jsruntime/TLinkJSUISelectorCompatCore.h','shared/jsruntime/TLinkJSUISelectorCompatBindings.h','shared/jsruntime/TLinkJSUIReadinessCore.h','shared/jsruntime/TLinkJSClipboardReadinessCore.h','shared/jsruntime/TLinkJSStorageRemovalCore.h','shared/jsruntime/TLinkJSUILocalHostCore.h','shared/jsruntime/TLinkJSOwnAppReadSession.h','shared/jsruntime/TLinkJSOwnAppReadBindings.h','shared/jsruntime/TLinkJSOwnAppUI.js','shared/jsruntime/TLinkJSOwnAppUISource.h','shared/jsruntime/TLinkJSOwnAppUIKit.h','shared/jsruntime/TLinkJSUIBrokerCore.h','shared/jsruntime/TLinkJSUIBrokerIO.h','shared/jsruntime/TLinkJSUIBrokerDarwin.h','shared/jsruntime/TLinkJSUIBrokerApp.h','shared/jsruntime/TLinkJSUIBrokerUIKit.h','shared/TLinkHelperSocketIO.h','shared/TLinkSaturatedTime.h','test-host/THUIReadinessPanel.mm','test-host/main.mm','test-host/Info.plist','scripts/build_tlink_testhost.py'];
  assert.equal(new Set(inputPaths).size,inputPaths.length);
  const originals=new Map();
  for(const input of inputPaths){
    const path=join(repo,input),bytes=await readFile(path);
    const edited=Buffer.concat([bytes,Buffer.from('\n// test-only new provider mutation\n')]);
    assert.deepEqual(candidateInputBlobs(repo,candidate,new Map([[input,bytes]])),
      {matches:true,matchedCount:1,fileCount:1},input);
    assert.deepEqual(candidateInputBlobs(repo,candidate,new Map([[input,edited]])),
      {matches:false,matchedCount:0,fileCount:1},input);
    originals.set(path,bytes);await writeFile(path,edited);
  }
  const providerChanges=output(invoke(...arg),1,'checkout_dirty');
  assert.deepEqual(providerChanges.candidateInputs,
    {matches:false,matchedCount:base.candidateInputs.fileCount-inputPaths.length,fileCount:base.candidateInputs.fileCount});
  for(const [path,bytes] of originals)await writeFile(path,bytes);
  // A corrupt or missing source model fails before any optional package evidence.
  const sourceModel=join(repo,'third_party','tessdata_fast','4.1.0','eng.traineddata');
  const originalModel=models.get('eng.traineddata'),corruptModel=Buffer.from(originalModel);corruptModel[0]^=1;
  await writeFile(sourceModel,corruptModel);
  output(invoke(...arg),1,'source_model_inventory_mismatch');await writeFile(sourceModel,originalModel);
  await unlink(sourceModel);output(invoke(...arg),1,'source_model_inventory_mismatch');await writeFile(sourceModel,originalModel,{flag:'wx'});
  const modelHeader=join(repo,'shared','TLinkManagedTessdataInventory.h'),headerBytes=await readFile(modelHeader);
  await writeFile(modelHeader,Buffer.concat([headerBytes,Buffer.from('\n// local edited inventory\n')]));
  const modelHeaderDirty=output(invoke(...arg),1,'checkout_dirty');assert.equal(modelHeaderDirty.candidateInputs.matches,false);
  assert.equal(modelHeaderDirty.candidateInputs.matchedCount,base.candidateInputs.fileCount-1);await writeFile(modelHeader,headerBytes);
  assert.equal(git(['status','--porcelain']),'');
  await writeFile(marker,'staged\n');git(['add','fixture-marker.txt']);output(invoke(...arg),1,'checkout_dirty');
  await writeFile(marker,'clean\n');git(['add','fixture-marker.txt']);assert.equal(git(['status','--porcelain']),'');
  for(const flag of ['assume-unchanged','skip-worktree']){
    git(['update-index','--'+flag,'fixture-marker.txt']);await writeFile(marker,'hidden\n');
    const hidden=output(invoke(...arg),1,'checkout_hidden_index_flags');assert.equal(hidden.checkout.indexHiddenFlags,true);
    await writeFile(marker,'clean\n');git(['update-index','--no-'+flag,'fixture-marker.txt']);
  }
  assert.equal(git(['status','--porcelain']),'');
  // Local replace refs may alias an unchanged SHA to a different commit/tree.
  // Make such a ref only inside this isolated fixture and prove the preflight
  // uses the original object.
  const originalTree=git(['ls-tree',candidate,'--','fixture-marker.txt']);
  await writeFile(marker,'replacement\n');git(['add','fixture-marker.txt']);
  const replacementTree=git(['write-tree']);
  const replacementCommit=git(['-c','user.name=Qualification Fixture','-c','user.email=fixture@example.invalid','commit-tree',replacementTree,'-m','test-only replace fixture']);
  await writeFile(marker,'clean\n');git(['add','fixture-marker.txt']);
  git(['replace',candidate,replacementCommit]);
  assert.notEqual(git(['ls-tree',candidate,'--','fixture-marker.txt']),originalTree);
  assert.equal(candidateInputBlobs(repo,candidate,new Map([['fixture-marker.txt',Buffer.from('clean\n')]])).matches,true);
  assert.equal(candidateInputBlobs(repo,candidate,new Map([['fixture-marker.txt',Buffer.from('replacement\n')]])).matches,false);
  output(invoke(...arg),0,'local_structural_preflight_only');git(['replace','-d',candidate]);
  // Lab source is treated as data, even on a dirty checkout. A syntactically
  // valid but throwing top-level CommonJS payload must not execute.
  const labCommon=join(repo,'Qualification-JavaScript-v2','common','observation.js'),cleanCommon=await readFile(labCommon);
  await writeFile(labCommon,Buffer.concat([Buffer.from("throw new Error('PRIVATE_DIAGNOSTIC_CANARY');\n"),cleanCommon]));
  const changed=output(invoke(...arg),1,'checkout_dirty');assert.equal(changed.candidateInputs.matches,false);
  output(invoke('--expected-sha','f'.repeat(40)),1,'candidate_sha_mismatch');
  const canaryStage=join(temp,'syntax-only-stage');
  const prep=spawnSync(process.execPath,[join(repo,'scripts','prepare-testhost-sdk-v2-observations.mjs'),canaryStage],{cwd:repo,env:gitEnv,encoding:'utf8',timeout:30000});
  assert.equal(prep.status,0,prep.stderr);assert.match(prep.stdout,/Prepared 6 manual-only/);
  assert.ok((await readFile(join(canaryStage,'DeviceSettings.tl','lib','observation.js'),'utf8')).startsWith("throw new Error('PRIVATE_DIAGNOSTIC_CANARY');"));
  await writeFile(labCommon,cleanCommon);
  const commonDir=join(repo,'Qualification-JavaScript-v2','common'),heldCommon=join(temp,'saved-common');
  await rename(commonDir,heldCommon);await symlink(heldCommon,commonDir,process.platform==='win32'?'junction':'dir');
  const refusedPrep=spawnSync(process.execPath,[join(repo,'scripts','prepare-testhost-sdk-v2-observations.mjs'),join(temp,'unsafe-stage')],{cwd:repo,env:gitEnv,encoding:'utf8',timeout:30000});
  assert.notEqual(refusedPrep.status,0);await unlink(commonDir);await rename(heldCommon,commonDir);
  assert.equal(git(['status','--porcelain']),'');
  const labDir=join(temp,'lab'),helperDir=join(temp,'helper'),rootPkg=join(temp,'rootpkg'),tipa=join(temp,'tipa');
  await prepare(labDir);await mkdir(helperDir);await mkdir(rootPkg);await mkdir(join(tipa,'Payload','StreamControl.app'),{recursive:true});
  for(const [path,bytes] of inventory.files)if(helperCases.some(name=>path.startsWith(name+'.tl/')))await put(helperDir,path,bytes);
  // The five-input verifier does not traverse unrelated siblings or logs.
  await put(helperDir,'unrelated/private.txt','PRIVATE_DIAGNOSTIC_CANARY');
  await stageSuite(rootPkg,'root-stage');await stageSuite(join(tipa,'Payload','StreamControl.app'),'troll-app');
  await stageTessdata(rootPkg,'root-stage');await stageTessdata(join(tipa,'Payload','StreamControl.app'),'troll-app');
  const helperFile=join(temp,'helper-summary.json');await writeFile(helperFile,JSON.stringify(helperReport()),{flag:'wx'});
  const allArgs=[...arg,'--lab-dir',labDir,'--helper-inputs',helperDir,'--package','rootfull',rootPkg,'--package','trollstore',tipa,
    '--helper-summary',helperFile,'--helper-repeat','2'];
  const full=output(invoke(...allArgs),0,'local_structural_preflight_only');
  assert.equal(full.checks.lab,'BYTE_MATCH');assert.equal(full.checks.helperInputs,'SELECTED_FIVE_BYTE_MATCH');
  assert.deepEqual(full.checks.packages.map(x=>[x.target,x.status]),[['rootfull','BYTE_MATCH'],['trollstore','BYTE_MATCH']]);
  for(const item of full.checks.packages)assert.deepEqual(item.ocrModels,{status:'BYTE_MATCH',modelCommit,modelCount:2,fileCount:5});
  assert.equal(full.checks.helperSummary.status,'STRUCTURAL_SMOKE_COMPLETE');assert.equal(full.checks.helperSummary.passed,10);
  assert.equal(full.checks.helperSummary.runLogsReverified,false);assert.equal(full.checks.helperSummary.runtimeSHAVerified,false);
  assert.equal(await readFile(join(helperDir,'unrelated','private.txt'),'utf8'),'PRIVATE_DIAGNOSTIC_CANARY');
  const labFile=join(labDir,'DeviceSettings.tl','main.js'),original=await readFile(labFile);
  await writeFile(labFile,Buffer.alloc(original.length,0x58));
  output(invoke(...arg,'--lab-dir',labDir),1,'lab_input_mismatch');await writeFile(labFile,original);
  const extra=join(labDir,'DeviceSettings.tl','storage','qualification','unexpected.json');
  await writeFile(extra,'PRIVATE_DIAGNOSTIC_CANARY',{flag:'wx'});output(invoke(...arg,'--lab-dir',labDir),1,'lab_input_mismatch');await unlink(extra);
  const outside=join(temp,'external-main.js');await writeFile(outside,original,{flag:'wx'});
  await unlink(labFile);await link(outside,labFile);
  output(invoke(...arg,'--lab-dir',labDir),1,'lab_input_mismatch');await unlink(labFile);await writeFile(labFile,original,{flag:'wx'});
  const nested=join(labDir,'DeviceSettings.tl','lib'),backup=join(temp,'saved-lib');await rename(nested,backup);
  await symlink(backup,nested,process.platform==='win32'?'junction':'dir');
  output(invoke(...arg,'--lab-dir',labDir),1,'lab_input_mismatch');await unlink(nested);await rename(backup,nested);
  await verifyExactTree(labDir,lab.files);
  const logs=join(helperDir,'Runtime.tl','_logs');await mkdir(logs);await writeFile(join(logs,'private.log'),'PRIVATE_DIAGNOSTIC_CANARY');
  output(invoke(...arg,'--helper-inputs',helperDir),1,'helper_input_mismatch');
  const packFile=join(rootPkg,'usr','share','tlinkauto',suiteName,'Runtime.tl','main.js');
  const packBytes=await readFile(packFile);await writeFile(packFile,Buffer.alloc(packBytes.length,0x58));
  output(invoke(...arg,'--package','rootfull',rootPkg),1,'package_inventory_mismatch');await writeFile(packFile,packBytes);
  const packageModel=join(rootPkg,'usr','share','tlinkauto','tesseract','tessdata','eng.traineddata');
  await writeFile(packageModel,corruptModel);output(invoke(...arg,'--package','rootfull',rootPkg),1,'package_model_inventory_mismatch');
  await writeFile(packageModel,originalModel);
  const trollModel=join(tipa,'Payload','StreamControl.app','tesseract','tessdata','vie.traineddata');
  await unlink(trollModel);output(invoke(...arg,'--package','trollstore',tipa),1,'package_model_inventory_mismatch');
  await writeFile(trollModel,models.get('vie.traineddata'),{flag:'wx'});
  const failedSummary=join(temp,'failed-summary.json');await writeFile(failedSummary,JSON.stringify(failed),{flag:'wx'});
  const blocked=output(invoke(...arg,'--helper-summary',failedSummary,'--helper-repeat','2'),1,'helper_smoke_not_complete');
  assert.equal(blocked.checks.helperSummary.status,'BLOCKED_CASE_FAILED');assert.equal(blocked.checks.helperSummary.passed,2);
  const bad=join(temp,'bad-summary.json');
  for(const raw of ['{"ok":false,"\\u006fk":true}','\ufeff{}','x'.repeat(128*1024+1),JSON.stringify({...helperReport(),fixtureInventorySHA256:'f'.repeat(64)})]){
    await writeFile(bad,raw);output(invoke(...arg,'--helper-summary',bad,'--helper-repeat','2'),1,'helper_summary_invalid');
  }
  output(invoke(...arg,'--helper-summary',helperFile,'--helper-repeat','1'),1,'helper_summary_invalid');
  const linkedSummary=join(temp,'linked-summary.json');await link(helperFile,linkedSummary);
  output(invoke(...arg,'--helper-summary',linkedSummary,'--helper-repeat','2'),1,'helper_summary_invalid');await unlink(linkedSummary);
  // Re-run the clean real CLI with optional evidence omitted; no output file,
  // mutation or change to the synthetic candidate checkout occurs.
  output(invoke(...arg),0,'local_structural_preflight_only');assert.equal(git(['status','--porcelain']),'');
  console.log('S5j offline preflight PASS: actual CLI clean/dirty/mismatch/hidden-index, 257 Git blobs, six lab and five helper inputs, extracted example/model package byte checks, strict helper smoke summary and separate qualification flags (isolated synthetic checkout/fixtures; no device).');
}finally{
  const rel=relative(await realpath(tmpdir()),temp);assert.ok(rel.startsWith('ptios-sdk-v2-qualification-preflight-')&&!rel.includes(sep)&&!(await lstat(temp)).isSymbolicLink());
  await rm(temp,{recursive:true,force:true,maxRetries:5,retryDelay:100});
}
