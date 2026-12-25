import assert from 'node:assert/strict';
import {readFile,writeFile,mkdtemp,rm} from 'node:fs/promises';
import {basename,dirname,join,resolve} from 'node:path';
import {tmpdir} from 'node:os';
import {fileURLToPath} from 'node:url';
import {spawnSync} from 'node:child_process';
import {restoreSystemStatus,systemStatusSpecs} from './lib/system-status-baseline.mjs';
const root=resolve(dirname(fileURLToPath(import.meta.url)),'..'),read=async path=>(await readFile(join(root,path),'utf8')).replaceAll('\r\n','\n');
const tempRoot=resolve(tmpdir()),temp=await mkdtemp(join(tempRoot,'tlink-status-'));
function run(command,args){const r=spawnSync(command,args,{cwd:root,encoding:'utf8',timeout:240000});if(r.stdout)process.stdout.write(r.stdout);if(r.stderr)process.stderr.write(r.stderr);if(r.error)throw r.error;assert.equal(r.status,0,`${command} signal=${r.signal}`);}
function section(source,start,end){const a=source.indexOf(start),b=source.indexOf(end,a+start.length);assert.ok(a>=0&&b>a,start);return source.slice(a,b);}
try{
 const windows=process.platform==='win32',compiler=process.env.CXX||(windows?'cl':'clang++'),msvc=/^(cl|cl\.exe)$/i.test(basename(compiler));
 const file=join(root,'test/system-status-safety-test.cpp'),binary=join(temp,windows?'core.exe':'core');
 run(compiler,msvc?['/nologo','/std:c++14','/W4','/WX','/EHsc',file,`/Fe${binary}`,`/Fo${join(temp,'core.obj')}`]:['-std=c++14','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-fno-omit-frame-pointer','-pthread',file,'-o',binary]);run(binary,[]);
 run(process.execPath,['test/testhost-system-status-test.mjs']);
 for(const path of Object.keys(systemStatusSpecs.files)){const current=await read(path),before=restoreSystemStatus(current,path);assert.notEqual(before,current);assert.equal(restoreSystemStatus(before,path),before);assert.throws(()=>restoreSystemStatus(current+'\n// unrelated edit\n',path),/complete .*S1 status/);}
 const native=await read('shared/TLinkSystemStatusNative.h');
 assert.match(native,/statfs\("\/var"/);assert.match(native,/TLinkAXBoundedJSONDataWithStop/);assert.match(native,/json.length>8192/);
 assert.match(native,/TLinkNativeBudget>\(TLinkNativeDeadline\(2\),parent\)/);assert.match(native,/TLinkNativeDispatchSync\(dispatch_get_main_queue/);
 assert.match(native,/@"availableBytes":TLinkStatusField\(State::Unsupported/);assert.match(native,/@"peerProbeSupported":@NO/);
 assert.doesNotMatch(native,/identifierForVendor|\bIDFV\b|serialNumber|hostName|userName|device\.name|mainBundle|posix_spawn|system\(|setBatteryMonitoringEnabled|setLowPower|NSFileManager|contentsOfDirectory/);
 const task=await read('pccontrol/Task.xm');
 const branch=section(task,'            const bool statusCommand=','            // G1 stays behind');
 assert.match(branch,/eventDataLength==9&&memcmp\(eventData,"status_v1",9\)==0/);
 assert.match(branch,/TLinkSystemStatusBody\(TLinkSystemStatus::Runtime::SpringBoard/);
 await writeFile(join(temp,'RootStatusUnderTest.inc'),branch);
 const troll=await read('stream-app/streamd/POCSocketServer.mm'),owner=await read('stream-app/streamd/TLinkFrameStore.inc');
 assert.match(troll,/TLinkSystemStatusDecode\(TLinkScriptTaskResult\(weakSession,25,@"status_v1"\)\)/);
 assert.match(troll,/if\(TLinkSystemStatusTask\(taskType,body\)\)return TLinkScriptRunOwnedFrameTask\(session,taskType,body\)/);
 assert.match(owner,/if\(TLinkSystemStatusTask\(task,body\)\)result=TLinkScriptRunTask\(task,body\)/);
 const runtime=await read('pccontrol/TLinkautoJSRuntime.mm');
 assert.doesNotMatch(runtime.split('static NSSet<NSString *> *TLinkautoJSHelperRPCAllowlist')[1].split('return methods;')[0],/TLinkJSNativeMethodSystemStatus/);
 assert.match(await read('pccontrol/jsruntime/TLinkInProcessNativeBridge.mm'),/TLinkSystemStatusDecode\(\[self executeRawPayload:@"25status_v1" context:context\]\)/);
 if(process.platform==='darwin'){
  const executable=join(temp,'native');run(compiler,['-std=c++14','-Wall','-Wextra','-Werror','-Wno-unused-function','-fobjc-arc','-fobjc-arc-exceptions','-fsanitize=address,undefined','-fno-omit-frame-pointer','-framework','Foundation','-I',temp,join(root,'test/system-status-runtime-test.mm'),join(root,'shared/TLinkAXJSONOutput.mm'),'-o',executable]);run(executable,[]);
  run(process.execPath,['scripts/check-trollstore-frame-safety.mjs']);
 }else console.log('S1 actual Foundation provider/Root status task/TrollStore caller-bound adapter NOT RUN on Windows; Apple build and Q3 device outstanding.');
}finally{assert.equal(dirname(temp),tempRoot);assert.ok(basename(temp).startsWith('tlink-status-'));await rm(temp,{recursive:true,force:true,maxRetries:5,retryDelay:100});}
