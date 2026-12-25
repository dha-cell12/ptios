import {restoreScreenGeometry,screenGeometrySpecs} from './lib/screen-geometry-baseline.mjs';
import assert from 'node:assert/strict';
import {readFile,mkdtemp,rm} from 'node:fs/promises';
import {basename,dirname,join,resolve} from 'node:path';
import {tmpdir} from 'node:os';
import {fileURLToPath} from 'node:url';
import {spawnSync} from 'node:child_process';
const root=resolve(dirname(fileURLToPath(import.meta.url)),'..');
const read=async path=>(await readFile(join(root,path),'utf8')).replaceAll('\r\n','\n');
const tempRoot=resolve(tmpdir()),temp=await mkdtemp(join(tempRoot,'tlink-geometry-'));
function run(command,args){const r=spawnSync(command,args,{cwd:root,encoding:'utf8',timeout:120000});if(r.stdout)process.stdout.write(r.stdout);if(r.stderr)process.stderr.write(r.stderr);if(r.error)throw r.error;assert.equal(r.status,0,`${command} signal=${r.signal}`);}
try{
 // Apple MacTypes declares global Size/Rect/Point; a using-directive cannot
 // disambiguate these names in Objective-C++ adapters or Foundation fixtures.
 for(const path of ['shared/TLinkScreenGeometryNative.h','test/screen-geometry-runtime-test.mm'])
  assert.doesNotMatch(await read(path),/(?<![\w:])(?:Size|Rect|Point)\b/,`${path}: qualify geometry types to avoid Apple SDK collisions`);
 // The fixture must service the original process main thread, not a detached
 // main dispatch queue. Preserve both the provider's main-thread/budget oracle
 // and the real off-main caller, and join only after the run-loop pump finishes.
 const fixture=await read('test/screen-geometry-runtime-test.mm');
 assert.doesNotMatch(fixture,/\bdispatch_main\s*\(/,'G1 fixture must retain the actual main thread');
 assert.match(fixture,/\+ \(instancetype\)mainScreen\{\s*assert\(\[NSThread isMainThread\]\);assert\(TLinkCurrentNativeBudget\(\)==expectedBudget\)/);
 assert.match(fixture,/std::thread worker\([\s\S]*assert\(!\[NSThread isMainThread\]\)/);
 assert.match(fixture,/while\(!finished\.load\(std::memory_order_acquire\)&&TLinkNativeNowNs\(\)<deadline\)\{[\s\S]*CFRunLoopRunInMode\(kCFRunLoopDefaultMode,/);
 assert.match(fixture,/assert\(finished\.load\(std::memory_order_acquire\)\);worker\.join\(\)/);
 const sampler=await read('shared/TLinkScreenGeometryNative.h');
 assert.match(sampler,/if\(supported&&!TLinkNativeStopped\(\)\)\{\s*if\(\[NSThread isMainThread\]\)read\(\);else TLinkNativeDispatchSync\(dispatch_get_main_queue\(\),read\)/);
 const windows=process.platform==='win32',compiler=process.env.CXX||(windows?'cl':'clang++'),msvc=/^(cl|cl\.exe)$/i.test(basename(compiler));
 const binary=join(temp,windows?'core.exe':'core'),file=join(root,'test/screen-geometry-safety-test.cpp');
 run(compiler,msvc?['/nologo','/std:c++14','/W4','/WX','/EHsc',file,`/Fe${binary}`,`/Fo${join(temp,'core.obj')}`]:['-std=c++14','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-fno-omit-frame-pointer','-pthread',file,'-o',binary]);run(binary,[]);
 run(process.execPath,['test/testhost-screen-geometry-test.mjs']);
 for(const path of Object.keys(screenGeometrySpecs.files)){
  const current=await read(path),before=restoreScreenGeometry(current,path);assert.notEqual(before,current);
  assert.equal(restoreScreenGeometry(before,path),before);
  assert.throws(()=>restoreScreenGeometry(current+'\n// unrelated edit\n',path),/complete .*G1 screen geometry/);
 }
 const rootCapture=await read('pccontrol/Image.xm'),troll=await read('stream-app/streamd/POCSocketServer.mm');
 for(const source of [rootCapture,troll]){
  assert.match(source,/geometryBefore=TLinkGeometryObserve\(\)/);assert.match(source,/geometryAfter=TLinkGeometryObserve\(\)/);
  assert.match(source,/TLinkScreenGeometry::captured\(geometryBefore,geometryAfter/);
 }
 assert.match(rootCapture,/frame\.scale = \[Screen getScale\]/);assert.match(troll,/frame\.scale = \[UIScreen mainScreen\]\.scale/);
 assert.match(troll,/TLinkGeometryTask\(taskType,body\)\)return TLinkScriptRunOwnedFrameTask\(session/);
 assert.match(await read('stream-app/streamd/TLinkFrameStore.inc'),/if\(TLinkGeometryTask\(task,body\)\)result=TLinkScriptRunTask\(task,body\)/);
 const task=await read('pccontrol/Task.xm');assert.ok(task.indexOf('TLinkRootfullLicenseTaskAllowed(taskType')<task.indexOf('TLinkRootScreenGeometry(geometryBody,context,&err)'));
 assert.doesNotMatch((await read('pccontrol/TLinkautoJSRuntime.mm')).split('static NSSet<NSString *> *TLinkautoJSHelperRPCAllowlist')[1].split('return methods;')[0],/TLinkJSNativeMethodScreenGeometry/);
 if(process.platform==='darwin'){
  const runtime=join(temp,'native');run(compiler,['-std=c++14','-Wall','-Wextra','-Werror','-Wno-unused-function','-UNDEBUG','-fobjc-arc','-fobjc-arc-exceptions','-fsanitize=address,undefined','-fno-sanitize-recover=all','-fno-omit-frame-pointer','-framework','Foundation','-framework','CoreFoundation','-framework','CoreGraphics',join(root,'test/screen-geometry-runtime-test.mm'),'-o',runtime]);run(runtime,[]);
  run(process.execPath,['scripts/check-image-storage-safety.mjs']);run(process.execPath,['scripts/check-trollstore-frame-safety.mjs']);
 }else console.log('G1 Foundation sampler/codec and production frame adapters NOT RUN on this host; wired to Apple CI. UIKit/device mapping remains Q3 outstanding.');
}finally{assert.equal(dirname(temp),tempRoot);assert.ok(basename(temp).startsWith('tlink-geometry-'));await rm(temp,{recursive:true,force:true,maxRetries:5,retryDelay:100});}
