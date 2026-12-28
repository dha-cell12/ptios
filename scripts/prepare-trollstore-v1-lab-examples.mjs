import assert from 'node:assert/strict';
import {constants} from 'node:fs';
import {lstat, mkdir, open, realpath, writeFile} from 'node:fs/promises';
import {basename, dirname, join, resolve} from 'node:path';
import {root} from './lib/js-sdk-v2-contract.mjs';

// Explicit OFFLINE qualification fixture staging only. The sources remain in
// test/fixtures/legacy-js-v1 only, and are never production app resources.
// This command does not install, transfer, execute or authorize any script.
const names = [
  '01 Runtime Storage','02 Clipboard Keyboard','03 Color Frame','04 Screenshot Image',
  '05 OCR','06 App Process Shell','07 File Handle','08 License Heartbeat',
  '09 Smart Wait','10 Failure Evidence','11 VPN Configuration','12 UI Tree'
];
const args = process.argv.slice(2);
assert.ok(args.length === 1 && args[0] && !args[0].startsWith('-'),
  'Usage: node scripts/prepare-trollstore-v1-lab-examples.mjs NEW_LOCAL_DIRECTORY');
const requested = resolve(args[0]);
assert.ok(requested !== dirname(requested), 'An unused output directory is required');
const parent = dirname(requested), parentInfo=await lstat(parent);
assert.ok(parentInfo.isDirectory() && !parentInfo.isSymbolicLink(), 'Existing real output parent required');
// Resolve an explicit platform path alias such as macOS /var; do not follow
// a symlink at the new destination or an existing output parent leaf.
const destination=join(await realpath(parent),basename(requested));
const sourceRoot=join(root,'test','fixtures','legacy-js-v1','trollstore');
const sourceInfo=await lstat(sourceRoot);
assert.ok(sourceInfo.isDirectory()&&!sourceInfo.isSymbolicLink(),'Invalid fixture source directory');
const data = new Map();
for(const name of names){
  const path=join(sourceRoot,name+'.js'),info=await lstat(path);
  assert.ok(info.isFile()&&!info.isSymbolicLink()&&info.nlink===1&&info.size>0&&info.size<=256*1024,'Unsafe fixture: '+name);
  const handle=await open(path,constants.O_RDONLY|(constants.O_NOFOLLOW||0)|(constants.O_NONBLOCK||0));
  try{
    const same=(x,y)=>x.dev===y.dev&&x.ino===y.ino&&x.size===y.size&&x.nlink===y.nlink&&x.mtimeMs===y.mtimeMs&&x.ctimeMs===y.ctimeMs;
    assert.ok(same(info,await handle.stat()),'Fixture changed: '+name);
    const bytes=Buffer.alloc(info.size),{bytesRead}=await handle.read(bytes,0,bytes.length,0);
    assert.equal(bytesRead,bytes.length,'Short fixture: '+name);
    assert.ok(same(info,await handle.stat())&&same(info,await lstat(path)),'Fixture changed: '+name);
    new TextDecoder('utf-8',{fatal:true}).decode(bytes);data.set(name,bytes);
  }finally{await handle.close();}
}
const manifest=JSON.stringify({runtime:'javascriptcore',runtimeLocation:'in-process',entry:'main.js',apiVersion:1,coordinateSpace:'native-pixels'},null,2)+'\n';
const plist='<?xml version="1.0" encoding="UTF-8"?>\n<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">\n'+
  '<plist version="1.0"><dict><key>Entry</key><string>main.js</string><key>FrontApp</key><string></string><key>Orientation</key><string>1</string></dict></plist>\n';
// Exclusive create. Never merge/overwrite or remove a previous directory.
// Failure can leave only a partial newly created local output; no success claim.
await mkdir(destination,{mode:0o700});
for(const [name,bytes] of data){
  const bundle=join(destination,name+'.tl'); await mkdir(bundle,{mode:0o700});
  for(const [file,contents] of [['main.js',bytes],['info.plist',plist],['manifest.json',manifest]])
    await writeFile(join(bundle,file),contents,{flag:'wx',mode:0o600});
}
console.log('Prepared '+data.size+' explicit JavaScript v1 lab fixtures in '+basename(destination)+'; no device install or execution.');
