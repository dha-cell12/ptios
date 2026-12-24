import {finalConsolidationSpecs,finalConsolidationParts,restoreFinalConsolidation} from './lib/final-consolidation-baseline.mjs';
import {restoreConsoleVector,consoleVectorBefore} from './lib/console-vector-baseline.mjs';
import assert from 'node:assert/strict';
import {readFile,writeFile,mkdtemp,rm} from 'node:fs/promises';
import {dirname,basename,join,resolve} from 'node:path';
import {tmpdir} from 'node:os';
import {fileURLToPath} from 'node:url';
import {spawnSync} from 'node:child_process';
const root=resolve(dirname(fileURLToPath(import.meta.url)),'..');
const read=async path=>restoreFinalConsolidation(((await readFile(join(root,path),'utf8')).replaceAll('\r\n','\n')),path);
for(const path of Object.keys(finalConsolidationSpecs.files)){
 const current=(await readFile(join(root,path),'utf8')).replaceAll('\r\n','\n');
 const before=restoreFinalConsolidation(current,path);
 assert.notEqual(before,current,'complete shared body consolidation '+path);
 assert.equal(restoreFinalConsolidation(before,path),before);
 assert.throws(()=>restoreFinalConsolidation(current+'\n// unrelated edit\n',path),/complete final consolidation adapter/);
 for(const edit of finalConsolidationSpecs.files[path].edits){
  assert.throws(()=>restoreFinalConsolidation(current,path,{...finalConsolidationParts,[edit.common]:finalConsolidationParts[edit.common]+'\n// changed body\n'}),/complete final shared body/);
 }
}
const actualSource=await read('pccontrol/jsruntime/TLinkJSRuntimeCore.mm');
const source=restoreConsoleVector(actualSource);
const between=(text,a,b)=>{const x=text.indexOf(a),y=text.indexOf(b,x+a.length);assert.ok(x>=0&&y>x,a);return text.slice(x,y);};
const methods=between(source,'- (void)prepareConsoleLogFiles {','- (NSDictionary *)bundleTextForRelativePath:');
const append=methods.slice(methods.indexOf('- (void)appendConsoleLogWithLevel:'));
assert.match(append,/TLinkConsoleLogPermit::acquire[\s\S]*TLinkConsoleLogPrefix[\s\S]*dataUsingEncoding:NSUTF8StringEncoding[\s\S]*data.length>TLinkConsoleLogLineBytes[\s\S]*generation!=_logGeneration[\s\S]*_logPending.push_back\(entry\)[\s\S]*if\(!_logDrainScheduled\)[\s\S]*dispatch_async\(_logQueue, \^\{\[self drainConsoleLogs\];\}\)/);
assert.match(append,/@finally \{os_unfair_lock_unlock\(&_logStateLock\);\}/);
assert.match(append,/@autoreleasepool[\s\S]*TLinkConsoleLogPermit::acquire/,'drain temporary formatter objects on the caller as well as the worker');
assert.doesNotMatch(append,/dispatch_sync|appendLine:|NSLog/);
assert.equal([...append.matchAll(/dataUsingEncoding/g)].length,1,'encode once before publishing to both files');
const batchWriter=between(methods,'- (uint64_t)writeConsoleBatch:','- (void)drainConsoleLogs {');
assert.match(batchWriter,/bytes<=kTLinkautoJSMaxConsoleLogBytes[\s\S]*TLinkConsoleLogBatchCount[\s\S]*count>1[\s\S]*appendData:batch\[begin\+n\]->data[\s\S]*appendConsoleData:data toConsolePath:path/);
assert.match(batchWriter,/if\(!written\)failed\|=TLinkConsoleLogBatchMask\(begin,count\);\s*begin\+=count/,'a failed group advances without replay');
const drain=between(methods,'- (void)drainConsoleLogs {','- (void)beginConsoleLogging {');
assert.match(drain,/_logPending.empty\(\)[\s\S]*_logDrainScheduled=NO[\s\S]*batch.swap\(_logPending\)[\s\S]*writeConsoleBatch:batch toConsolePath:batch.front\(\)->runPath[\s\S]*writeConsoleBatch:batch toConsolePath:batch.front\(\)->latestPath[\s\S]*@finally[\s\S]*batch\[n\].reset\(\)[\s\S]*permit->finish\(\)/);
assert.doesNotMatch(drain,/dispatch_after|dispatch_async/,'one committed drain handles all available work without delayed flushes');
assert.match(drain,/emitConsoleSystemLog:\*entry[\s\S]*systemFailed\(\)[\s\S]*writeConsoleBatch/,'system backend failures must not skip disk writes');
const emitter=between(methods,'- (BOOL)emitConsoleSystemLog:','- (void)drainConsoleLogs {');
assert.match(emitter,/NSLog\(@"com.tlinkauto.jsruntime\[%@\]\[%@\]: %@",entry.runId[\s\S]*catch\(\.\.\.\)[\s\S]*@catch/);
assert.match(append,/\[\[input substringToIndex:count\] copy\][\s\S]*\[\[rawLevel substringToIndex:systemLevelCount\] copy\][\s\S]*sizeof\(unichar\)>TLinkConsoleLogSystemBytes/,'snapshot bounded UTF16 text before enqueue');
assert.match(methods,/_acceptingLogs=NO;[\s\S]*dispatch_sync\(_logQueue[\s\S]*console logger lifetime totals/);
assert.match(source,/\[self prepareConsoleLogFiles\];\s*\[self beginConsoleLogging\];/);
assert.match(source,/\[self finishConsoleLogging\];\s*_running = NO;/);
assert.match(source,/_runId = \[\[NSUUID UUID\] UUIDString\];/,'production UUID run paths stay distinct from latest.log');
const callback=between(source,'void (^logBlock)(NSString *, NSString *)','    context[@"_tlinkautoLoadBundleText"]');
assert.doesNotMatch(callback,/NSLog|dispatch_|dataUsingEncoding/,'console callback only submits to the existing bounded logger');
const frozenCallback=(await read('test/fixtures/console-callback-legacy-v1.inc')).split('\n').slice(1).join('\n');
assert.equal(callback.trim(),frozenCallback.replace(/^\s*NSLog\([^\n]+\);\n/m,'').trim(),'ordinary hook retains weak ownership and bridging; only the synchronous NSLog is removed');
assert.equal([...source.matchAll(/dispatch_queue_create\("com.tlinkauto.js.log"/g)].length,1,'disk/system logging share one owner queue');
assert.ok((await read('pccontrol/jsruntime/TLinkJSRuntimeCore.h')).includes('- (NSDictionary *)currentConsoleLogStats;'));
const frozenText=await read('test/fixtures/console-log-legacy-v1.inc'),frozen=frozenText.slice(frozenText.indexOf('\n')+1);
const prepare=between(methods,'- (void)prepareConsoleLogFiles {','- (BOOL)appendConsoleData:');
assert.equal(prepare.replace('    _consoleLogPath = nil;\n    _consoleLatestLogPath = nil;\n','').trim(),between(frozen,'- (void)prepareConsoleLogFiles {','- (void)appendLine:').trim());
let writer=between(frozen,'- (void)appendLine:','- (void)appendConsoleLogWithLevel:');
writer=writer.replace('- (void)appendLine:(NSString *)line','- (BOOL)appendConsoleData:(NSData *)data').replace('![line isKindOfClass:[NSString class]]','![data isKindOfClass:[NSData class]]').replace('        return;','        return NO;').replace('    NSData *data = [line dataUsingEncoding:NSUTF8StringEncoding];\n    if (!data) return;\n\n','').replace('        [data writeToFile:path atomically:YES];\n        return;','        return [data writeToFile:path atomically:YES];').replace('    if (!handle) return;','    if (!handle) return NO;').replace(/\n}\s*$/,'\n    return YES;\n}\n');
assert.equal(between(methods,'- (BOOL)appendConsoleData:','- (BOOL)writeConsoleData:').trim(),writer.trim(),'file size/rotation/append/close policy remains unchanged apart from returned status and shared encoded input');
for(const path of ['.github/workflows/build.yml','.github/workflows/stream-app.yml'])assert.ok((await read(path)).includes('node scripts/check-console-log-safety.mjs'));
const tempRoot=resolve(tmpdir()),temp=await mkdtemp(join(tempRoot,'tlink-console-log-'));
function run(command,args){const r=spawnSync(command,args,{cwd:root,encoding:'utf8',timeout:120000});if(r.stdout)process.stdout.write(r.stdout);if(r.stderr)process.stderr.write(r.stderr);if(r.error)throw r.error;assert.equal(r.status,0,`${command} failed (signal=${r.signal})`);}
try{
    const actualMethods=between(actualSource,'- (void)prepareConsoleLogFiles {','- (NSDictionary *)bundleTextForRelativePath:');
    assert.equal([...actualMethods.matchAll(/::writev\(/g)].length,1);
    assert.equal([...actualMethods.matchAll(/\[NSMutableData dataWithCapacity:total\]/g)].length,1);
    assert.match(actualMethods,/count>1\)written=\[self appendConsoleVectorBatch/);
    assert.match(actualMethods,/@finally \{\[handle closeFile\];\}/);
    const measured=actualMethods.replace('::writev(','::ConsoleWriteVectors(').replace('[NSMutableData dataWithCapacity:total]','ConsoleJoinedData(total)').replace('dispatch_async(_logQueue,','ConsoleEnqueue(_logQueue,').replace('_logPending.push_back(entry);','ConsolePublish(_logPending,entry);');
    assert.equal([...measured.matchAll(/::ConsoleWriteVectors\(/g)].length,1);
    assert.equal([...measured.matchAll(/ConsoleJoinedData\(total\)/g)].length,1);
    await writeFile(join(temp,'ConsoleLogMethods.inc'),measured);
    const before=consoleVectorBefore().replace('- (uint64_t)writeConsoleBatch:','- (uint64_t)beforeWriteConsoleBatch:').replace('- (BOOL)emitConsoleSystemLog:','- (BOOL)beforeEmitConsoleSystemLog:').replace('[NSMutableData data]','ConsoleBeforeJoinedData()');
    assert.equal([...before.matchAll(/ConsoleBeforeJoinedData\(\)/g)].length,1);
    assert.equal([...before.matchAll(/beforeWriteConsoleBatch:/g)].length,1);
    assert.equal([...before.matchAll(/beforeEmitConsoleSystemLog:/g)].length,1);
    await writeFile(join(temp,'ConsoleLogBeforeVector.inc'),before);
    const helper=between(actualSource,'static NSString *TLinkautoJSSanitizeFileComponent','struct TLinkConsoleLogEntry {').replace('return capacity;','return ConsoleVectorCapacity(capacity);');
    assert.equal([...helper.matchAll(/ConsoleVectorCapacity\(capacity\)/g)].length,1);
    await writeFile(join(temp,'ConsoleLogHelpers.inc'),helper);
    await writeFile(join(temp,'ConsoleLogEntry.inc'),between(actualSource,'struct TLinkConsoleLogEntry {','@interface TLinkJSRuntimeCore'));
    await writeFile(join(temp,'ConsoleLogCallback.inc'),callback);
    const constant=source.match(/^static const unsigned long long kTLinkautoJSMaxConsoleLogBytes = 512 \* 1024;$/m);assert.ok(constant);
    await writeFile(join(temp,'ConsoleLogConstants.h'),constant[0]);
    await writeFile(join(temp,'TLinkDiagnosticBody.inc'),finalConsolidationParts['TLinkDiagnosticBody.inc']
        .replaceAll('[NSThread isMainThread]','fixtureIsMainThread()'));
    for(const [label,path,name] of [['Tweak','pccontrol/TLinkDiagnostic.h','TLinkWriteDiagnostic'],['App','TLinkauto/TLinkauto/TLinkAppDiagnostic.h','TLinkAppWriteDiagnostic']]){
        const current=(await readFile(join(root,path),'utf8')).replaceAll('\r\n','\n');
        for(const [prefix,header] of [['Current',current],['Prior',restoreFinalConsolidation(current,path)]]){
            const start=header.indexOf('static inline void '+name+'('),end=header.indexOf('\n#define',start);
            assert.ok(start>=0&&end>start,'complete variadic diagnostic function '+path);
            const body=header.slice(start,end).replaceAll(name,prefix+label+'Diagnostic')
                .replaceAll('[NSThread isMainThread]','fixtureIsMainThread()')
                .replace(/#include "[^"\n]*TLinkDiagnosticBody.inc"/,'#include "TLinkDiagnosticBody.inc"');
            await writeFile(join(temp,prefix+label+'Diagnostic.inc'),body);
        }
    }
    const windows=process.platform==='win32',compiler=process.env.CXX||(windows?'cl':'clang++'),msvc=/^(cl|cl\.exe)$/i.test(basename(compiler));
    const binary=join(temp,windows?'console-log.exe':'console-log'),file=join(root,'test/console-log-safety-test.cpp');
    run(compiler,msvc?['/nologo','/std:c++14','/W4','/WX','/EHsc',file,`/Fe${binary}`,`/Fo${join(temp,'core.obj')}`]:['-std=c++14','-Wall','-Wextra','-Werror','-pthread','-fsanitize=address,undefined','-fno-omit-frame-pointer',file,'-o',binary]);
    run(binary,[]);
    const diagnostic=join(temp,windows?'diagnostic.exe':'diagnostic');
    const diagnosticFile=join(root,'test/console-diagnostic-safety-test.cpp');
    run(compiler,msvc?['/nologo','/std:c++14','/W4','/WX','/EHsc',`/I${temp}`,`/I${join(root,'shared')}`,diagnosticFile,`/Fe${diagnostic}`,`/Fo${join(temp,'diagnostic.obj')}`]:['-std=c++14','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-fno-omit-frame-pointer','-I',temp,'-I',join(root,'shared'),diagnosticFile,'-o',diagnostic]);
    run(diagnostic,[]);
    if(process.platform==='darwin'){
        const runtime=join(temp,'console-log-runtime');
        const owner=join(temp,'console-owner.o');
        run(compiler,['-Wall','-Wextra','-Werror','-fno-objc-arc','-fsanitize=address,undefined','-c',join(root,'test/ax-node-pool-owner.m'),'-o',owner]);
        run(compiler,['-std=c++14','-Wall','-Wextra','-Werror','-fobjc-arc','-fsanitize=address,undefined','-fno-omit-frame-pointer','-framework','Foundation','-framework','JavaScriptCore','-I',temp,join(root,'test/console-log-runtime-test.mm'),owner,'-o',runtime]);
        run(runtime,[temp]);
    }else console.log('macOS actual/frozen console formatter/queue/file/lifecycle integration is included in CI; not run on this host.');
}finally{assert.equal(dirname(temp),tempRoot);assert.ok(basename(temp).startsWith('tlink-console-log-'));await rm(temp,{recursive:true,force:true,maxRetries:5,retryDelay:100});}

// Production TrollStore logger/retention shares this workflow checkpoint.
await import('./check-production-log-safety.mjs');
await import('./check-console-retention-safety.mjs');
await import('./check-helper-console-safety.mjs');
await import('./check-helper-console-async-safety.mjs');
await import('./check-console-producer-safety.mjs');
await import('./check-console-schedule-safety.mjs');
