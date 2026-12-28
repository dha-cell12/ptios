import assert from 'node:assert/strict';
import {readFile,writeFile,mkdir,mkdtemp,rm} from 'node:fs/promises';
import {restoreAppQueryBindings,appQueryBindingsSpecs} from './lib/app-query-bindings-baseline.mjs';
import {basename,dirname,join,resolve} from 'node:path';
import {tmpdir} from 'node:os';
import {fileURLToPath} from 'node:url';
import {spawnSync} from 'node:child_process';
const root=resolve(dirname(fileURLToPath(import.meta.url)),'..'),read=async p=>(await readFile(join(root,p),'utf8')).replaceAll('\r\n','\n');
const tempRoot=resolve(tmpdir()),temp=await mkdtemp(join(tempRoot,'tlink-app-query-'));
function run(command,args){const r=spawnSync(command,args,{cwd:root,encoding:'utf8',timeout:240000});if(r.stdout)process.stdout.write(r.stdout);if(r.stderr)process.stderr.write(r.stderr);if(r.error)throw r.error;assert.equal(r.status,0,`${command} signal=${r.signal}`);}
try{
 const windows=process.platform==='win32',compiler=process.env.CXX||(windows?'cl':'clang++'),msvc=/^(cl|cl\.exe)$/i.test(basename(compiler));
 for(const name of ['app-queries-safety-test','app-queries-backend-test','app-query-profile-test']){
  const binary=join(temp,name+(windows?'.exe':'')),file=join(root,'test',name+'.cpp');
  run(compiler,msvc?['/nologo','/std:c++14','/W4','/WX','/EHsc',file,`/Fe${binary}`,`/Fo${join(temp,name+'.obj')}`]:['-std=c++14','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-fno-omit-frame-pointer','-pthread',file,'-o',binary]);run(binary,[]);
 }
 const profileSource=await read('shared/jsruntime/TLinkJSAppProfileLog.h');
 assert.match(profileSource,/profiledBulk\([\s\S]*diagnosticLogAllowed\(mayLog\)[\s\S]*quota.claim\(\)[\s\S]*NSDictionary \*reply=query\(\)[\s\S]*scope.finish\(\)[\s\S]*diagnosticLogAllowed\(mayLog\)/);
 assert.doesNotMatch(profileSource,/bundleId|pidPath|Info\.plist|reply\[@"value"\]|reply\[@"error"\]/);
 const native=await read('shared/TLinkAppQueriesNative.h');
 assert.doesNotMatch(native,/NSLog\(|openURL|canOpenURL|launchApplication|posix_spawn|system\(|NSFileManager|NSClassFromString|objc_msgSend|proc_pidpath|sysctl\(/);
 assert.match(native,/@"complete":@NO,@"verified":@NO,@"deviceQualified":@NO/);
 assert.match(native,/NSDecimalIsNotANumber\(&actual\)/);assert.match(native,/NSDecimalCompare\(&actual,&exact\)!=NSOrderedSame/);
 assert.match(native,/limitValue&&!TLinkAppQueryLimit\(limitValue,limit\)/);
 const nativeFixture=await read('test/app-queries-runtime-test.mm');
 assert.match(nativeFixture,/output-below-32k/);assert.match(nativeFixture,/aboveJSON.length>32768/);
 assert.match(nativeFixture,/output-escaped-names-above-32k/);assert.match(nativeFixture,/decimal-fraction-rounds-to-one/);
 assert.match(native,/if\(!parent\|\|!actorStopped\)/);assert.match(native,/actorCancelled->load\(\)\|\|actorStopped\(\)/);
 assert.match(native,/json.length>32768/);assert.match(native,/@"canHandle"\]=items.count\?\(id\)@YES:\[NSNull null\]/);
 const darwin=await read('shared/TLinkAppQueriesDarwin.mm');
 assert.doesNotMatch(darwin,/NSLog\(|openURL|canOpenURL|launchApplication|kill\(|posix_spawn|system\(|dlopen|NSUserDefaults|contentsOfDirectory|dataContainerURL/);
 assert.match(darwin,/O_RDONLY\|O_DIRECTORY\|O_NOFOLLOW\|O_NONBLOCK\|O_CLOEXEC/);
 assert.match(darwin,/::openat\(directory.get\(\),"Info.plist",O_RDONLY\|O_NOFOLLOW/);
 assert.match(darwin,/infoAfter.st_nlink!=1\|\|namedInfo.st_nlink!=1/);
 assert.match(darwin,/bytes\/sizeof\(struct kinfo_proc\)>A::MaxCandidates/);
 assert.match(darwin,/before!=after/);assert.match(darwin,/p_starttime.tv_sec/);
 for(const path of Object.keys(appQueryBindingsSpecs.files)){
  const current=await read(path),before=restoreAppQueryBindings(current,path);assert.notEqual(current,before);assert.equal(restoreAppQueryBindings(before,path),before);
  assert.throws(()=>restoreAppQueryBindings(current+'\n// unrelated mutation\n',path),/complete A2b2 app-query bindings/);
 }
 for(const path of ['pccontrol/Process.xm','pccontrol/Task.xm','tlinkauto-jsd/TLinkJSHelperServer.mm'])assert.doesNotMatch(await read(path),/TLinkRunAppQuery|TLinkDarwinAppQueryProvider|appQueryV1/);
 const runtime=await read('pccontrol/TLinkautoJSRuntime.mm'),bridge=await read('pccontrol/jsruntime/TLinkInProcessNativeBridge.mm'),troll=await read('stream-app/streamd/POCSocketServer.mm');
 assert.doesNotMatch(runtime.split('static NSSet<NSString *> *TLinkautoJSHelperRPCAllowlist')[1].split('return methods;')[0],/TLinkJSNativeMethodAppQuery|appQueryV1/);
 assert.match(await read('pccontrol/jsruntime/TLinkJSRuntimeCore.mm'),/deviceBridge.appQueryRunId = _runId/);
 const binding=await read('shared/TLinkAppQueriesBindings.h');assert.ok(binding.indexOf('BindingAdmission admission')<binding.indexOf('const bool allowed=authorize()'));
 assert.match(binding,/@"remoteSupported":@NO/);
 assert.doesNotMatch(await read('shared/TLinkAppQueriesJS.h'),/\btoObject\b|\btoDictionary\b|JSON.stringify/);
 assert.match(await read('pccontrol/jsruntime/TLinkAppQueriesRoot.inc'),/TLinkRootfullLicenseTaskAllowed\(25/);
 assert.match(await read('stream-app/streamd/TLinkAppQueriesTroll.inc'),/owner.run!=boundRun\|\|owner.generation!=boundGeneration/);
 assert.match(await read('stream-app/streamd/TLinkAppQueriesTroll.inc'),/TLinkLicenseFeatureAllowed\(@"automation"/);
 const section=(text,a,b)=>{const start=text.indexOf(a),end=text.indexOf(b,start+a.length);assert.ok(start>=0&&end>start,a);return text.slice(start,end);};
 await writeFile(join(temp,'AppQueryRootDispatchUnderTest.inc'),section(bridge,'    if([method isEqual:TLinkJSNativeMethodAppQuery])','    NSDictionary *touchProfile=nil;'));
 await writeFile(join(temp,'AppQueryRootJSUnderTest.inc'),section(runtime,'// BEGIN A2b2 public local app-query methods.','// END A2b2 public local app-query methods.'));
 await writeFile(join(temp,'AppQueryTrollJSUnderTest.inc'),section(troll,'    // BEGIN A2b2 local app-query bindings.','    // END A2b2 local app-query bindings.'));
 await writeFile(join(temp,'AppQueryOwnerUnderTest.inc'),section(await read('stream-app/streamd/TLinkFrameStore.inc'),'struct TLinkFrameRequestOwner {','struct TLinkFrameReadScope;'));
 run(process.execPath,['test/testhost-app-queries-test.mjs']);
 run(process.execPath,['test/js-sdk-v2-app-profile-source-test.mjs']);
 assert.doesNotMatch(await read('test/app-queries-darwin-test.mm'),/@interface\s+LSApplication/);
 if(process.platform==='darwin'){
  const profileRuntime=join(temp,'profile-runtime');run(compiler,['-std=c++14','-Wall','-Wextra','-Werror','-fobjc-arc','-fobjc-arc-exceptions','-fsanitize=address,undefined','-fno-omit-frame-pointer','-framework','Foundation',join(root,'test/app-query-profile-runtime-test.mm'),'-o',profileRuntime]);run(profileRuntime,[]);
  const executable=join(temp,'native');run(compiler,['-std=c++14','-Wall','-Wextra','-Werror','-Wno-unused-function','-fobjc-arc','-fobjc-arc-exceptions','-fsanitize=address,undefined','-fno-omit-frame-pointer','-framework','Foundation',join(root,'test/app-queries-runtime-test.mm'),'-o',executable]);run(executable,[]);
  const app=join(temp,'Fixture.app');await mkdir(app);const darwinBinary=join(app,'Fixture');
  run(compiler,['-std=c++14','-Wall','-Wextra','-Werror','-Wno-unused-function','-fobjc-arc','-fobjc-arc-exceptions','-fsanitize=address,undefined','-fno-omit-frame-pointer','-framework','Foundation',join(root,'test/app-queries-darwin-test.mm'),join(root,'shared/TLinkAppQueriesDarwin.mm'),'-o',darwinBinary]);run(darwinBinary,[]);
  const bindings=join(temp,'bindings');run(compiler,['-std=c++14','-Wall','-Wextra','-Werror','-Wno-unused-function','-fobjc-arc','-fobjc-arc-exceptions','-fsanitize=address,undefined','-fno-omit-frame-pointer','-framework','Foundation','-framework','JavaScriptCore','-I',temp,join(root,'test/app-queries-bindings-runtime-test.mm'),join(root,'pccontrol/TLinkTaskContext.mm'),join(root,'pccontrol/jsruntime/TLinkJSNativeRequest.mm'),join(root,'pccontrol/jsruntime/TLinkJSNativeResponse.mm'),'-o',bindings]);run(bindings,[]);
 }else console.log('A2 Foundation/Darwin/Root/Troll JSCore fixtures NOT RUN on this host. Local script bindings implemented; Apple build and Q3 qualification outstanding. Raw/helper/remote app-query route remains closed.');
}finally{assert.equal(dirname(temp),tempRoot);assert.ok(basename(temp).startsWith('tlink-app-query-'));await rm(temp,{recursive:true,force:true,maxRetries:5,retryDelay:100});}
