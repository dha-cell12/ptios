import assert from 'node:assert/strict';
import {readFile,writeFile,mkdtemp,rm} from 'node:fs/promises';
import {basename,dirname,join,resolve} from 'node:path';
import {tmpdir} from 'node:os';
import {fileURLToPath} from 'node:url';
import {spawnSync} from 'node:child_process';
const root=resolve(dirname(fileURLToPath(import.meta.url)),'..'),read=async p=>(await readFile(join(root,p),'utf8')).replaceAll('\r\n','\n');
const tempRoot=resolve(tmpdir()),temp=await mkdtemp(join(tempRoot,'tlink-crash-'));
function run(command,args){const r=spawnSync(command,args,{cwd:root,encoding:'utf8',timeout:240000});if(r.stdout)process.stdout.write(r.stdout);if(r.stderr)process.stderr.write(r.stderr);if(r.error)throw r.error;assert.equal(r.status,0,`${command} signal=${r.signal}`);}
try{
 const windows=process.platform==='win32',compiler=process.env.CXX||(windows?'cl':'clang++'),msvc=/^(cl|cl\.exe)$/i.test(basename(compiler));
 const binary=join(temp,windows?'core.exe':'core'),file=join(root,'test/diagnostic-crash-safety-test.cpp');
 run(compiler,msvc?['/nologo','/std:c++14','/W4','/WX','/EHsc',file,`/Fe${binary}`,`/Fo${join(temp,'core.obj')}`]:['-std=c++14','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-fno-omit-frame-pointer','-pthread',file,'-o',binary]);run(binary,[]);
 const native=await read('stream-app/app/TLinkDiagnosticCrashReports.mm');
 assert.equal((native.match(/"\/private\/var\/mobile\/Library\/Logs\/CrashReporter"/g)||[]).length,1);
 assert.doesNotMatch(native,/NSFileManager|NSLog\(|posix_spawn|system\(|O_WRONLY|O_RDWR|O_CREAT|unlink\(|rename\(|os_log|socket\(/);
 assert.match(await read('stream-app/app/Makefile'),/TLinkDiagnosticCrashReports\.mm/);
 for(const path of ['shared/TLinkDiagnosticLogQueryNative.h','stream-app/app/TLinkLogStore.mm','stream-app/app/TLinkDiagnosticLogStreamNative.inc'])
  assert.match(await read(path),/@"crashReportsSupported":@YES/);
 // The fixture supplies project headers at their real paths; retain the production system headers.
 const measured=native.replace(/^[ \t]*#(?:import|include)[ \t]+"[^"\n]+"[^\n]*\n/gm,'').replace('return "/private/var/mobile/Library/Logs/CrashReporter";','return fixtureCrashRoot();')
  .replace('return TLinkNativeNowNs()/1000000;','return fixtureNow;')
  .replace('[NSJSONSerialization dataWithJSONObject:result options:0 error:nil]','fixtureCrashJSON(result)');
 assert.equal((measured.match(/fixtureCrashRoot\(\)/g)||[]).length,1);assert.equal((measured.match(/fixtureCrashJSON\(/g)||[]).length,1);
 await writeFile(join(temp,'DiagnosticCrashUnderTest.inc'),measured);
 if(process.platform==='darwin'){
  const executable=join(temp,'native');run(compiler,['-std=c++14','-Wall','-Wextra','-Werror','-Wno-unused-function','-fobjc-arc','-fobjc-arc-exceptions','-fsanitize=address,undefined','-fno-omit-frame-pointer','-framework','Foundation','-I',temp,join(root,'test/diagnostic-crash-runtime-test.mm'),'-o',executable]);run(executable,[]);
 }else if(windows)console.log('L2c POSIX filesystem and actual Foundation crash-reader fixtures NOT RUN on Windows; Apple package and device permission/privacy/latency qualification outstanding.');
 else console.log('L2c Foundation fixture NOT RUN on this host; POSIX cases ran above. Apple package and device qualification outstanding.');
}finally{assert.equal(dirname(temp),tempRoot);assert.ok(basename(temp).startsWith('tlink-crash-'));await rm(temp,{recursive:true,force:true,maxRetries:5,retryDelay:100});}
