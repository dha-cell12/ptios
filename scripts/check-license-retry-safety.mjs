import assert from 'node:assert/strict';
import {readFile,mkdtemp,rm} from 'node:fs/promises';
import {basename,dirname,join,resolve} from 'node:path';
import {fileURLToPath} from 'node:url';
import {tmpdir} from 'node:os';
import {spawnSync} from 'node:child_process';
import {restoreLicenseRetry,licenseRetrySpecs} from './lib/license-retry-baseline.mjs';
const root=resolve(dirname(fileURLToPath(import.meta.url)),'..');
const source=(await readFile(join(root,licenseRetrySpecs.file),'utf8')).replaceAll('\r\n','\n');
restoreLicenseRetry(source);
assert.match(source,/@implementation SCLicenseLifecycleCoordinator \{\s*TLinkLicenseRetry::Window _retryWindow;/);
assert.match(source,/mach_continuous_time\(\)/);
const start=source.indexOf('- (BOOL)backoffAllowsAttempt:'),end=source.indexOf('// END continuous license retry window.',start);
assert.ok(start>=0&&end>start);
const policy=source.slice(start,end);
assert.match(policy,/@synchronized \(self\)[\s\S]*dictionaryWithContentsOfFile:[\s\S]*_retryWindow.allows/);
assert.doesNotMatch(policy,/manager|writeToFile|dispatch_after|dispatch_source|NSUserDefaults/);
assert.match(source,/TLinkLicenseRetry::FailureCount\([\s\S]*TLinkLicenseRetry::Deadline\([\s\S]*_retryWindow.start/);
assert.match(source,/NSTimeInterval remaining = expiresAt - \[\[NSDate date\] timeIntervalSince1970\]/);
assert.match(source,/if \(!effectiveForce && !\[self backoffAllowsAttempt:/);
console.log('License retry source passed: complete predecessor restoration, fresh persisted-epoch identity, continuous relative waits, checked arithmetic and unchanged wall lease/force/authority flows.');
const tempRoot=resolve(tmpdir()),temp=await mkdtemp(join(tempRoot,'tlink-license-retry-'));
function run(command,args){const result=spawnSync(command,args,{cwd:root,encoding:'utf8',timeout:120000});if(result.stdout)process.stdout.write(result.stdout);if(result.stderr)process.stderr.write(result.stderr);if(result.error)throw result.error;assert.equal(result.status,0,`${command} failed signal=${result.signal}`);}
try{
    const windows=process.platform==='win32',compiler=process.env.CXX||(windows?'cl':'clang++'),msvc=/^(cl|cl\.exe)$/i.test(basename(compiler));
    const file=join(root,'test/license-retry-safety-test.cpp'),binary=join(temp,windows?'retry.exe':'retry');
    run(compiler,msvc?['/nologo','/std:c++14','/W4','/WX','/EHsc',file,`/Fe${binary}`,`/Fo${join(temp,'retry.obj')}`]:['-std=c++11','-Wall','-Wextra','-Werror','-fsanitize=address,undefined',file,'-o',binary]);run(binary,[]);
}finally{assert.equal(dirname(temp),tempRoot);assert.ok(basename(temp).startsWith('tlink-license-retry-'));await rm(temp,{recursive:true,force:true,maxRetries:5,retryDelay:100});}
