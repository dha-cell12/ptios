import assert from 'node:assert/strict';
import {readFile,writeFile,mkdtemp,rm} from 'node:fs/promises';
import {basename,dirname,join,resolve} from 'node:path';
import {tmpdir} from 'node:os';
import {fileURLToPath} from 'node:url';
import {spawnSync} from 'node:child_process';
import {assertMainRunLoopFixture,assertNoDetachedAppleFixtures} from './lib/apple-fixture-main-run-loop.mjs';
import {restoreDeviceSettings,deviceSettingsSpecs} from './lib/device-settings-baseline.mjs';
const root=resolve(dirname(fileURLToPath(import.meta.url)),'..'),read=async p=>(await readFile(join(root,p),'utf8')).replaceAll('\r\n','\n');
const tempRoot=resolve(tmpdir()),temp=await mkdtemp(join(tempRoot,'tlink-settings-'));
function run(command,args){const r=spawnSync(command,args,{cwd:root,encoding:'utf8',timeout:240000});if(r.stdout)process.stdout.write(r.stdout);if(r.stderr)process.stderr.write(r.stderr);if(r.error)throw r.error;assert.equal(r.status,0,`${command} signal=${r.signal}`);}
try{
 const fixture=await assertMainRunLoopFixture(root,'test/device-settings-runtime-test.mm','worker');
 assert.match(fixture,/assert\(\[NSThread isMainThread\]&&TLinkCurrentNativeBudget\(\)\)/);
 assert.match(fixture,/if\(expectedSamplingBudget\)assert\(TLinkCurrentNativeBudget\(\)==expectedSamplingBudget\)/);
 assert.match(fixture,/TLinkSettingsRead\(context\)/);
 assert.match(fixture,/assert\(TLinkCurrentNativeBudget\(\)==child\)/);
 const checked=await assertNoDetachedAppleFixtures(root);
 console.log(`Apple fixture lifecycle source audit passed: ${checked} active sources; no detached main queue entrypoint.`);
 const windows=process.platform==='win32',compiler=process.env.CXX||(windows?'cl':'clang++'),msvc=/^(cl|cl\.exe)$/i.test(basename(compiler));
 const binary=join(temp,windows?'core.exe':'core'),file=join(root,'test/device-settings-safety-test.cpp');
 run(compiler,msvc?['/nologo','/std:c++14','/W4','/WX','/EHsc',file,`/Fe${binary}`,`/Fo${join(temp,'core.obj')}`]:['-std=c++14','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-fno-omit-frame-pointer','-pthread',file,'-o',binary]);run(binary,[]);
 run(process.execPath,['test/testhost-device-settings-test.mjs']);
 for(const path of Object.keys(deviceSettingsSpecs.files)){
  const current=await read(path),before=restoreDeviceSettings(current,path);assert.notEqual(before,current);assert.equal(restoreDeviceSettings(before,path),before);
  assert.throws(()=>restoreDeviceSettings(current+'\n// unrelated mutation\n',path),/complete .*S2a settings/);
 }
 const native=await read('shared/TLinkDeviceSettingsNative.h');
 assert.doesNotMatch(native,/setBrightness|setVolume|setActive|setCategory|setLowPower|setOrientation|AVAudioSession|SBOrientation|NSTimeZone|NSLog\(|posix_spawn|system\(/);
 assert.match(native,/@"writeSupported":@NO/);assert.match(native,/TLinkNativeDispatchSync\(dispatch_get_main_queue/);
 const task=await read('pccontrol/Task.xm'),start=task.indexOf('            const bool settingsCommand='),end=task.indexOf('            const bool statusCommand=',start);
 assert.ok(start>task.indexOf('TLinkRootfullLicenseTaskAllowed(taskType')&&end>start);
 await writeFile(join(temp,'RootSettingsUnderTest.inc'),task.slice(start,end));
 const runtime=await read('pccontrol/TLinkautoJSRuntime.mm');
 assert.doesNotMatch(runtime.split('static NSSet<NSString *> *TLinkautoJSHelperRPCAllowlist')[1].split('return methods;')[0],/TLinkJSNativeMethodSettings/);
 assert.match(await read('pccontrol/jsruntime/TLinkInProcessNativeBridge.mm'),/TLinkSettingsDecode\(\[self executeRawPayload:@"25settings_read_v1" context:context\]\)/);
 const troll=await read('stream-app/streamd/POCSocketServer.mm');
 assert.match(troll,/if\(TLinkDeviceSettingsTask\(taskType,body\)\)return TLinkScriptRunOwnedFrameTask\(session,taskType,body\)/);
 if(process.platform==='darwin'){
  const executable=join(temp,'native');run(compiler,['-std=c++14','-Wall','-Wextra','-Werror','-Wno-unused-function','-UNDEBUG','-fobjc-arc','-fobjc-arc-exceptions','-fsanitize=address,undefined','-fno-sanitize-recover=all','-fno-omit-frame-pointer','-framework','Foundation','-framework','CoreFoundation','-I',temp,join(root,'test/device-settings-runtime-test.mm'),join(root,'shared/TLinkAXJSONOutput.mm'),'-o',executable]);run(executable,[]);
  run(process.execPath,['scripts/check-trollstore-frame-safety.mjs']);
 }else console.log('S2a actual Foundation getter/Root/TrollStore settings fixtures NOT RUN on this host; Apple build and device qualification outstanding.');
}finally{assert.equal(dirname(temp),tempRoot);assert.ok(basename(temp).startsWith('tlink-settings-'));await rm(temp,{recursive:true,force:true,maxRetries:5,retryDelay:100});}
