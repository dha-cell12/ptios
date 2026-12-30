import assert from 'node:assert/strict';
import {runInNewContext} from 'node:vm';
import {cp, lstat, link, mkdir, mkdtemp, readFile, readdir, rename, rm, symlink, unlink, writeFile} from 'node:fs/promises';
import {spawnSync} from 'node:child_process';
import {tmpdir} from 'node:os';
import {join, relative, resolve, sep} from 'node:path';
import {root, readSource} from '../scripts/lib/js-sdk-v2-contract.mjs';
import {bundleNames, canonicalSource, expectedFiles, sourceInventory, stageSuite, suiteName, verifySuite} from '../scripts/lib/js-sdk-v2-examples.mjs';

const canonical = await sourceInventory();
assert.equal(bundleNames.length,45);
assert.equal(expectedFiles.length,121);
const auto=[];
for(const bundle of bundleNames) {
  const m=JSON.parse(canonical.files.get(bundle+'/manifest.json'));
  if(m.execution==='auto') auto.push(bundle);
}
assert.deepEqual(auto,['FileReadAt.tl','Runtime.tl','StorageCreate.tl','StorageDigest.tl','StorageHandle.tl','StorageList.tl','StorageRead.tl','StorageStat.tl','SystemInfo.tl','Wait.tl']);
const zoomManifest=JSON.parse(canonical.files.get('Zoom.tl/manifest.json'));
const zoomScenario=JSON.parse(canonical.files.get('Zoom.tl/scenario.json'));
const zoomCode=canonical.files.get('Zoom.tl/main.js').toString('utf8');
assert.equal(zoomManifest.execution,'native');assert.equal(zoomManifest.profile,'rich');
assert.deepEqual(zoomManifest.optionalCapabilities,['touch.zoom']);assert.ok(!zoomManifest.requiredCapabilities.includes('touch.zoom'));
assert.equal(zoomScenario.enabled,false);
const zoomAccepted={ok:true,code:'ok',value:{completedCommands:1,effect:'injected',cleanupComplete:true,physicalCompletionVerified:false}},zoomUncertain={ok:false,code:'outcome_uncertain',retryable:false};
for(const [availability,enabled,reply,expectedCalls] of [[{ok:false,code:'unsupported'},true,zoomAccepted,0],
  [{ok:true},false,zoomAccepted,0],[{ok:true},true,zoomAccepted,1],[{ok:true},true,zoomUncertain,1]]){
  let effects=0;const module={exports:null};
  runInNewContext(zoomCode,{require:path=>{assert.equal(path,'./scenario.json');return {...zoomScenario,enabled};},
    module,console:{log(){}},device:{runtime:{require:capabilities=>{assert.equal(JSON.stringify(capabilities),'["touch.zoom"]');return availability;}},
    touch:{zoom:options=>{effects++;assert.deepEqual(options,zoomScenario.zoom);return reply;}}}});
  assert.equal(effects,expectedCalls);
  if(!availability.ok)assert.equal(module.exports,availability);
  else if(enabled)assert.equal(module.exports,reply);
  else assert.equal(module.exports.preview,true);
}
const statManifest=JSON.parse(canonical.files.get('StorageStat.tl/manifest.json'));
assert.equal(statManifest.execution,'auto');assert.equal(statManifest.profile,'core');
assert.deepEqual(statManifest.requiredCapabilities,['runtime.info','storage.stat','storage.open','file.stat','file.close']);
const statCode=canonical.files.get('StorageStat.tl/main.js').toString('utf8');
assert.equal(canonical.files.get('StorageStat.tl/storage/fixture.txt').length,11);
const statValue={schema:'storage_stat_v2',kind:'file',sizeBytes:'11',atomic:false,deviceQualified:false};
for(const fault of [false,true]){
  let reads=0,opens=0,handleStats=0,closes=0;const module={exports:null};
  const run=()=>runInNewContext(statCode,{module,console:{log(){}},device:{storage:{
    stat:path=>{assert.equal(path,'fixture.txt');reads++;return {ok:true,value:statValue};},
    open:(path,mode)=>{assert.equal(path,'fixture.txt');assert.equal(mode,'r');opens++;return {ok:true,value:{
      stat:()=>{handleStats++;return fault?{ok:false,code:'backend_unavailable'}:{ok:true,value:statValue};},
      close:()=>{closes++;return {ok:true,value:{closed:true,alreadyClosed:false}};}}};}}}});
  if(fault)assert.throws(run,/backend_unavailable/);else {run();assert.equal(module.exports.byPath,statValue);assert.equal(module.exports.byHandle,statValue);}
  assert.deepEqual([reads,opens,handleStats,closes],[1,1,1,1]);
}
const openManifest=JSON.parse(canonical.files.get('AppOpen.tl/manifest.json'));
const openScenario=JSON.parse(canonical.files.get('AppOpen.tl/scenario.json'));
const openCode=canonical.files.get('AppOpen.tl/main.js').toString('utf8');
assert.equal(openManifest.execution,'native');assert.equal(openManifest.profile,'rich');
assert.deepEqual(openManifest.optionalCapabilities,['app.open']);assert.ok(!openManifest.requiredCapabilities.includes('app.open'));
assert.deepEqual(openScenario,{enabled:false,bundleId:'com.apple.calculator'});
const launchAccepted={ok:true,code:'ok',value:{schema:'app_open_v2',effect:'accepted',foregroundVerified:false,deviceQualified:false}};
const launchUncertain={ok:false,code:'outcome_uncertain',retryable:false};
for(const [availability,enabled,reply,expectedCalls] of [[{ok:false,code:'unsupported'},false,launchAccepted,0],
  [{ok:false,code:'unsupported'},true,launchAccepted,0],[{ok:true},false,launchAccepted,0],
  [{ok:true},true,launchAccepted,1],[{ok:true},true,launchUncertain,1]]){
  let effects=0;const module={exports:null};
  runInNewContext(openCode,{require:path=>{assert.equal(path,'./scenario.json');return {...openScenario,enabled};},
    module,console:{log(){}},device:{runtime:{require:capabilities=>{assert.equal(JSON.stringify(capabilities),'["app.open"]');return availability;}},
    app:{open:options=>{effects++;assert.equal(options.bundleId,openScenario.bundleId);return reply;}}}});
  assert.equal(effects,expectedCalls);
  if(!availability.ok)assert.equal(module.exports,availability);
  else if(enabled)assert.equal(module.exports,reply);
  else assert.equal(module.exports.preview,true);
}
const toastManifest=JSON.parse(canonical.files.get('Toast.tl/manifest.json'));
assert.equal(toastManifest.execution,'native');
assert.ok(toastManifest.optionalCapabilities.includes('feedback.toast'));
assert.ok(!toastManifest.requiredCapabilities.includes('feedback.toast'));
const toastCode=canonical.files.get('Toast.tl/main.js').toString('utf8');
const toastScenario=JSON.parse(canonical.files.get('Toast.tl/scenario.json'));
const accepted={ok:true,code:'ok',value:{schema:'feedback_toast_v2',status:'queued',effect:'queued',renderedVerified:false,deviceQualified:false,durationMs:1500}};
const refused={ok:false,code:'unsupported',retryable:false};
for(const [availability,enabled,expected] of [[refused,false,0],[refused,true,0],[{ok:true},false,0],[{ok:true},true,1]]){
  let effects=0;const module={exports:null};
  runInNewContext(toastCode,{require:path=>{assert.equal(path,'./scenario.json');return {...toastScenario,enabled};},
    module,console:{log(){}},device:{runtime:{require:capabilities=>{assert.equal(JSON.stringify(capabilities),'["feedback.toast"]');return availability;}},
      feedback:{toast:options=>{effects++;assert.deepEqual(options,toastScenario.toast);return accepted;}}}});
  assert.equal(effects,expected);
  if(!availability.ok)assert.equal(module.exports,refused);
  else if(enabled)assert.equal(module.exports,accepted);
  else assert.equal(module.exports.preview,true);
}
for(const name of ['Alert','Dialog']){
  const kind=name.toLowerCase(),base=name+'.tl/';
  const manifest=JSON.parse(canonical.files.get(base+'manifest.json'));
  assert.equal(manifest.execution,'native');assert.equal(manifest.profile,'rich');
  assert.ok(manifest.optionalCapabilities.includes('feedback.'+kind));
  assert.ok(!manifest.requiredCapabilities.includes('feedback.'+kind));
  const scenario=JSON.parse(canonical.files.get(base+'scenario.json'));
  const code=canonical.files.get(base+'main.js').toString('utf8');
  const accepted=response=>({ok:true,code:'ok',value:{schema:'feedback_'+kind+'_v2',status:'closed',effect:'user_response',
    response,choiceIndex:response==='selected'?0:null,renderedVerified:false,deviceQualified:false}});
  const wanted=accepted(kind==='alert'?'confirmed':'selected'),cancelled=accepted('cancelled');
  const timeout={ok:false,code:'timeout',effect:'maybe_shown',retryable:false};
  for(const [available,enabled,reply,calls,matched] of [
    [refused,false,wanted,0,null],[refused,true,wanted,0,null],[{ok:true},false,wanted,0,null],
    [{ok:true},true,wanted,1,true],[{ok:true},true,cancelled,1,false],[{ok:true},true,timeout,1,false]]){
    let invoked=0;const module={exports:null};
    runInNewContext(code,{require:path=>{assert.equal(path,'./scenario.json');return {...scenario,enabled};},
      module,console:{log(){}},device:{runtime:{require:capabilities=>{assert.equal(JSON.stringify(capabilities),JSON.stringify(['feedback.'+kind]));return available;}},
        feedback:{[kind]:options=>{invoked++;assert.deepEqual(options,scenario[kind]);return reply;}}}});
    assert.equal(invoked,calls);
    if(!available.ok)assert.equal(module.exports,refused);
    else if(!enabled){assert.equal(module.exports.preview,true);assert.equal(module.exports.renderedVerified,false);}
    else {assert.equal(module.exports.result,reply);assert.equal(module.exports.scenarioMatched,matched);}
  }
}
const native=bundleNames.filter(b=>!auto.includes(b));
assert.equal(native.length,35);
for(const name of ['Alert','AppOpen','Dialog','Toast','Touch','FrameOCR','ScreenDescribe','ScreenDescribeContext','Screenshot','WaitColor','WaitImage','WaitText','Zoom']){
  assert.equal(JSON.parse(canonical.files.get(name+'.tl/scenario.json')).enabled,false,name);
}
for(const [path,pattern] of [
  ['Makefile',/before-package::\n\tnode "\$\(THEOS_PROJECT_DIR\)\/scripts\/stage-js-sdk-v2-examples\.mjs" --stage root-stage --root "\$\(THEOS_STAGING_DIR\)"/],
  ['stream-app/Makefile',/--stage troll-app --root "\$\$APP";[\s\S]*?ldid -Sapp\/entitlements\.plist "\$\$APP\/\$\(APP_NAME\)"/],
  ['stream-app/Makefile',/--verify troll-app --root "\$\(PAYLOAD_DIR\)\/\$\(APP_BUNDLE\)";[\s\S]*?zip -qr9/],
  ['.github/workflows/build.yml',/dpkg-deb -x "\$DEB_PATH" "\$ROOTFS"\n\s+node scripts\/stage-js-sdk-v2-examples\.mjs --verify "\$TLINK_PACKAGE_RUNTIME" --root "\$ROOTFS"/],
  ['.github/workflows/stream-app.yml',/unzip -q "\$TIPA_PATH" 'Payload\/StreamControl\.app\/Examples-JavaScript-v2\/\*' -d "\$SDK_EXAMPLES_VERIFY"\n\s+node scripts\/stage-js-sdk-v2-examples\.mjs --verify trollstore --root "\$SDK_EXAMPLES_VERIFY"/]
])assert.match(await readSource(path),pattern,path);

const triggerSource=(await readSource('.github/workflows/stream-app.yml')).split('\njobs:')[0];
for(const path of ['Examples-JavaScript-v2/**','test/js-sdk-v2-examples-package-test.mjs'])assert.equal(triggerSource.split("      - '"+path+"'\n").length,3,'Package source and test paths must trigger push/PR checks');

const temp=await mkdtemp(join(tmpdir(),'ptios-sdk-examples-'));
const cli=(...args)=>spawnSync(process.execPath,['scripts/stage-js-sdk-v2-examples.mjs',...args],{cwd:root,encoding:'utf8',timeout:30000});
const successful=(...args)=>{const result=cli(...args);assert.equal(result.status,0,result.stderr);assert.match(result.stdout,new RegExp(canonical.evidence.sha256));return result;};
try {
  const rootStage=join(temp,'root-stage'),trollApp=join(temp,'StreamControl.app'),rootless=join(temp,'rootless'),tipa=join(temp,'tipa');
  for(const path of [rootStage,trollApp,rootless,tipa])await mkdir(path);
  const userFolder=join(rootStage,'var','mobile','Library','TLinkauto','scripts','user-projects','Runtime.tl');
  await mkdir(userFolder,{recursive:true});
  const userFile=join(userFolder,'main.js');await writeFile(userFile,'do not overwrite existing user data');
  await writeFile(join(trollApp,'UserState.txt'),'unchanged');
  successful('--stage','root-stage','--root',rootStage);
  successful('--stage','troll-app','--root',trollApp);
  successful('--verify','rootfull','--root',rootStage);
  successful('--verify','roothide','--root',rootStage);
  await mkdir(join(rootless,'var','jb'),{recursive:true});
  await cp(join(rootStage,'usr'),join(rootless,'var','jb','usr'),{recursive:true});
  successful('--verify','rootless','--root',rootless);
  assert.notEqual(cli('--verify','rootfull','--root',rootless).status,0,'Wrong extracted layout must fail');
  await mkdir(join(tipa,'Payload'),{recursive:true});
  await cp(trollApp,join(tipa,'Payload','StreamControl.app'),{recursive:true});
  successful('--verify','trollstore','--root',tipa);
  successful('--verify','troll-app','--root',trollApp);
  assert.deepEqual(await verifySuite(rootStage,'rootfull'),await verifySuite(trollApp,'troll-app'));
  // Idempotence, fixed source destination and no user directory writes.
  assert.deepEqual(await stageSuite(rootStage,'root-stage'),canonical.evidence);
  assert.equal(await readFile(userFile,'utf8'),'do not overwrite existing user data');
  assert.equal(await readFile(join(trollApp,'UserState.txt'),'utf8'),'unchanged');
  assert.deepEqual(await readdir(userFolder),['main.js']);
  for(const [base,prefix] of [[rootStage,[]],[rootless,['var','jb']]]){
    const retired=join(base,...prefix,'var','mobile','Library','TLinkauto','scripts','examples','Old.tl');
    await mkdir(retired,{recursive:true});const old=join(retired,'main.js');await writeFile(old,'legacy user bytes');
    await assert.rejects(verifySuite(base,base===rootStage?'rootfull':'rootless'),/Retired JavaScript v1 examples/);
    assert.equal(await readFile(old,'utf8'),'legacy user bytes'); // Refuse, never delete from supplied trees.
    await unlink(old);
    await writeFile(join(retired,'record.raw'),'1\n'); // RAW is not JavaScript v1.
    assert.deepEqual(await verifySuite(base,base===rootStage?'rootfull':'rootless'),canonical.evidence);
  }
  assert.notEqual(cli('--stage','rootless','--root',rootless).status,0);
  assert.notEqual(cli('--stage','troll-app','--root',trollApp,'--other','x').status,0);
  // Refuse changed bytes (including same-size content) and extra/missing files.
  const suite=join(trollApp,suiteName),sample=join(suite,'Runtime.tl','main.js');
  const original=await readFile(sample),modified=Buffer.from(original);modified[0]^=1;
  await writeFile(sample,modified);
  await assert.rejects(verifySuite(trollApp,'troll-app'),/differs from canonical/);
  await assert.rejects(stageSuite(trollApp,'troll-app'),/differs from canonical/);
  assert.deepEqual(await readFile(sample),modified,'Do not repair/overwrite an existing staged tree');
  await writeFile(sample,original);
  const unknown=join(suite,'StorageCreate.tl','storage','result.txt');
  await writeFile(unknown,'not a packaged fixture');
  await assert.rejects(stageSuite(trollApp,'troll-app'),/Unexpected suite entry/);
  await unlink(unknown); await unlink(sample);
  await assert.rejects(verifySuite(trollApp,'troll-app'),/Missing suite files/);
  await writeFile(sample,original,{flag:'wx'});
  assert.deepEqual(await verifySuite(trollApp,'troll-app'),canonical.evidence);
  // Source preflight happens before any destination directory is created.
  const source=join(temp,'mutations'),badTarget=join(temp,'bad-target');await cp(canonicalSource,source,{recursive:true});
  await mkdir(badTarget);
  const scenario=join(source,'Touch.tl','scenario.json'),scenarioBytes=await readFile(scenario);
  const data=JSON.parse(scenarioBytes);data.enabled=true;await writeFile(scenario,JSON.stringify(data));
  await assert.rejects(stageSuite(badTarget,'root-stage',source),/scenario must ship disabled/);
  assert.deepEqual(await readdir(badTarget),[]);
  await writeFile(scenario,scenarioBytes);
  const declared=join(source,'Runtime.tl','manifest.json'),manifestBytes=await readFile(declared);
  const m=JSON.parse(manifestBytes);m.requiredCapabilities.push('admin.raw');await writeFile(declared,JSON.stringify(m));
  await assert.rejects(sourceInventory(source),/unknown capability/);
  await writeFile(declared,manifestBytes);
  const duplicate=manifestBytes.toString('utf8').replace(/\{/, '{"api\\u0056ersion":2,');
  await writeFile(declared,duplicate);
  await assert.rejects(sourceInventory(source),/Duplicate decoded example metadata key/);
  const blocked=JSON.parse(manifestBytes);blocked.requiredCapabilities.push('ui.snapshot');
  await writeFile(declared,JSON.stringify(blocked));await assert.rejects(sourceInventory(source),/required blocked capability/);
  const nativeOnly=JSON.parse(manifestBytes);nativeOnly.requiredCapabilities.push('app.frontmost');
  await writeFile(declared,JSON.stringify(nativeOnly));await assert.rejects(sourceInventory(source),/auto required capability lacks helper provider/);
  const explicitHelper=JSON.parse(manifestBytes);explicitHelper.execution='helper';
  await writeFile(declared,JSON.stringify(explicitHelper));await assert.rejects(sourceInventory(source),/unexpected runner/);
  await writeFile(declared,manifestBytes);
  const unlisted=join(source,'FrameMatch.tl','assets','private.png');await writeFile(unlisted,Buffer.from('not read'));
  await assert.rejects(sourceInventory(source),/Unexpected suite entry/);await unlink(unlisted);
  const file=join(source,'Runtime.tl','main.js'),outside=join(temp,'outside.txt');
  await writeFile(outside,'outside');await unlink(file);await link(outside,file);
  await assert.rejects(sourceInventory(source),/Unsafe\/oversized file/);await unlink(file);
  await writeFile(file,canonical.files.get('Runtime.tl/main.js'),{flag:'wx'});
  // Directory symlink/junction supported on Windows without developer mode.
  const outsideDir=join(temp,'outside-dir');await mkdir(outsideDir);
  const sourceAsset=join(source,'ImageOpen.tl','assets'),saved=join(temp,'assets-before-link');
  await rename(sourceAsset,saved);await symlink(outsideDir,sourceAsset,process.platform==='win32'?'junction':'dir');
  await assert.rejects(sourceInventory(source),/Unsafe directory/);
  await unlinkOrRmdir(sourceAsset);await rename(saved,sourceAsset);
  const linkedRoot=join(temp,'link-root');await mkdir(linkedRoot);
  await symlink(outsideDir,join(linkedRoot,'usr'),process.platform==='win32'?'junction':'dir');
  await assert.rejects(stageSuite(linkedRoot,'root-stage'),/Unsafe directory/);
  assert.deepEqual(await readdir(outsideDir),[]);assert.equal(await readFile(outside,'utf8'),'outside');
  // Refuse a symlink at the complete suite destination, even if it points
  // to a valid tree. No writes to the linked directory.
  const linkedApp=join(temp,'linked-app');await mkdir(linkedApp);
  await symlink(source,join(linkedApp,suiteName),process.platform==='win32'?'junction':'dir');
  await assert.rejects(stageSuite(linkedApp,'troll-app'),/Unsafe directory/);
  assert.deepEqual((await sourceInventory(source)).evidence,canonical.evidence);
  console.log('SDK v2 common examples package staging/verification PASS: 45 bundles, 121 files; '+
    'Root/TrollStore byte parity, rootless layout, no overwrite, strict source allowlist and link/tamper faults. '+
    '10 auto / 35 native-only examples; no runtime/device qualification.');
}finally{
  const rel=relative(resolve(tmpdir()),resolve(temp));
  assert.ok(rel.startsWith('ptios-sdk-examples-')&&!rel.includes(sep)&&!(await lstat(temp)).isSymbolicLink());
  await rm(temp,{recursive:true,force:true});
}

async function unlinkOrRmdir(path) {
  // Node unlink removes directory symlinks/junctions, not their targets.
  assert.equal((await lstat(path)).isSymbolicLink(),true);
  await unlink(path);
}
