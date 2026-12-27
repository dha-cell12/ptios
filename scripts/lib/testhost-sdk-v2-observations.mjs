import assert from 'node:assert/strict';
import {constants} from 'node:fs';
import {lstat, mkdir, open, realpath, readdir, writeFile} from 'node:fs/promises';
import {basename, dirname, join, resolve} from 'node:path';
import {createHash} from 'node:crypto';
import {createRequire} from 'node:module';
import {root} from './js-sdk-v2-contract.mjs';

export const sourceRoot=join(root,'Qualification-JavaScript-v2');
export const cases=Object.freeze(['DeviceSettings','SystemStatus','AppQueries','ScreenGeometry','DescribeScreen','DescribeScreenOCR']);
export const contract=createRequire(import.meta.url)(join(sourceRoot,'common','observation.js'));
const maxSource=65536,decoder=new TextDecoder('utf-8',{fatal:true,ignoreBOM:true});
const sha=bytes=>createHash('sha256').update(bytes).digest('hex');
const same=(a,b)=>a.dev===b.dev&&a.ino===b.ino&&a.size===b.size&&a.nlink===b.nlink&&a.mtimeMs===b.mtimeMs&&a.ctimeMs===b.ctimeMs;

export async function readBounded(path,limit){
  const before=await lstat(path);
  assert.ok(before.isFile()&&!before.isSymbolicLink()&&before.nlink===1&&before.size>0&&before.size<=limit,'Unsafe or oversized file');
  const fd=await open(path,constants.O_RDONLY|(constants.O_NOFOLLOW||0)|(constants.O_NONBLOCK||0));
  try{
    assert.ok(same(before,await fd.stat()),'File changed');
    const data=Buffer.alloc(before.size);let offset=0;
    while(offset<data.length){const r=await fd.read(data,offset,data.length-offset,offset);assert.ok(r.bytesRead>0,'Short file');offset+=r.bytesRead;}
    assert.ok(same(before,await fd.stat())&&same(before,await lstat(path)),'File changed');
    return data;
  }finally{await fd.close();}
}
export function strictJSON(bytes){
  const text=decoder.decode(bytes);assert.ok(!text.startsWith('\uFEFF'),'BOM not allowed');
  let at=0;
  const whitespace=()=>{while(at<text.length&&/[ \t\r\n]/.test(text[at]))++at;};
  function str(){
    const start=at++;assert.equal(text[start],'"');
    while(at<text.length){const c=text[at++];if(c==='\\'){++at;continue;}if(c==='"')return JSON.parse(text.slice(start,at));}
    throw Error('Unterminated JSON string');
  }
  function take(c){whitespace();assert.equal(text[at++],c,'Malformed JSON');}
  function scan(depth){
    assert.ok(depth<=32,'JSON depth exceeds report limit');whitespace();
    if(text[at]==='{'){
      ++at;whitespace();const keys=new Set();
      if(text[at]==='}'){++at;return;}
      for(;;){whitespace();const key=str();assert.ok(!keys.has(key),'Duplicate decoded JSON key');keys.add(key);
        take(':');scan(depth+1);whitespace();if(text[at]==='}'){++at;return;}take(',');}
    }
    if(text[at]==='['){
      ++at;whitespace();if(text[at]===']'){++at;return;}
      for(;;){scan(depth+1);whitespace();if(text[at]===']'){++at;return;}take(',');}
    }
    if(text[at]==='"'){str();return;}
    const start=at;while(at<text.length&&!/[ \t\r\n,}\]]/.test(text[at]))++at;
    assert.ok(at>start,'Malformed JSON primitive');
  }
  scan(0);whitespace();assert.equal(at,text.length,'Trailing JSON');
  return JSON.parse(text);
}
function expectedManifest(name){
  return {name:'TestHost SDK v2 '+name+' observation',runtime:'javascriptcore',apiVersion:2,entry:'main.js',
    coordinateSpace:'native-pixels',execution:'native',profile:'rich',
    requiredCapabilities:['runtime.info',contract.configuration(name).capability,...(contract.configuration(name).additionalCapabilities||[]),'storage.exists','storage.writeJSON'],optionalCapabilities:[]};
}
export async function sourceFiles(){
  const common=await readBounded(join(sourceRoot,'common','observation.js'),maxSource),
    readme=await readBounded(join(sourceRoot,'common','storage-README.txt'),maxSource);
  decoder.decode(common);decoder.decode(readme);
  const files=new Map();
  for(const name of cases){
    const manifest=await readBounded(join(sourceRoot,name,'manifest.json'),maxSource),
      main=await readBounded(join(sourceRoot,name,'main.js'),maxSource);
    assert.deepEqual(strictJSON(manifest),expectedManifest(name),'Unexpected lab manifest');
    assert.equal(decoder.decode(main),"module.exports = require('./lib/observation').run(device, console, '"+name+"');\n",'Unexpected lab entry');
    for(const [relative,data] of [['manifest.json',manifest],['main.js',main],['lib/observation.js',common],['storage/qualification/README.txt',readme]])
      files.set(name+'.tl/'+relative,data);
  }
  const entries=[...files].sort(([a],[b])=>a<b?-1:a>b?1:0).map(([path,data])=>({path,bytes:data.length,sha256:sha(data)}));
  return {files,evidence:{bundleCount:cases.length,fileCount:entries.length,sha256:sha(Buffer.from(JSON.stringify(entries),'utf8')),entries}};
}
export async function prepare(requested){
  assert.ok(typeof requested==='string'&&requested.length>0&&!requested.startsWith('-'),'A new explicit local output directory is required');
  const abs=resolve(requested),parent=dirname(abs);
  assert.ok(abs!==parent,'Output must be a new directory');
  const parentInfo=await lstat(parent);
  assert.ok(parentInfo.isDirectory()&&!parentInfo.isSymbolicLink(),'Existing real output parent required');
  const destination=join(await realpath(parent),basename(abs));
  // Preflight all fixed sources before creating anything. A partial error
  // leaves only a new scratch output; no merge, overwrite, cleanup or retry.
  const canonical=await sourceFiles();
  await mkdir(destination,{mode:0o700});
  for(const name of cases){
    const bundle=join(destination,name+'.tl');await mkdir(bundle,{mode:0o700});
    await mkdir(join(bundle,'lib'),{mode:0o700});
    await mkdir(join(bundle,'storage'),{mode:0o700});
    await mkdir(join(bundle,'storage','qualification'),{mode:0o700});
  }
  for(const [relative,data] of canonical.files)
    await writeFile(join(destination,...relative.split('/')),data,{flag:'wx',mode:0o600});
  assert.deepEqual((await readdir(destination)).sort(),cases.map(n=>n+'.tl').sort());
  for(const [relative,data] of canonical.files)
    assert.deepEqual(await readBounded(join(destination,...relative.split('/')),maxSource),data);
  return canonical.evidence;
}
export async function review(path){
  const bytes=await readBounded(resolve(path),contract.MAX_REPORT_BYTES),report=strictJSON(bytes);
  const name=cases.find(n=>report&&report.schema===contract.configuration(n).schema);
  assert.ok(name,'Unknown SDK v2 observation report schema');
  const validated=contract.validateReport(name,report);
  return {structuralValid:true,status:validated.status,case:name,runtime:validated.runtime,
    errors:validated.errors,device_verified:false,qualification_complete:false,runtime_sha_verified:false,
    independent_comparison:'pending',eligible_for_qualification:false,report_sha256:sha(bytes)};
}
