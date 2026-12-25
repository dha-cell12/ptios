import assert from 'node:assert/strict';
import {readFile,writeFile,mkdtemp,rm} from 'node:fs/promises';
import {restoreClipboardBindings,clipboardBindingsSpecs} from './lib/clipboard-bindings-baseline.mjs';
import {basename,dirname,join,resolve} from 'node:path';
import {tmpdir} from 'node:os';
import {fileURLToPath} from 'node:url';
import {spawnSync} from 'node:child_process';
const root=resolve(dirname(fileURLToPath(import.meta.url)),'..'),read=async p=>(await readFile(join(root,p),'utf8')).replaceAll('\r\n','\n');
const flags=process.argv.slice(2);
assert.ok(flags.length<=1&&flags.every(flag=>flag==='--require-apple'),'Usage: node scripts/check-clipboard-metadata-safety.mjs [--require-apple]');
const requireApple=flags.includes('--require-apple');
if(requireApple&&process.platform!=='darwin'){
 console.error('C1 Apple Q1 NOT RUN: --require-apple requires a macOS runner with Foundation and JavaScriptCore; refusing a portable-only PASS.');
 process.exit(1);
}
const tempRoot=resolve(tmpdir()),temp=await mkdtemp(join(tempRoot,'tlink-clipboard-meta-'));
function run(command,args){const r=spawnSync(command,args,{cwd:root,encoding:'utf8',timeout:240000});if(r.stdout)process.stdout.write(r.stdout);if(r.stderr)process.stderr.write(r.stderr);if(r.error)throw r.error;assert.equal(r.status,0,`${command} signal=${r.signal}`);return r.stdout||'';}
try{
 const windows=process.platform==='win32',compiler=process.env.CXX||(windows?'cl':'clang++'),msvc=/^(cl|cl\.exe)$/i.test(basename(compiler));
 const file=join(root,'test/clipboard-metadata-safety-test.cpp'),binary=join(temp,windows?'core.exe':'core');
 run(compiler,msvc?['/nologo','/std:c++14','/W4','/WX','/EHsc',file,`/Fe${binary}`,`/Fo${join(temp,'core.obj')}`]:['-std=c++14','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-fno-omit-frame-pointer','-pthread',file,'-o',binary]);run(binary,[]);
 const native=await read('shared/TLinkClipboardMetadataNative.h');
 assert.doesNotMatch(native,/\[board (?:string|image|items|dataFor|valueFor)|\.images?\b|setString|setItems|setData|setValue|UIImage|CGImage|dataUsingEncoding|NSLog\(|posix_spawn|socket\(|CFMessagePort|dlopen|NSUserDefaults/);
 assert.deepEqual([...new Set([...native.matchAll(/\[board (\w+)/g)].map(match=>match[1]))].sort(),['changeCount','numberOfItems','pasteboardTypes']);
 assert.doesNotMatch(native,/\bboard\./);
 assert.match(native,/if\(!policy\)raw.availability=TLinkClipboardMetadata::State::Unsupported/);
 assert.ok(native.indexOf('Admission admission')<native.indexOf('TLinkNativeDispatchSync(dispatch_get_main_queue()'));
 assert.match(native,/json.length>4096/);assert.match(native,/@"contentIncluded":@NO,@"rawTypeIdentifiersIncluded":@NO/);
 assert.match(native,/@"typeScope":@"first_item"/);assert.match(native,/@"reason":@"image_content_not_read"/);
 assert.ok(native.indexOf('if(!allowed())return raw;')<native.indexOf('board=acquire(context)'));
 for(const path of Object.keys(clipboardBindingsSpecs.files)){
  const current=await read(path),before=restoreClipboardBindings(current,path);assert.notEqual(current,before);assert.equal(restoreClipboardBindings(before,path),before);
  assert.throws(()=>restoreClipboardBindings(current+'\n// unrelated mutation\n',path),/complete C1b clipboard bindings/);
 }
 for(const file of ['pccontrol/UIKeyboard.xm','pccontrol/Task.xm','stream-app/clipboardd/main.mm','tlinkauto-jsd/TLinkJSHelperServer.mm','pccontrol/Makefile','stream-app/streamd/Makefile'])
  assert.doesNotMatch(await read(file),/TLinkRunClipboardMetadata|TLinkClipboardMetadataNative.h|clipboardInfoV1|clipboard_info_v1/);
 const binding=await read('shared/TLinkClipboardMetadataBindings.h');
 assert.match(binding,/TLinkRunClipboardMetadata\(stop\)/);assert.doesNotMatch(binding,/Access::Allowed|DefaultBoard\(|TLinkReadClipboardMetadata|generalPasteboard|TLinkRun.*ClipboardDaemon/);
 assert.ok(binding.indexOf('BindingAdmission admission')<binding.indexOf('const bool allowed=authorize()'));
 assert.match(binding,/@"metadataReadSupported":@NO/);assert.match(binding,/@"remoteSupported":@NO/);
 const rootAdapter=await read('pccontrol/jsruntime/TLinkClipboardMetadataRoot.inc'),trollAdapter=await read('stream-app/streamd/TLinkClipboardMetadataTroll.inc');
 for(const adapter of [rootAdapter,trollAdapter]){assert.match(adapter,/TLinkInvokeClipboardInfo\(/);assert.doesNotMatch(adapter,/Access::Allowed|TLinkRunClipboardMetadata|generalPasteboard|TLinkReadClipboardMetadata|TLinkRun.*ClipboardDaemon/);}
 assert.match(rootAdapter,/TLinkRootfullLicenseTaskAllowed\(24/);assert.match(trollAdapter,/TLinkLicenseFeatureAllowed\(@"automation"/);
 assert.match(trollAdapter,/owner.run!=boundRun\|\|owner.generation!=boundGeneration/);assert.match(trollAdapter,/session.sessionId isEqual:boundSession/);
 const runtime=await read('pccontrol/TLinkautoJSRuntime.mm'),bridge=await read('pccontrol/jsruntime/TLinkInProcessNativeBridge.mm'),troll=await read('stream-app/streamd/POCSocketServer.mm');
 assert.doesNotMatch(runtime.split('static NSSet<NSString *> *TLinkautoJSHelperRPCAllowlist')[1].split('return methods;')[0],/TLinkJSNativeMethodClipboardInfo|clipboardInfoV1/);
 assert.match(await read('pccontrol/jsruntime/TLinkJSRuntimeCore.mm'),/deviceBridge.appQueryRunId = _runId/);
 const section=(text,a,b)=>{const start=text.indexOf(a),end=text.indexOf(b,start+a.length);assert.ok(start>=0&&end>start,a);return text.slice(start,end);};
 await writeFile(join(temp,'ClipboardRootDispatchUnderTest.inc'),section(bridge,'    if([method isEqual:TLinkJSNativeMethodClipboardInfo])','    if([method isEqual:TLinkJSNativeMethodAppQuery])'));
 await writeFile(join(temp,'ClipboardRootJSUnderTest.inc'),section(runtime,'// BEGIN C1b local clipboard-info method.','// END C1b local clipboard-info method.'));
 await writeFile(join(temp,'ClipboardTrollJSUnderTest.inc'),section(troll,'    // BEGIN C1b local clipboard-info binding.','    // END C1b local clipboard-info binding.'));
 await writeFile(join(temp,'ClipboardOwnerUnderTest.inc'),section(await read('stream-app/streamd/TLinkFrameStore.inc'),'struct TLinkFrameRequestOwner {','struct TLinkFrameReadScope;'));
 run(process.execPath,['test/testhost-clipboard-info-test.mjs']);
 if(process.platform==='darwin'){
  const appleFlags=['-std=c++14','-Wall','-Wextra','-Werror','-Wno-unused-function','-UNDEBUG','-fobjc-arc','-fobjc-arc-exceptions','-fsanitize=address,undefined','-fno-sanitize-recover=all','-fno-omit-frame-pointer','-framework','Foundation'];
  const executable=join(temp,'native');run(compiler,[...appleFlags,'-framework','CoreFoundation',join(root,'test/clipboard-metadata-runtime-test.mm'),'-o',executable]);
  assert.match(run(executable,[]),/^C1a Foundation passed:/m,'C1a Foundation fixture did not report completion');
  const bindings=join(temp,'bindings');run(compiler,[...appleFlags,'-framework','JavaScriptCore','-I',temp,join(root,'test/clipboard-metadata-bindings-runtime-test.mm'),join(root,'pccontrol/TLinkTaskContext.mm'),join(root,'pccontrol/jsruntime/TLinkJSNativeRequest.mm'),join(root,'pccontrol/jsruntime/TLinkJSNativeResponse.mm'),'-o',bindings]);
  assert.match(run(bindings,[]),/^C1b Foundation\/JSCore passed:/m,'C1b binding fixture did not report completion');
  console.log('C1 Apple Q1 PASS: both macOS Foundation/JSCore executables completed with sanitizers; Q2 iOS builds and Q3 device qualification NOT RUN.');
 }else {
  const strict=spawnSync(process.execPath,[fileURLToPath(import.meta.url),'--require-apple'],{cwd:root,encoding:'utf8',timeout:10000});
  if(strict.error)throw strict.error;assert.equal(strict.status,1);assert.match(strict.stderr,/C1 Apple Q1 NOT RUN/);assert.doesNotMatch(strict.stdout,/C1 Apple Q1 PASS/);
  console.log('C1 Foundation/JSCore/Root/Troll fixtures NOT RUN on this host. Strict Apple Q1 command rejected the non-macOS host. Local clipboardInfo API implemented with unsupported read access; no pasteboard probe/content/daemon fallback. Apple/device/privacy qualification outstanding.');
 }
}finally{assert.equal(dirname(temp),tempRoot);assert.ok(basename(temp).startsWith('tlink-clipboard-meta-'));await rm(temp,{recursive:true,force:true,maxRetries:5,retryDelay:100});}
