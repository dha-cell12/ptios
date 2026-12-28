import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {lstat, mkdir, mkdtemp, readFile, readdir, realpath, rm, symlink, unlink, writeFile} from 'node:fs/promises';
import {spawnSync} from 'node:child_process';
import {tmpdir} from 'node:os';
import {join, relative, resolve, sep} from 'node:path';
import {root, readSource} from '../scripts/lib/js-sdk-v2-contract.mjs';
import {restoreSDKV2LegacyExamples,sdkV2LegacyExamplesSpec as spec} from '../scripts/lib/js-sdk-v2-legacy-examples-baseline.mjs';
import {stageSuite,verifySuite} from '../scripts/lib/js-sdk-v2-examples.mjs';

const ui=await readSource(spec.path);
const hash=s=>createHash('sha256').update(s).digest('hex');
const archive=JSON.parse(await readSource('test/fixtures/legacy-js-v1/inventory.json'));
assert.equal(archive.schema,'retired_js_v1_fixtures_v1');assert.equal(archive.productionShipped,false);
assert.equal(archive.entries.length,82);assert.equal(archive.javascriptFiles,42);
assert.equal(archive.entries.filter(e=>e.path.endsWith('.js')).length,42);
assert.equal(new Set(archive.entries.map(e=>e.path)).size,82);
for(const entry of archive.entries){
  assert.ok(entry.path.startsWith('test/fixtures/legacy-js-v1/')&&!entry.path.includes('/../'));
  const bytes=await readFile(join(root,entry.path));assert.equal(bytes.length,entry.bytes);assert.equal(hash(bytes),entry.sha256);
  await assert.rejects(lstat(join(root,entry.previousPath)),{code:'ENOENT'},'Retired production/test-host entry must be absent');
}
assert.equal(hash(ui),spec.currentHash);
const before=restoreSDKV2LegacyExamples(ui,spec.path);
assert.equal(hash(before),spec.beforeHash);
assert.equal(restoreSDKV2LegacyExamples(before,spec.path),before);
assert.throws(()=>restoreSDKV2LegacyExamples(ui+'\n// unrelated change\n',spec.path),/complete S5d/);
for(const marker of ['seedCompatibilitySuiteIfNeeded','_attemptedCompatibilitySeed','installCompatibilitySuite',
  'packagedCompatibilityExampleNamesWithError','installCompatibilityExamples','writeCompatibilityScriptAtPath',
  'legacyCompatibility','CompatibilityExamples','Compatibility Suite','Compatibility Tests','@"apiVersion": @1']){
  assert.ok(before.includes(marker),'Historical evidence missing: '+marker);
  assert.ok(!ui.includes(marker),'Retired producer present in current UI: '+marker);
}
for(const marker of ['TLinkJSSDKTemplateManifest','TLinkJSSDKTemplateSource','TLinkJSSDKTemplateEntry',
  'Import SDK v2 Examples','confirmSDKExamplesImport','submitSDKExamplesImport','TLinkJSExamplesImportSubmit'])
  assert.ok(ui.includes(marker),'Missing canonical example path: '+marker);
assert.equal((ui.match(/TLinkJSExamplesImportSubmit\(/g)||[]).length,1);
assert.equal((ui.match(/writeScriptBundleAtPath:scriptPath error:&err/g)||[]).length,2);
assert.match(ui,/- \(void\)viewDidLoad[\s\S]*?\[self reloadScripts\];/);
const loadStart=ui.indexOf('- (void)viewDidLoad\n{'),loadEnd=ui.indexOf('- (void)viewDidLayoutSubviews',loadStart);
assert.ok(loadStart>=0&&loadEnd>loadStart);
assert.doesNotMatch(ui.slice(loadStart,loadEnd),/submitSDKExamplesImport|confirmSDKExamplesImport|writeScriptBundleAtPath/);
const app=await readSource('stream-app/app/Makefile'),pkg=await readSource('stream-app/Makefile'),workflow=await readSource('.github/workflows/stream-app.yml');
assert.doesNotMatch(app,/StreamControl_RESOURCE_DIRS[^\n]*CompatibilityExamples/);
assert.doesNotMatch(pkg,/cp[^\n]*CompatibilityExamples|test -f[^\n]*CompatibilityExamples/);
assert.match(pkg,/test ! -e "\$\$APP\/CompatibilityExamples"; test ! -L/);
assert.match(pkg,/test ! -e "\$\(PAYLOAD_DIR\)\/\$\(APP_BUNDLE\)\/CompatibilityExamples"; test ! -L/);
assert.match(workflow,/if grep -Fi 'Payload\/StreamControl.app\/CompatibilityExamples'[^\n]+\n[^\n]+\n\s+exit 1/);
assert.match(workflow,/test ! -e "\$APP\/CompatibilityExamples"\n\s+test ! -L/);
assert.match(workflow,/node --check "\$script"/,'Legacy fixture syntax qualification remains');
assert.doesNotMatch(workflow,/grep[^\n]*info\.playSettings\.speed[^\n]*ScriptsViewController\.mm/,
  'TrollStore CI must not require the retired demo source after SDK v2 retirement');
for(const marker of ['TLinkJSSDKTemplateManifest','TLinkJSSDKTemplateSource','TLinkJSSDKTemplateEntry'])
  assert.ok(workflow.includes("grep -q '"+marker+"' stream-app/app/ScriptsViewController.mm"),
    'Current v2 template wiring must remain required by the workflow: '+marker);
assert.ok(workflow.includes("grep -Fq '[_currentConfig[@\"speed\"] description]' stream-app/app/PlaySettingsViewController.mm"),
  'Native play-speed validation is checked in its current implementation');
assert.ok((await readSource('stream-app/app/PlaySettingsViewController.mm')).includes('[_currentConfig[@"speed"] description]'));
for(const [path,flag] of [['Test-TLinkSmartWaitV1.ps1','RunSmoke'],['Test-TLinkRunHistoryV1.ps1','RunFailureSmoke'],['Test-TLinkEventChannelV1.ps1','RunScriptSmoke']]){
  const script=await readSource('scripts/'+path);
  const guard='if ($'+flag+' -and $Runtime -eq "trollstore" -and [string]::IsNullOrWhiteSpace($ScriptPath)) {';
  assert.ok(script.includes(guard)&&script.indexOf(guard)<script.indexOf('[Net.Sockets.TcpClient]::new()'));
  assert.ok(!script.includes('scripts/Compatibility Tests/'));assert.match(script,/scripts\/examples\/.*Smoke\.tl/);
}
const temp=await realpath(await mkdtemp(join(tmpdir(),'ptios-v1-lab-examples-')));
const cli=(...args)=>spawnSync(process.execPath,['scripts/prepare-trollstore-v1-lab-examples.mjs',...args],{cwd:root,encoding:'utf8',timeout:30000});
try{
  const lab=join(temp,'local-v1-fixtures'),result=cli(lab);
  assert.equal(result.status,0,result.stderr);assert.match(result.stdout,/Prepared 12 explicit JavaScript v1 lab fixtures/);
  const entries=await readdir(lab);assert.equal(entries.length,12);
  for(const entry of entries){
    assert.match(entry,/^\d\d .+\.tl$/);
    assert.deepEqual((await readdir(join(lab,entry))).sort(),['info.plist','main.js','manifest.json']);
    assert.deepEqual(await readFile(join(lab,entry,'main.js')),await readFile(join(root,'test','fixtures','legacy-js-v1','trollstore',entry.slice(0,-3)+'.js')));
    assert.deepEqual(JSON.parse(await readFile(join(lab,entry,'manifest.json'),'utf8')),{runtime:'javascriptcore',runtimeLocation:'in-process',entry:'main.js',apiVersion:1,coordinateSpace:'native-pixels'});
    assert.match(await readFile(join(lab,entry,'info.plist'),'utf8'),/<key>Entry<\/key><string>main.js<\/string>/);
  }
  const preserved=join(lab,'01 Runtime Storage.tl','main.js');await writeFile(preserved,'lab user edits');
  assert.notEqual(cli(lab).status,0);assert.equal(await readFile(preserved,'utf8'),'lab user edits');
  assert.notEqual(cli().status,0);assert.notEqual(cli(join(temp,'missing','new')).status,0);
  const linked=join(temp,'linked'),outside=join(temp,'outside');await mkdir(outside);
  await symlink(outside,linked,process.platform==='win32'?'junction':'dir');
  assert.notEqual(cli(linked).status,0);assert.notEqual(cli(join(linked,'new')).status,0);
  assert.deepEqual(await readdir(outside),[]);
  await unlink(linked);
  const appRoot=join(temp,'StreamControl.app'),payload=join(temp,'tipa');await mkdir(appRoot);
  const legacy=join(appRoot,'cOmPaTiBiLiTyExAmPlEs');await mkdir(legacy);
  await writeFile(join(legacy,'hold.txt'),'preserved');
  await assert.rejects(stageSuite(appRoot,'troll-app'),/Retired CompatibilityExamples/);
  assert.deepEqual(await readdir(appRoot),['cOmPaTiBiLiTyExAmPlEs']);
  assert.equal(await readFile(join(legacy,'hold.txt'),'utf8'),'preserved');
  await mkdir(join(payload,'Payload'),{recursive:true});
  const clean=join(payload,'Payload','StreamControl.app');await mkdir(clean);
  await stageSuite(clean,'troll-app');await verifySuite(payload,'trollstore');
  const stale=join(clean,'CompatibilityExamples');await mkdir(stale);
  await assert.rejects(verifySuite(clean,'troll-app'),/Retired CompatibilityExamples/);
  await assert.rejects(verifySuite(payload,'trollstore'),/Retired CompatibilityExamples/);
  assert.deepEqual(await readdir(stale),[]);
  // A link/junction, not just a directory, must be refused.
  const other=join(temp,'Other.app');await mkdir(other);
  await symlink(outside,join(other,'CompatibilityExamples'),process.platform==='win32'?'junction':'dir');
  await assert.rejects(stageSuite(other,'troll-app'),/Retired CompatibilityExamples/);
  assert.deepEqual(await readdir(outside),[]);await unlink(join(other,'CompatibilityExamples'));
  console.log('SDK v2 S5d PASS: actual UI no v1 producer, exact historical inverse, legacy-free stage and TIPA verification, offline 12-fixture lab staging/no overwrite, explicit TS device smoke path. Apple/device NOT RUN.');
}finally{
  const rel=relative(resolve(await realpath(tmpdir())),resolve(temp));
  assert.ok(rel.startsWith('ptios-v1-lab-examples-')&&!rel.includes(sep)&&!(await lstat(temp)).isSymbolicLink());
  await rm(temp,{recursive:true,force:true});
}
