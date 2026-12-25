import assert from 'node:assert/strict';
import {readFile,writeFile,mkdtemp,rm} from 'node:fs/promises';
import {basename,dirname,join,resolve} from 'node:path';
import {tmpdir} from 'node:os';
import {fileURLToPath} from 'node:url';
import {spawnSync} from 'node:child_process';
import {assertMainRunLoopFixture} from './lib/apple-fixture-main-run-loop.mjs';
import {restoreSettingMutationMakefile,settingMutationMakefileSpecs} from './lib/setting-mutation-makefile-baseline.mjs';
const root=resolve(dirname(fileURLToPath(import.meta.url)),'..'),read=async p=>(await readFile(join(root,p),'utf8')).replaceAll('\r\n','\n');
const tempRoot=resolve(tmpdir()),temp=await mkdtemp(join(tempRoot,'tlink-mutation-'));
function run(command,args){const r=spawnSync(command,args,{cwd:root,encoding:'utf8',timeout:240000});if(r.stdout)process.stdout.write(r.stdout);if(r.stderr)process.stderr.write(r.stderr);if(r.error)throw r.error;assert.equal(r.status,0,`${command} signal=${r.signal}`);}
try{
 await assertMainRunLoopFixture(root,'test/setting-mutation-runtime-test.mm','worker');
 const windows=process.platform==='win32',compiler=process.env.CXX||(windows?'cl':'clang++'),msvc=/^(cl|cl\.exe)$/i.test(basename(compiler));
 const binary=join(temp,windows?'core.exe':'core'),file=join(root,'test/setting-mutation-safety-test.cpp');
 run(compiler,msvc?['/nologo','/std:c++14','/W4','/WX','/EHsc',file,`/Fe${binary}`,`/Fo${join(temp,'core.obj')}`]:['-std=c++14','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-fno-omit-frame-pointer','-pthread',file,'-o',binary]);run(binary,[]);
 for(const path of Object.keys(settingMutationMakefileSpecs.files)){
  const source=await read(path),before=restoreSettingMutationMakefile(source,path);assert.notEqual(source,before);assert.equal(restoreSettingMutationMakefile(before,path),before);
  assert.throws(()=>restoreSettingMutationMakefile(source+'\n# unrelated mutation\n',path),/complete .*S2b1/);
 }
 const native=await read('shared/TLinkSettingMutationNative.mm');
 // Braced numeric rejection and exact decimal comparison must precede the
 // integer assignment; the parser publishes fresh defaults only on success.
 const assertNumberContract=source=>{
  assert.match(source,/NSDecimalNumber decimalNumberWithMantissa:mantissa exponent:exponent isNegative:NO/);
  assert.match(source,/NSDecimalIsNotANumber\(&actual\)\|\|NSDecimalIsNotANumber\(&bound\)/);
  assert.match(source,/order=NSDecimalCompare\(&actual,&bound\)/);
  assert.match(source,/TLinkMutationDecimalOrder\(value,0,0,lo\)&&TLinkMutationDecimalOrder\(value,1,0,hi\)/);
  assert.match(source,/const NSDecimal decimal=\[\(NSDecimalNumber \*\)value decimalValue\];\s*if\(NSDecimalIsNotANumber\(&decimal\)\)return false;/);
  assert.match(source,/!TLinkMutationDecimalOrder\(value,1,-6,lo\)\|\|!TLinkMutationDecimalOrder\(value,2,-2,hi\)\|\|lo==NSOrderedAscending\|\|hi==NSOrderedDescending/);
  assert.match(source,/if\(!TLinkMutationNumber\(value,n\)\|\|n<50\|\|n>1000\|\|std::floor\(n\)!=n\)\{\s*return false;\s*\}/);
  assert.match(source,/if\(!TLinkMutationDecimalOrder\(value,integer,0,order\)\|\|order!=NSOrderedSame\)\{\s*return false;\s*\}/);
  assert.match(source,/else if\(\[value compare:@\(integer\)\]!=NSOrderedSame\)\{\s*return false;\s*\}\s*out=integer;\s*return true;/);
  assert.match(source,/TLinkSettingMutation::Request candidate;/);
  assert.match(source,/if\(!candidate\.valid\(\)\)return false;\s*request=candidate;\s*return true;/);
 };
 assertNumberContract(native);
 const gate='static bool TLinkBrightnessMutationQualified(){return false;}';assert.equal(native.split(gate).length,2);
 assert.doesNotMatch(native,/getenv|NSUserDefaults|setVolume|setActive|setCategory|setLowPower|setOrientation|AVAudioSession|NSTimeZone|NSLog\(|posix_spawn|system\(/);
 assert.match(native,/@"productionWriteSupported":@NO/);assert.match(native,/@"jsAPIExposed":@NO,@"rawTaskExposed":@NO/);
 for(const path of ['pccontrol/Task.xm','pccontrol/TLinkautoJSRuntime.mm','stream-app/streamd/POCSocketServer.mm'])assert.doesNotMatch(await read(path),/TLinkRunSettingMutation/);
 const strip=s=>s.replace(/^\s*#(?:import|include).*\n/gm,'');
 const measured=strip(native).replace(gate,'static bool TLinkBrightnessMutationQualified(){return fixtureMutationQualified();}')
  .replaceAll('TLinkBrightnessMutationBackend','FixtureBrightnessMutationBackend').replaceAll('TLinkMutationProviderFault','FixtureMutationProviderFault')
  .replaceAll('TLinkMutationScreen','FixtureMutationScreen').replaceAll('TLinkSettingMutationCapabilities','FixtureSettingMutationCapabilities')
  .replaceAll('TLinkRunSettingMutation','FixtureRunSettingMutation');
 assert.equal((measured.match(/fixtureMutationQualified\(\)/g)||[]).length,1);
 assertNumberContract(measured);
 await writeFile(join(temp,'SettingMutationUnderTest.inc'),measured);
 if(process.platform==='darwin'){
  const executable=join(temp,'native');run(compiler,['-std=c++14','-Wall','-Wextra','-Werror','-Wno-unused-function','-UNDEBUG','-fobjc-arc','-fobjc-arc-exceptions','-fsanitize=address,undefined','-fno-sanitize-recover=all','-fno-omit-frame-pointer','-framework','Foundation','-framework','CoreFoundation','-I',temp,join(root,'test/setting-mutation-runtime-test.mm'),join(root,'shared/TLinkSettingMutationNative.mm'),'-o',executable]);run(executable,[]);
 }else console.log('S2b1 exact production-denial/Foundation candidate fixture NOT RUN on this host; native JS/task activation and Apple/device qualification remain outstanding. Production gate stays false.');
}finally{assert.equal(dirname(temp),tempRoot);assert.ok(basename(temp).startsWith('tlink-mutation-'));await rm(temp,{recursive:true,force:true,maxRetries:5,retryDelay:100});}
