import assert from 'node:assert/strict';
import {readFile,writeFile,mkdtemp,rm} from 'node:fs/promises';
import {createHash} from 'node:crypto';
import {basename,dirname,join,resolve} from 'node:path';
import {tmpdir} from 'node:os';
import {fileURLToPath} from 'node:url';
import {spawnSync} from 'node:child_process';
import {assertMainRunLoopFixture} from './lib/apple-fixture-main-run-loop.mjs';
const root=resolve(dirname(fileURLToPath(import.meta.url)),'..'),read=async path=>(await readFile(join(root,path),'utf8')).replaceAll('\r\n','\n');
const tempRoot=resolve(tmpdir()),temp=await mkdtemp(join(tempRoot,'tlink-log-query-'));
function run(command,args){const r=spawnSync(command,args,{cwd:root,encoding:'utf8',timeout:240000});if(r.stdout)process.stdout.write(r.stdout);if(r.stderr)process.stderr.write(r.stderr);if(r.error)throw r.error;assert.equal(r.status,0,`${command} signal=${r.signal}`);}
const hash=value=>createHash('sha256').update(value).digest('hex');
const strip=source=>source.replace(/^\s*#(?:import|include).*\n/gm,'');
try{
 await assertMainRunLoopFixture(root,'test/diagnostic-log-query-runtime-test.mm','async');
 const windows=process.platform==='win32',compiler=process.env.CXX||(windows?'cl':'clang++'),msvc=/^(cl|cl\.exe)$/i.test(basename(compiler));
 const file=join(root,'test/diagnostic-log-query-safety-test.cpp'),binary=join(temp,windows?'core.exe':'core');
 run(compiler,msvc?['/nologo','/std:c++14','/W4','/WX','/EHsc',file,`/Fe${binary}`,`/Fo${join(temp,'core.obj')}`]:['-std=c++14','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-fno-omit-frame-pointer','-pthread',file,'-o',binary]);run(binary,[]);
 const source=await read('stream-app/app/TLinkLogStore.mm'),header=await read('stream-app/app/TLinkLogStore.h'),native=await read('shared/TLinkDiagnosticLogQueryNative.h');
 const oldSource=await read('test/fixtures/diagnostic-log-store-before-l2a.mm'),oldHeader=await read('test/fixtures/diagnostic-log-store-before-l2a.h');
 const specs=JSON.parse(await read('test/fixtures/diagnostic-log-query-contract.json'));
 assert.equal(hash(oldSource),specs.beforeImplementationHash);assert.equal(hash(oldHeader),specs.beforeHeaderHash);
 assert.equal(specs.scope,'ptios_control_app_only');for(const key of ['systemWide','remote','stream','crashReports'])assert.equal(specs[key],false);
 assert.match(source,/snapshot=\[\[self.lines subarrayWithRange:NSMakeRange\(start,count\)\] copy\]/);
 assert.match(source,/TLinkNativeDispatchSync\(dispatch_get_main_queue\(\),capture\)/);assert.match(source,/TLinkNativeDeadline\(double\(options.timeoutMs\)\/1000\),parent/);
 assert.match(source,/auto fail=\[&\]\(NSString \*code\)->TLinkDiagnosticLogStream \* _Nullable\s*\{[^\n]*return nil;/);
 assert.match(source,/auto stopped=\[&\]\(\)->NSString \* _Nullable\s*\{[\s\S]*?default:return nil;/);
 assert.match(header,/- \(nullable TLinkDiagnosticLogStream \*\)streamWithOptions:/);
 assert.match(source,/json.length>options.maxBytes\|\|!budget->outputAllowed/);assert.match(source,/@"severity":@"unknown"/);
 assert.doesNotMatch(source+native,/os_log_create|OSLogStore|NSPredicate|NSRegularExpression|NSFileHandle|contentsOfDirectory|dataWithContentsOfFile|posix_spawn|system\(|NSLog\(/);
 assert.match(native,/@"systemWideSupported":@NO,@"remoteTransportSupported":@NO/);assert.match(native,/CFBooleanGetTypeID/);assert.match(native,/TLinkConsoleLogPrefix/);
 assert.match(native,/NSDecimalIsNotANumber\(&actual\)/);assert.match(native,/NSDecimalCompare\(&actual,&exact\)!=NSOrderedSame/);
 const ui=await read('stream-app/app/ServiceLogViewController.mm');
 const begin=ui.indexOf('- (void)logStoreDidChange:'),end=ui.indexOf('- (void)clearLog',begin);assert.ok(begin>=0&&end>begin);
 const view=ui.slice(begin,end);
 assert.match(view,/if\(_reloadScheduled\)return/);assert.match(view,/__weak TLinkServiceLogViewController \*weakSelf=self;/);
 assert.match(view,/TLinkServiceLogViewController \*strongSelf=weakSelf;if\(!strongSelf\)return/);
 assert.doesNotMatch(view,/\btypeof\s*\(/);
 assert.match(ui,/queryWithOptions:/);assert.doesNotMatch(ui,/\[\[TLinkLogStore sharedStore\] allLines\]/);
 assert.match(await read('stream-app/app/Makefile'),/-fobjc-arc-exceptions/);
 const current=strip(source).replaceAll('[NSDate date]','fixtureLogDate()')
  .replace('[NSJSONSerialization dataWithJSONObject:row options:0 error:nil]','fixtureQueryJSON(row)')
  .replace('[NSJSONSerialization dataWithJSONObject:result options:0 error:nil]','fixtureQueryJSON(result)')
  .replace('[[self.lines subarrayWithRange:NSMakeRange(start,count)] copy]','fixtureQuerySnapshot(self.lines,NSMakeRange(start,count))');
 assert.equal((current.match(/fixtureQueryJSON\(/g)||[]).length,2);
 assert.equal((current.match(/fixtureQuerySnapshot\(/g)||[]).length,1);
 const streamMarker='// L2b current native stream implementation (included by current-source fixtures).';
 const stream=strip(await read('stream-app/app/TLinkDiagnosticLogStreamNative.inc'));
 const currentWithStream=current.replace(streamMarker,streamMarker+'\n#include "DiagnosticLogStreamUnderTest.inc"');
 assert.notEqual(currentWithStream,current);
 // Preserve the historical header/implementation file boundary. Clang's
 // completeness check is per included file: merging the audited header with
 // its unaudited implementation manufactures warnings the original files
 // never had. Keep both frozen bodies, namespaced and with the clock seam only.
 const legacyHeader=strip(oldHeader).replaceAll('TLinkLogStore','LegacyLogStore');
 const legacyImplementation=strip(oldSource).replaceAll('TLinkLogStore','LegacyLogStore').replaceAll('[NSDate date]','fixtureLogDate()');
 assert.match(legacyHeader,/NS_ASSUME_NONNULL_BEGIN[\s\S]*@interface LegacyLogStore[\s\S]*NS_ASSUME_NONNULL_END/);
 assert.doesNotMatch(legacyHeader,/@implementation/);
 assert.match(legacyImplementation,/@implementation LegacyLogStore/);
 assert.doesNotMatch(legacyImplementation,/NS_ASSUME_NONNULL_(?:BEGIN|END)|#pragma clang diagnostic/);
 const runtime=await read('test/diagnostic-log-query-runtime-test.mm');
 assert.match(runtime,/#include "DiagnosticLogStoreLegacyHeader.inc"\n#include "DiagnosticLogStoreLegacy.inc"/);
 await writeFile(join(temp,'DiagnosticLogStoreUnderTest.inc'),currentWithStream);
 await writeFile(join(temp,'DiagnosticLogStreamUnderTest.inc'),stream);
 await writeFile(join(temp,'DiagnosticLogStoreLegacyHeader.inc'),legacyHeader);
 await writeFile(join(temp,'DiagnosticLogStoreLegacy.inc'),legacyImplementation);
 await writeFile(join(temp,'DiagnosticLogViewUnderTest.inc'),view);
 if(process.platform==='darwin'){
  const executable=join(temp,'native');run(compiler,['-std=c++14','-Wall','-Wextra','-Werror','-Wno-unused-function','-UNDEBUG','-fobjc-arc','-fobjc-arc-exceptions','-fsanitize=address,undefined','-fno-sanitize-recover=all','-fno-omit-frame-pointer','-framework','Foundation','-framework','CoreFoundation','-I',temp,join(root,'test/diagnostic-log-query-runtime-test.mm'),'-o',executable]);run(executable,[]);
 }else console.log('L2a actual Foundation store/query/frozen parity/main-queue concurrency and production UI reload methods NOT RUN on Windows; UIKit/package/device outstanding.');
}finally{assert.equal(dirname(temp),tempRoot);assert.ok(basename(temp).startsWith('tlink-log-query-'));await rm(temp,{recursive:true,force:true,maxRetries:5,retryDelay:100});}
