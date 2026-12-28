import assert from 'node:assert/strict';
import {cp, link, mkdir, mkdtemp, readFile, rename, rm, symlink, writeFile} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {basename,dirname,join,resolve} from 'node:path';
import {fileURLToPath} from 'node:url';
import {inventory,modelCommit,stageTessdata,verifyCanonical,verifyTessdata} from './stage-tesseract-model-package.mjs';

const repository=resolve(dirname(fileURLToPath(import.meta.url)),'..');
const read=async path=>(await readFile(join(repository,path),'utf8')).replaceAll('\r\n','\n');
const assets=await verifyCanonical();
assert.equal(assets.size,5);
const compiled=await read('shared/TLinkManagedTessdataInventory.h');
assert.ok(compiled.includes(modelCommit),'Native inventory must use the same immutable commit');
for(const name of ['eng.traineddata','vie.traineddata']){
  assert.ok(compiled.includes(name),'Native model name must match: '+name);
  assert.ok(compiled.includes(String(inventory[name].size)),'Native model byte count must match: '+name);
  assert.ok(compiled.toLowerCase().includes(inventory[name].sha256),'Native model hash must match: '+name);
}
const [rootMake,trollMake,rootCI,trollCI,attributes]=await Promise.all(
  ['Makefile','stream-app/Makefile','.github/workflows/build.yml','.github/workflows/stream-app.yml','.gitattributes'].map(read));
assert.match(rootMake,/stage-tesseract-model-package\.mjs[^\n]*--stage root-stage/);
assert.match(trollMake,/stage-tesseract-model-package\.mjs[^\n]*--stage troll-app/);
assert.match(trollMake,/stage-tesseract-model-package\.mjs[^\n]*--verify troll-app/);
assert.match(rootCI,/stage-tesseract-model-package\.mjs --verify "\$TLINK_PACKAGE_RUNTIME"/);
assert.match(trollCI,/stage-tesseract-model-package\.mjs --verify trollstore/);
assert.match(attributes,/third_party\/tessdata_fast\/4\.1\.0\/\* -text/);

const tempRoot=resolve(tmpdir()),tmp=await mkdtemp(join(tempRoot,'ptios-tessdata-package-'));
const root=join(tmp,'root'),rootless=join(tmp,'rootless'),troll=join(tmp,'trollstore');
const rootRelative=['usr','share','tlinkauto','tesseract','tessdata'];
const dest=join(root,...rootRelative),trollApp=join(troll,'Payload','StreamControl.app');
try{
  await mkdir(root);await mkdir(rootless);await mkdir(trollApp,{recursive:true});
  await stageTessdata(root,'root-stage');
  await stageTessdata(root,'root-stage'); // exact idempotence, no replacing files
  await verifyTessdata(root,'rootfull');await verifyTessdata(root,'roothide');
  await mkdir(join(rootless,'var','jb'),{recursive:true});
  await cp(join(root,'usr'),join(rootless,'var','jb','usr'),{recursive:true});
  await verifyTessdata(rootless,'rootless');
  await stageTessdata(trollApp,'troll-app');
  await verifyTessdata(trollApp,'troll-app');await verifyTessdata(troll,'trollstore');
  await assert.rejects(()=>verifyTessdata(root,'rootless'));
  await assert.rejects(()=>stageTessdata(root,'rootless'));
  await assert.rejects(()=>verifyTessdata(root,'not-a-target'));
  const english=join(dest,'eng.traineddata'),saved=join(tmp,'eng.saved');
  await rename(english,saved);
  await assert.rejects(()=>verifyTessdata(root,'rootfull'),/allowlist mismatch/);
  await assert.rejects(()=>stageTessdata(root,'root-stage'),/allowlist mismatch/);
  await rename(saved,english);
  const changed=Buffer.from(assets.get('eng.traineddata'));changed[0]^=1;
  await writeFile(english,changed);
  await assert.rejects(()=>verifyTessdata(root,'roothide'),/SHA-256 mismatch/);
  await assert.rejects(()=>stageTessdata(root,'root-stage'),/SHA-256 mismatch/);
  await writeFile(english,assets.get('eng.traineddata'));
  await writeFile(join(dest,'extra.traineddata'),'untrusted');
  await assert.rejects(()=>verifyTessdata(root,'rootfull'),/allowlist mismatch/);
  await rm(join(dest,'extra.traineddata'));
  // A matching hash is insufficient: hardlinked model payloads are refused.
  await rename(english,saved);await link(saved,english);
  await assert.rejects(()=>verifyTessdata(root,'rootfull'),/Unsafe model file/);
  await rm(english);await rename(saved,english);
  // Refuse links anywhere in the directory chain, including Windows junctions.
  const original=join(root,'usr','share','tlinkauto','tesseract'),outside=join(tmp,'outside');
  await rename(original,outside);await symlink(outside,original,process.platform==='win32'?'junction':'dir');
  await assert.rejects(()=>verifyTessdata(root,'rootfull'),/Unsafe model directory/);
  await assert.rejects(()=>stageTessdata(root,'root-stage'),/Unsafe model directory/);
  await rm(original);await rename(outside,original);
  await verifyTessdata(root,'rootfull');
  console.log('Tesseract package PASS: immutable upstream blobs, SHA-256/size/allowlist, compiled inventory, Rootfull/RootHide/Rootless/TrollStore placement, idempotence, incomplete/tampered/extra/link rejection (portable staged fixtures; Apple artifacts/device unqualified).');
}finally{
  assert.equal(dirname(tmp),tempRoot);assert.ok(basename(tmp).startsWith('ptios-tessdata-package-'));
  await rm(tmp,{recursive:true,force:true});
}
