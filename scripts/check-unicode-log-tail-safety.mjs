import assert from 'node:assert/strict';
import {readFile,mkdtemp,rm} from 'node:fs/promises';
import {createHash} from 'node:crypto';
import {basename,dirname,join,resolve} from 'node:path';
import {tmpdir} from 'node:os';
import {fileURLToPath} from 'node:url';
import {spawnSync} from 'node:child_process';
import {restoreUnicodeLogTail,unicodeLogTailSpec} from './lib/unicode-log-tail-baseline.mjs';
const root=resolve(dirname(fileURLToPath(import.meta.url)),'..'),read=async path=>(await readFile(join(root,path),'utf8')).replaceAll('\r\n','\n');
const tempRoot=resolve(tmpdir()),temp=await mkdtemp(join(tempRoot,'tlink-unicode-tail-'));
const hash=source=>createHash('sha256').update(source).digest('hex');
function run(command,args){const r=spawnSync(command,args,{cwd:root,encoding:'utf8',timeout:240000});if(r.stdout)process.stdout.write(r.stdout);if(r.stderr)process.stderr.write(r.stderr);if(r.error)throw r.error;assert.equal(r.status,0,`${command} signal=${r.signal}`);}
try{
 const windows=process.platform==='win32',compiler=process.env.CXX||(windows?'cl':'clang++'),msvc=/^(cl|cl\.exe)$/i.test(basename(compiler));
 const file=join(root,'test/unicode-log-tail-safety-test.cpp'),binary=join(temp,windows?'core.exe':'core');
 run(compiler,msvc?['/nologo','/std:c++14','/W4','/WX','/EHsc','/utf-8',file,`/Fe${binary}`,`/Fo${join(temp,'core.obj')}`]:['-std=c++14','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-fno-omit-frame-pointer',file,'-o',binary]);run(binary,[]);
 const current=await read('shared/TLinkRunHistory.mm'),before=restoreUnicodeLogTail(current);
 assert.notEqual(before,current);assert.equal(restoreUnicodeLogTail(before),before);
 assert.throws(()=>restoreUnicodeLogTail(current+'\n// unrelated edit\n'),/complete .*L1 unicode/);
 assert.equal(hash(before),unicodeLogTailSpec.beforeHash);
 const start='static NSArray<NSString *> *TLinkRunHistoryTailFromConsoleFile(',end='static BOOL TLinkRunHistoryRemoveArtifact(';
 const body=current.slice(current.indexOf(start),current.indexOf(end,current.indexOf(start)));
 assert.match(body,/TLinkUTF8TailWindow::align\(\(const uint8_t \*\)data.bytes, data.length, start > 0\)/);
 assert.match(body,/initWithBytes:\(const uint8_t \*\)data.bytes \+ window.offset[\s\S]*length:window.length encoding:NSUTF8StringEncoding/);
 assert.doesNotMatch(body,/initWithBytesNoCopy|subdataWithRange|replaceBytes|readDataToEndOfFile|NSISOLatin|lossy|NSUTF16/);
 assert.equal((body.match(/pread\(/g)||[]).length,1);assert.match(body,/kTLinkFailureConsoleLogMaxBytes[\s\S]*MIN\(data.length - offset, \(NSUInteger\)65536\)/);
 const runner=await read('scripts/check-run-history-safety.mjs'),fixture=await read('test/run-history-runtime-test.mm');
 for(const dependency of ['HistoryConsoleBeforeUnicode.inc','restoreUnicodeLogTail'])assert.ok(runner.includes(dependency),dependency);
 assert.match(fixture,/#define Current BeforeUnicode\n#include "history-console-tail-runtime-fixture.inc"\n#undef Current/);
 assert.match(fixture,/#include "unicode-log-tail-runtime-fixture.inc"/);assert.match(fixture,/historyUnicodeLogTailCases\(\)/);
 const frozen=await read('test/history-console-tail-runtime-fixture.inc');assert.equal(hash(frozen),unicodeLogTailSpec.frozenFixtureHash,'unchanged complete C03x runtime oracle');
 if(process.platform==='darwin')run(process.execPath,['scripts/check-run-history-safety.mjs']);
 else console.log('L1 actual current Foundation/POSIX fallback, persisted empty-memory-tail failures, descriptor races and frozen C03x runtime NOT RUN on Windows; Apple build/device outstanding.');
}finally{assert.equal(dirname(temp),tempRoot);assert.ok(basename(temp).startsWith('tlink-unicode-tail-'));await rm(temp,{recursive:true,force:true,maxRetries:5,retryDelay:100});}
