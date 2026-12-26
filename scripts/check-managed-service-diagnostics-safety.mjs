import assert from 'node:assert/strict';
import {readFile,mkdtemp,rm} from 'node:fs/promises';
import {dirname,basename,join,resolve} from 'node:path';
import {fileURLToPath} from 'node:url';
import {tmpdir} from 'node:os';
import {spawnSync} from 'node:child_process';
import {restoreManagedServiceDiagnostics,restoreManagedServiceDiagnosticsHeader} from './lib/managed-service-diagnostics-baseline.mjs';
const root=resolve(dirname(fileURLToPath(import.meta.url)),'..'),read=async p=>(await readFile(join(root,p),'utf8')).replaceAll('\r\n','\n');
const [source,header,native,core,dashboard,plist]=await Promise.all([
 'stream-app/app/StreamSupervisor.mm','stream-app/app/StreamSupervisor.h','shared/TLinkManagedServiceDiagnosticsNative.h',
 'shared/TLinkManagedServiceDiagnostics.h','stream-app/app/DashboardViewController.mm','stream-app/app/Info.plist'].map(read));
const prior=restoreManagedServiceDiagnostics(source);restoreManagedServiceDiagnosticsHeader(header);
assert.doesNotMatch(prior,/localManagedServiceDiagnostics|_serviceDiagnostics|SCServiceDiagnostic/);
assert.throws(()=>restoreManagedServiceDiagnostics(source.replace('self->_autoRespawn = NO;','self->_autoRespawn = YES;')));
assert.match(source,/- \(NSDictionary \*\)localManagedServiceDiagnostics\s*\{\s*return SCServiceDiagnosticSnapshot\(_serviceDiagnostics\);\s*\}/);
assert.match(source,/SCServiceDiagnosticProbe\(self->_serviceDiagnostics,hello,status,pid,versionMatches,pathMatches,diagnosticKernelPath,diagnosticReportedPath,kSCRequiredStreamdServiceMarker,kSCRequiredVPNServiceMarker\)/);
assert.match(source,/if \(status.length == 0\) \{\s*self->_serviceDiagnostics\.unknown\(TLinkManagedServiceDiagnostics::Cause::NoResponse/);
assert.match(source,/if \(\[self helperBusyLocked:@"restart"\]\) return;\s*self->_serviceDiagnostics\.action\(TLinkManagedServiceDiagnostics::Action::Restart/);
assert.match(source,/if \(\[self helperBusyLocked:@"stop"\]\) return;\s*self->_serviceDiagnostics\.action\(TLinkManagedServiceDiagnostics::Action::Stop/);
assert.match(source,/if \(!running\) self->_serviceDiagnostics\.failure\(TLinkManagedServiceDiagnostics::Cause::EnsureProbeFailed/);
assert.match(source,/if \(self->_pid != expectedPid\) \{[\s\S]*?return;\s*\}\s*self->_serviceDiagnostics\.directExit/);
assert.match(source,/if \(!self->_autoRespawn\) \{[\s\S]*?return;\s*\}[\s\S]*?self->_serviceDiagnostics\.action\(TLinkManagedServiceDiagnostics::Action::Respawn/);
assert.doesNotMatch(native,/\b(?:socket|connect|proc_pidpath|posix_spawn|kill|sysctl|open|fopen|dispatch_sync|dispatch_async)\s*\(|NSFileManager|dataWithContentsOf|dictionaryWithContentsOf|NSLog\(/);
assert.match(native,/\[NSBundle mainBundle\]/);
assert.deepEqual([...native.matchAll(/objectForInfoDictionaryKey:@"([^"]+)"/g)].map(m=>m[1]),['CFBundleShortVersionString','CFBundleVersion']);
assert.match(plist,/<key>CFBundleIdentifier<\/key>\s*<string>com\.tlinkauto\.streamcontrol<\/string>/);
assert.match(native,/TLinkNativeDeadline\(\.25\)/);assert.match(native,/wire\.length>4096/);
assert.match(native,/budget->outputAllowed\(wire\.length\)/);assert.match(native,/Admission admission;if\(!admission\)return nil/);
assert.match(core,/std::try_to_lock/);
for(const capability of ['currentlyVerified','liveProbePerformed','remoteSupported','mutationsSupported','otherServicesSupported','projectMetadataSupported'])
 assert.ok(native.includes('@"'+capability+'":@NO'),capability);
const a=dashboard.indexOf('- (void)onManagedServiceDiagnostics\n'),b=dashboard.indexOf('- (void)onEnsure\n',a);assert.ok(a>=0&&b>a);
const ui=dashboard.slice(a,b);const slash=String.fromCharCode(92);assert.ok(ui.includes(slash+'nLast action:')&&!ui.includes(slash+slash+'n'));assert.match(ui,/\[_supervisor localManagedServiceDiagnostics\]/);assert.doesNotMatch(ui,/ensureService|sendToClickPort|\[_supervisor (?:start|restart|stop)|appendLine|writeToFile/);
for(const path of ['.github/workflows/build.yml','.github/workflows/stream-app.yml'])assert.match(await read(path),/node scripts\/check-managed-service-diagnostics-safety\.mjs/);
const tempRoot=resolve(tmpdir()),temp=await mkdtemp(join(tempRoot,'tlink-managed-service-'));
function run(command,args){const r=spawnSync(command,args,{cwd:root,encoding:'utf8',timeout:120000});if(r.stdout)process.stdout.write(r.stdout);if(r.stderr)process.stderr.write(r.stderr);if(r.error)throw r.error;assert.equal(r.status,0,`${command} failed (signal=${r.signal})`);}
try{
 const windows=process.platform==='win32',compiler=process.env.CXX||(windows?'cl':'clang++'),msvc=/^(cl|cl\.exe)$/i.test(basename(compiler));
 const file=join(root,'test/managed-service-diagnostics-safety-test.cpp'),binary=join(temp,windows?'core.exe':'core');
 run(compiler,msvc?['/nologo','/std:c++14','/W4','/WX','/EHsc',file,`/Fe${binary}`,`/Fo${join(temp,'core.obj')}`]:['-std=c++14','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-fno-sanitize-recover=all','-fno-omit-frame-pointer','-pthread',file,'-o',binary]);run(binary,[]);
 if(process.platform==='darwin'){
  const runtime=join(temp,'runtime');run(compiler,['-std=c++14','-Wall','-Wextra','-Werror','-UNDEBUG','-fobjc-arc','-fobjc-arc-exceptions','-fsanitize=address,undefined','-fno-sanitize-recover=all','-fno-omit-frame-pointer','-framework','Foundation','-framework','CoreFoundation',join(root,'test/managed-service-diagnostics-runtime-test.mm'),'-o',runtime]);run(runtime,[]);
 }else console.log('M1a Foundation native runtime NOT RUN on Windows; UIKit package and device qualification outstanding.');
}finally{assert.equal(dirname(temp),tempRoot);assert.ok(basename(temp).startsWith('tlink-managed-service-'));await rm(temp,{recursive:true,force:true,maxRetries:5,retryDelay:100});}
