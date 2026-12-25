import assert from 'node:assert/strict';
import {readFile,mkdtemp,rm} from 'node:fs/promises';
import {basename,dirname,join,resolve} from 'node:path';
import {tmpdir} from 'node:os';
import {fileURLToPath} from 'node:url';
import {spawnSync} from 'node:child_process';
import {restoreScreenDescribe,screenDescribeSpecs} from './lib/screen-describe-baseline.mjs';
const root=resolve(dirname(fileURLToPath(import.meta.url)),'..'),read=async path=>(await readFile(join(root,path),'utf8')).replaceAll('\r\n','\n');
const temporaryRoot=resolve(tmpdir()),temporary=await mkdtemp(join(temporaryRoot,'tlink-describe-'));
function run(command,args){const r=spawnSync(command,args,{cwd:root,encoding:'utf8',timeout:240000});if(r.stdout)process.stdout.write(r.stdout);if(r.stderr)process.stderr.write(r.stderr);if(r.error)throw r.error;assert.equal(r.status,0,`${command} signal=${r.signal}`);}
try{
 const windows=process.platform==='win32',compiler=process.env.CXX||(windows?'cl':'clang++'),msvc=/^(cl|cl\.exe)$/i.test(basename(compiler));
 const file=join(root,'test/screen-describe-safety-test.cpp'),binary=join(temporary,windows?'core.exe':'core');
 run(compiler,msvc?['/nologo','/std:c++14','/W4','/WX','/EHsc',file,`/Fe${binary}`,`/Fo${join(temporary,'core.obj')}`]:['-std=c++14','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-fno-omit-frame-pointer','-pthread',file,'-o',binary]);run(binary,[]);
 run(process.execPath,['test/testhost-screen-describe-test.mjs']);
 for(const path of Object.keys(screenDescribeSpecs.files)){const current=await read(path),before=restoreScreenDescribe(current,path);assert.notEqual(before,current);assert.equal(restoreScreenDescribe(before,path),before);assert.throws(()=>restoreScreenDescribe(current+'\n// unrelated edit\n',path),/complete .*D1 adapter/);}
 const rootAdapter=await read('pccontrol/jsruntime/TLinkScreenDescribeRoot.inc'),trollAdapter=await read('stream-app/streamd/TLinkScreenDescribeTroll.inc');
 assert.match(rootAdapter,/TLinkExecuteNativeFrameCapture/);assert.match(rootAdapter,/TLinkExecuteNativeFrameOCR/);assert.match(rootAdapter,/request.frameId=identifier/);
 assert.match(trollAdapter,/TLinkScriptTaskResult\(session,91,body\)/);assert.match(trollAdapter,/observationOwner.stopped/);
 for(const source of [rootAdapter,trollAdapter])assert.doesNotMatch(source,/TLinkCaptureScreenImage|CARenderServer|UIPasteboard|posix_spawn/);
 const native=await read('shared/TLinkScreenDescribeNative.h');assert.match(native,/TLinkAXBoundedJSONDataWithStop/);assert.match(native,/lease.transfer/);assert.match(native,/@"atomic":@NO/);
 const runtime=await read('pccontrol/TLinkautoJSRuntime.mm');assert.doesNotMatch(runtime.split('static NSSet<NSString *> *TLinkautoJSHelperRPCAllowlist')[1].split('return methods;')[0],/TLinkJSNativeMethodDescribeScreen/);
 if(process.platform==='darwin'){
  const executable=join(temporary,'native');run(compiler,['-std=c++14','-Wall','-Wextra','-Werror','-Wno-unused-function','-fobjc-arc','-fobjc-arc-exceptions','-fsanitize=address,undefined','-fno-omit-frame-pointer','-framework','Foundation','-framework','CoreGraphics',join(root,'test/screen-describe-runtime-test.mm'),join(root,'shared/TLinkAXJSONOutput.mm'),'-o',executable]);run(executable,[]);
  run(process.execPath,['scripts/check-image-storage-safety.mjs']);run(process.execPath,['scripts/check-trollstore-frame-safety.mjs']);
 }else console.log('D1 actual Foundation orchestration, production Root/TrollStore adapters and Apple packaging NOT RUN on Windows; Q3 device outstanding.');
}finally{assert.equal(dirname(temporary),temporaryRoot);assert.ok(basename(temporary).startsWith('tlink-describe-'));await rm(temporary,{recursive:true,force:true,maxRetries:5,retryDelay:100});}
