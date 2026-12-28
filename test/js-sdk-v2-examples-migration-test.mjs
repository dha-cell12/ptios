import assert from 'node:assert/strict';
import {readFile,mkdtemp,realpath,rm} from 'node:fs/promises';
import {join,dirname,resolve,basename} from 'node:path';
import {tmpdir} from 'node:os';
import {spawnSync} from 'node:child_process';
import {root,readSource} from '../scripts/lib/js-sdk-v2-contract.mjs';
import {renderRetiredInventory,verifyRetiredInventory} from '../scripts/lib/js-sdk-v2-retired-example-inventory.mjs';
await verifyRetiredInventory();
const header=await renderRetiredInventory();
assert.equal((header.match(/^        \{/gm)||[]).length,63);
assert.ok(!header.includes('Touch Simulation From Raw Data'),'RAW is an independent native fixture');
for(const text of ['apiVersion','device.captureFrame','device.touchDown'])assert.ok(!header.includes(text),'Only fingerprints are shipped');
const [postinst,make,tool,core]=await Promise.all([
  'layout/DEBIAN/postinst','Makefile','sdk-examples/main.mm','shared/jsruntime/TLinkJSExamplesMigrationPOSIX.h'
].map(readSource));
assert.match(make,/SUBPROJECTS = [^\n]*sdk-examples/);
assert.match(postinst,/tlinkauto-sdk-examples --install/);
assert.ok(postinst.indexOf('chown -R mobile:mobile')<postinst.indexOf('tlinkauto-sdk-examples --install'));
assert.match(postinst,/WARNING: SDK v2 example migration incomplete/);
assert.match(tool,/TLinkJailbreakPath\(@"\/usr\/share\/tlinkauto\/Examples-JavaScript-v2"\)/);
assert.match(tool,/geteuid\(\)!=0/);assert.match(tool,/TLINK_ROOTLESS_RUNTIME/);
assert.match(tool,/@"\/rootfs\/var\/mobile"/);
assert.match(tool,/base\+"\/Library\/TLinkauto\/scripts"/);
assert.ok(!tool.includes('canonical(data)'),'Never resolve user-owned descendant aliases');
assert.match(core,/importSuite\(source,destination/);assert.match(core,/installedSuite\(destination/);
assert.match(core,/RENAME_EXCL/);assert.match(core,/snapshotLegacy/);assert.match(core,/stamp\(entry,f.second\)/);
assert.doesNotMatch(core,/remove_all|system\(|executeScript|runScript|rm -rf/);
const listing=await readSource('TLinkauto/TLinkauto/ScriptListViewController.m');
assert.match(listing,/insertObject:suite atIndex:0/);
assert.match(listing,/displayNameForScriptPath/);assert.match(listing,/@"RAW & Saved Scripts"/);
const archive=JSON.parse(await readFile(join(root,'test/fixtures/legacy-js-v1/inventory.json'),'utf8'));
assert.equal(new Set(archive.entries.filter(e=>e.previousPath.startsWith('layout/')).map(e=>e.previousPath.split('/').at(-2))).size,21);
if(process.platform==='darwin'){
  const temp=await mkdtemp(join(tmpdir(),'ptios-sdk-install-check-'));
  const run=(command,args,expected=0)=>{const r=spawnSync(command,args,{cwd:root,encoding:'utf8',timeout:120000});
    assert.equal(r.status,expected,(r.stdout||'')+(r.stderr||'')+(r.error?.message||''));if(r.stdout)process.stdout.write(r.stdout);};
  try{
    const binary=join(temp,'migration');
    run('xcrun',['clang++','-std=c++14','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-fno-omit-frame-pointer',
      join(root,'test/js-sdk-v2-examples-migration-posix-test.cpp'),'-o',binary]);
    run(binary,[join(root,'Examples-JavaScript-v2'),join(root,'test/fixtures/legacy-js-v1/rootfull')]);
    for(const mode of ['rootfull','roothide','rootless'])run('xcrun',['--sdk','iphoneos','clang++','-std=c++14',
      '-target','arm64-apple-ios15.0','-fsyntax-only','-fobjc-arc','-fobjc-arc-exceptions','-Wall','-Wextra','-Werror',
      '-DTLINK_ROOTHIDE_RUNTIME='+(mode==='roothide'?'1':'0'),'-DTLINK_ROOTLESS_RUNTIME='+(mode==='rootless'?'1':'0'),
      join(root,'sdk-examples/main.mm')]);
    const desktop=join(temp,'installer');
    run('xcrun',['clang++','-std=c++14','-fobjc-arc','-fobjc-arc-exceptions','-Wall','-Wextra','-Werror',
      '-framework','Foundation',join(root,'sdk-examples/main.mm'),'-o',desktop]);
    run(desktop,[],64);run(desktop,['--install'],69);
    console.log('SDK v2 migration Apple I/O, installer host refusal and all three iPhoneOS flavor compilation gates PASS; device install not claimed.');
  }finally{
    assert.equal(await realpath(dirname(temp)),await realpath(tmpdir()));assert.ok(basename(temp).startsWith('ptios-sdk-install-check-'));
    await rm(resolve(temp),{recursive:true,force:true});
  }
}else console.log('SDK v2 install migration fingerprints/package wiring PASS: 21 known JS bundles; Apple native I/O/compilation NOT RUN on this host.');
