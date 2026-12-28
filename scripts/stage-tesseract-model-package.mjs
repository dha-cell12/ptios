import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {constants} from 'node:fs';
import {lstat, mkdir, open, readdir, realpath} from 'node:fs/promises';
import {dirname, join, resolve} from 'node:path';
import {fileURLToPath, pathToFileURL} from 'node:url';

const repository = resolve(dirname(fileURLToPath(import.meta.url)), '..');
export const modelCommit = '65727574dfcd264acbb0c3e07860e4e9e9b22185';
export const canonicalSource = join(repository, 'third_party', 'tessdata_fast', '4.1.0');
// Immutable upstream blobs verified before vendoring. Local attribution is also pinned.
export const inventory = Object.freeze({
  'eng.traineddata': Object.freeze({size:4113088, sha256:'7d4322bd2a7749724879683fc3912cb542f19906c83bcc1a52132556427170b2', blob:'bbef4675053b5b468cdb477053e28b1c698ba08e'}),
  'vie.traineddata': Object.freeze({size:531275, sha256:'79df64caf7bcfb2a27df5042ecb6121e196eada34da774956995747636d5bfa1', blob:'e54a5912fb634c581c4a45ae9f37cbc021ec7140'}),
  'LICENSE': Object.freeze({size:11358, sha256:'cfc7749b96f63bd31c3c42b5c471bf756814053e847c10f3eb003417bc523d30', blob:'d645695673349e3947e8e5ae42332d0ac3164cd7'}),
  'README.md': Object.freeze({size:3955, sha256:'5196105c05ef1eb4b690878ab01629f8638e4eb96202787cde345ec5bb1031a5', blob:'29e452d0b21966d74fbc8a0dd1753ef46a680c26'}),
  'PROVENANCE.txt': Object.freeze({size:1187, sha256:'85d6b04d1686dd3f4f9c7af9f5527c24402fa4daec2e53ebbde128dc008ba47a'})
});
const common = ['usr','share','tlinkauto','tesseract','tessdata'];
const layout = Object.freeze({
  'root-stage': common, rootfull: common, roothide: common,
  rootless: ['var','jb',...common],
  'troll-app': ['tesseract','tessdata'],
  trollstore: ['Payload','StreamControl.app','tesseract','tessdata']
});
export const targets=Object.freeze(Object.keys(layout));
export const stageTargets=Object.freeze(['root-stage','troll-app']);
const names = Object.freeze(Object.keys(inventory).sort());
const digest = (algorithm,bytes) => createHash(algorithm).update(bytes).digest('hex');
const isDir = (stat,path) => assert.ok(stat.isDirectory() && !stat.isSymbolicLink(),'Unsafe model directory: '+path);
const isFile = (stat,path,expected) => assert.ok(stat.isFile() && !stat.isSymbolicLink() && stat.nlink===1 &&
  stat.size===expected.size,'Unsafe model file or wrong size: '+path);
async function maybeStat(path){
  try { return await lstat(path); } catch(error){ if(error.code==='ENOENT')return null;throw error; }
}
const same = (a,b) => a.dev===b.dev && a.ino===b.ino && a.size===b.size &&
  a.nlink===b.nlink && a.mtimeMs===b.mtimeMs && a.ctimeMs===b.ctimeMs;
async function trustedRoot(root){
  const path=resolve(root);isDir(await lstat(path),path);return realpath(path);
}
// The caller supplies a trusted build/extraction directory. Reject observed links
// along the path; this is not a descriptor-pinned sandbox against hostile writes.
async function walk(root,components,create){
  let current=await trustedRoot(root);
  for(const name of components){
    current=join(current,name);
    if(create && !(await maybeStat(current))) await mkdir(current);
    isDir(await lstat(current),current);
  }
  return current;
}
async function readPinned(path,expected){
  const named=await lstat(path);isFile(named,path,expected);
  const handle=await open(path,constants.O_RDONLY|(constants.O_NOFOLLOW||0)|(constants.O_NONBLOCK||0));
  try{
    const before=await handle.stat();isFile(before,path,expected);assert.ok(same(named,before),'Model replaced before read: '+path);
    const bytes=Buffer.alloc(expected.size);
    for(let offset=0;offset<bytes.length;){
      const result=await handle.read(bytes,offset,bytes.length-offset,offset);
      assert.ok(result.bytesRead>0,'Short model read: '+path);offset+=result.bytesRead;
    }
    const after=await handle.stat(), renamed=await lstat(path);
    isFile(after,path,expected);isFile(renamed,path,expected);
    assert.ok(same(before,after)&&same(after,renamed),'Model changed during read: '+path);
    assert.equal(digest('sha256',bytes),expected.sha256,'Model SHA-256 mismatch: '+path);
    if(expected.blob)assert.equal(digest('sha1',Buffer.concat([Buffer.from('blob '+bytes.length+'\0'),bytes])),expected.blob,
      'Model Git blob mismatch: '+path);
    return bytes;
  }finally{await handle.close();}
}
export async function verifyDirectory(directory){
  const before=await lstat(directory);isDir(before,directory);
  assert.deepEqual((await readdir(directory)).sort(),names,'Model allowlist mismatch: '+directory);
  const data=new Map();
  for(const name of names)data.set(name,await readPinned(join(directory,name),inventory[name]));
  const after=await lstat(directory);isDir(after,directory);
  assert.ok(same(before,after),'Model directory changed during read: '+directory);
  assert.deepEqual((await readdir(directory)).sort(),names,'Model allowlist changed: '+directory);
  return data;
}
export async function verifyCanonical(){
  const path=await walk(repository,['third_party','tessdata_fast','4.1.0'],false);
  return verifyDirectory(path);
}
export async function verifyTessdata(root,target){
  assert.ok(targets.includes(target),'Unknown model package target: '+target);
  const path=await walk(root,layout[target],false);
  return verifyDirectory(path);
}
export async function stageTessdata(root,target){
  assert.ok(stageTargets.includes(target),'Invalid model staging target: '+target);
  const source=await verifyCanonical(),components=layout[target];
  const parent=await walk(root,components.slice(0,-1),true);
  const destination=join(parent,components.at(-1));
  // Idempotent exact staging only. Do not silently heal partial/tampered trees.
  if(await maybeStat(destination))return verifyTessdata(root,target);
  await mkdir(destination);
  for(const name of names){
    const path=join(destination,name);
    const handle=await open(path,constants.O_WRONLY|constants.O_CREAT|constants.O_EXCL|(constants.O_NOFOLLOW||0),0o644);
    try{await handle.writeFile(source.get(name));}finally{await handle.close();}
  }
  return verifyTessdata(root,target);
}
if(process.argv[1] && import.meta.url===pathToFileURL(resolve(process.argv[1])).href){
  const [mode,target,rootFlag,packageRoot,...extra]=process.argv.slice(2);
  assert.ok(['--stage','--verify'].includes(mode)&&targets.includes(target)&&rootFlag==='--root'&&packageRoot&&!extra.length,
    'Usage: stage-tesseract-model-package.mjs --stage root-stage|troll-app --root BUILD_ROOT or --verify TARGET --root PACKAGE_ROOT');
  const result=await (mode==='--stage'?stageTessdata:verifyTessdata)(packageRoot,target);
  console.log('Tesseract 4.1.0 '+mode.slice(2)+' '+target+': '+result.size+' exact files from '+modelCommit+' (package bytes only; engine/device unqualified).');
}
