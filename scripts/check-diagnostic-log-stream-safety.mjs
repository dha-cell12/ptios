import assert from 'node:assert/strict';
import {readFile,writeFile,mkdtemp,rm} from 'node:fs/promises';
import {basename,dirname,join,resolve} from 'node:path';
import {tmpdir} from 'node:os';
import {fileURLToPath} from 'node:url';
import {spawnSync} from 'node:child_process';
import {assertMainRunLoopFixture} from './lib/apple-fixture-main-run-loop.mjs';
const root=resolve(dirname(fileURLToPath(import.meta.url)),'..'),read=async path=>(await readFile(join(root,path),'utf8')).replaceAll('\r\n','\n');
const tempRoot=resolve(tmpdir()),temp=await mkdtemp(join(tempRoot,'tlink-log-stream-'));
function run(command,args){const r=spawnSync(command,args,{cwd:root,encoding:'utf8',timeout:240000});if(r.stdout)process.stdout.write(r.stdout);if(r.stderr)process.stderr.write(r.stderr);if(r.error)throw r.error;assert.equal(r.status,0,`${command} signal=${r.signal}`);}
const strip=s=>s.replace(/^\s*#(?:import|include).*\n/gm,'');
try{
 const fixture=await assertMainRunLoopFixture(root,'test/diagnostic-log-stream-runtime-test.mm','async');
 // Case progress is independent of terminal delivery, while all old data,
 // terminal, backpressure, ownership and cleanup assertions remain required.
 assert.match(fixture,/watchCase\(fixture,terminalUntil\);\s*if\(\[name isEqual:@"future"\]\)/);
 assert.match(fixture,/finished&&!terminalAt\)failFixture/);
 assert.match(fixture,/finished&&terminalAt&&!TLinkDiagnosticLogStreamCore::active\(\)&&!liveRows\)\{settled/);
 assert.match(fixture,/terminalVerifiedAt\.store\(now,std::memory_order_release\)/);
 assert.match(fixture,/watchdogDone\.store\(true,std::memory_order_release\);watchdog\.join\(\)/);
 assert.match(fixture,/completion\.wait\(60,"L2b diagnostic stream"\)/);
 // The schema intentionally exposes all four saturating counters as decimal
 // strings rather than NSNumber; fixtures must check that exact wire type.
 for(const key of ['acceptedEntries','droppedEntries','admittedBatchesBeforeEvent','admittedDataBytesBeforeEvent']){
  assert.ok(fixture.includes(`fixtureCounter(fixture,event,@"${key}")`));
  assert.ok(!fixture.includes(`[@"${key}"] unsignedLongLongValue`));
 }
 assert.match(fixture,/fixtureCounter\(fixture,fixture\.lastEnd,@"droppedEntries"\)>0/);
 assert.match(fixture,/fixtureCounterCases\(\);/);
 assert.match(fixture,/try\{@try\{[\s\S]*?\}@catch\(NSException \*exception\)\{[\s\S]*?\}\}catch\(const std::exception &exception\)\{/);
 const windows=process.platform==='win32',compiler=process.env.CXX||(windows?'cl':'clang++'),msvc=/^(cl|cl\.exe)$/i.test(basename(compiler));
 const file=join(root,'test/diagnostic-log-stream-safety-test.cpp'),binary=join(temp,windows?'core.exe':'core');
 run(compiler,msvc?['/nologo','/std:c++14','/W4','/WX','/EHsc',file,`/Fe${binary}`,`/Fo${join(temp,'core.obj')}`]:['-std=c++14','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-fno-omit-frame-pointer','-pthread',file,'-o',binary]);run(binary,[]);
 const source=await read('stream-app/app/TLinkLogStore.mm'),pump=await read('stream-app/app/TLinkDiagnosticLogStreamNative.inc');
 assert.match(source,/for\(TLinkDiagnosticLogPump \*pump in self.streams.allObjects\)\[pump offerLine:entry.line/);
 assert.match(source,/Reason::SourceCleared/);assert.match(source,/Reason::OwnerClosed/);assert.match(source,/handle.armed=YES/);
 // L2a/L2b Apple fixtures compile both methods from this current source.
 assert.match(source,/auto fail=\[&\]\(NSString \*code\)->TLinkDiagnosticLogStream \* _Nullable\s*\{[^\n]*return nil;/);
 assert.match(source,/auto stopped=\[&\]\(\)->NSString \* _Nullable\s*\{[\s\S]*?default:return nil;/);
 assert.match(source,/removeAllObjects\];[\s\S]*isFinished[\s\S]*self.streams.count>=2/);
 assert.match(pump,/TLinkDiagnosticStreamQueue::Reservation reservation/);assert.match(pump,/if\(!reservation\)return/);
 assert.match(pump,/dispatch_queue_create\("com.tlinkauto.service-log-stream",DISPATCH_QUEUE_SERIAL\)/);
 assert.match(pump,/__weak TLinkDiagnosticLogPump/);assert.match(pump,/claimTerminal/);assert.match(pump,/_admission->release\(\)/);
 assert.match(pump,/TLinkDiagnosticLogText\(line/);assert.match(pump,/TLinkDiagnosticLogQuery::match/);
 for(const key of ['acceptedEntries','droppedEntries','admittedBatchesBeforeEvent','admittedDataBytesBeforeEvent'])
  assert.ok(pump.includes(`@"${key}":[NSString stringWithFormat:@"%llu"`));
 assert.doesNotMatch(pump,/dispatch_sync|NSLog\(|NSPredicate|NSFileHandle|dataWithContentsOfFile|posix_spawn|socket\(/);
 assert.match(await read('shared/TLinkDiagnosticLogQueryNative.h'),/@"streamSupported":@YES/);
 const marker='// L2b current native stream implementation (included by current-source fixtures).';
 const current=strip(source).replace(marker,marker+'\n#include "DiagnosticLogStreamUnderTest.inc"');assert.ok(current.includes('#include "DiagnosticLogStreamUnderTest.inc"'));
 const measured=strip(pump).replace('[NSJSONSerialization dataWithJSONObject:row options:0 error:nil]','fixtureStreamJSON(row,true)')
  .replace('[NSJSONSerialization dataWithJSONObject:event options:0 error:nil]','fixtureStreamJSON(event,false)')
  .replace('std::make_shared<TLinkDiagnosticStreamRow>(row)','fixtureStreamRow(row)');
 assert.equal((measured.match(/fixtureStreamJSON\(/g)||[]).length,2);assert.equal((measured.match(/fixtureStreamRow\(/g)||[]).length,1);
 await writeFile(join(temp,'DiagnosticLogStreamStoreUnderTest.inc'),current);await writeFile(join(temp,'DiagnosticLogStreamUnderTest.inc'),measured);
 if(process.platform==='darwin'){
  const executable=join(temp,'native');run(compiler,['-std=c++14','-Wall','-Wextra','-Werror','-Wno-unused-function','-UNDEBUG','-fobjc-arc','-fobjc-arc-exceptions','-fsanitize=address,undefined','-fno-sanitize-recover=all','-fno-omit-frame-pointer','-framework','Foundation','-framework','CoreFoundation','-I',temp,join(root,'test/diagnostic-log-stream-runtime-test.mm'),'-o',executable]);run(executable,[]);
 }else console.log('L2b actual Foundation/GCD store/pump/callback/expiry runtime NOT RUN on Windows; idle CPU, UIKit, Apple package and device qualification outstanding.');
}finally{assert.equal(dirname(temp),tempRoot);assert.ok(basename(temp).startsWith('tlink-log-stream-'));await rm(temp,{recursive:true,force:true,maxRetries:5,retryDelay:100});}
