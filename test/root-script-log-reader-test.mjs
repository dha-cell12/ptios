import assert from 'node:assert/strict';
import {mkdtemp,rm,realpath,writeFile} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {join,dirname,basename} from 'node:path';
import {spawnSync} from 'node:child_process';
import {root,readSource} from '../scripts/lib/js-sdk-v2-contract.mjs';
const [reader,view,list]=await Promise.all(['TLinkauto/TLinkauto/TLinkScriptLogReader.h','TLinkauto/TLinkauto/LogViewController.m','TLinkauto/TLinkauto/ScriptListViewController.m'].map(readSource));
assert.match(reader,/run-history\/index.json/);assert.match(reader,/_logs\/latest.log/);
assert.match(reader,/O_NOFOLLOW/);assert.match(reader,/O_NONBLOCK/);assert.match(reader,/512 \* 1024/);
assert.match(view,/TLinkScriptLogSnapshot/);assert.match(view,/UIRefreshControl/);
assert.match(list,/logEditorViewController.scriptBundlePath = bundle/);
assert.doesNotMatch(reader+view,/removeItemAtPath|unlink\(|O_WRONLY|O_CREAT|requestTask|executeScript/);
const alert=await readSource('pccontrol/AlertBox.xm');
assert.match(alert,/if \(\[NSThread isMainThread\]\)[\s\S]*dispatch_async\(dispatch_get_global_queue/);
assert.match(alert,/TLinkNativeBudgetScope scope\(budget\)/);
const alertStart=alert.indexOf('void showAlertBox(NSString* title, NSString* content, int dismissTime)');assert.ok(alertStart>=0);
if(process.platform==='darwin'){
    const temp=await mkdtemp(join(tmpdir(),'ptios-log-reader-build-'));
    const run=(args)=>{const r=spawnSync('xcrun',args,{cwd:root,encoding:'utf8',timeout:120000});assert.equal(r.status,0,(r.stdout||'')+(r.stderr||'')+(r.error?.message||''));if(r.stdout)process.stdout.write(r.stdout);};
    try{
        const binary=join(temp,'reader');
        run(['clang++','-std=c++14','-fobjc-arc','-Wall','-Wextra','-Werror','-fsanitize=address,undefined',
            '-framework','Foundation',join(root,'test/root-script-log-reader-runtime-test.mm'),'-o',binary]);
        const result=spawnSync(binary,[],{encoding:'utf8',timeout:20000});assert.equal(result.status,0,(result.stdout||'')+(result.stderr||''));process.stdout.write(result.stdout);
        await writeFile(join(temp,'ScriptAlertUnderTest.inc'),alert.slice(alertStart));
        const alertBinary=join(temp,'error-alert');
        run(['clang++','-std=c++14','-fobjc-arc','-fobjc-arc-exceptions','-Wall','-Wextra','-Werror','-Wno-deprecated-declarations',
            '-fsanitize=address,undefined','-framework','Foundation','-framework','CoreFoundation','-I',temp,
            join(root,'test/script-error-alert-runtime-test.mm'),'-o',alertBinary]);
        const checked=spawnSync(alertBinary,[],{encoding:'utf8',timeout:20000});assert.equal(checked.status,0,(checked.stdout||'')+(checked.stderr||''));process.stdout.write(checked.stdout);
        run(['--sdk','iphoneos','clang','-target','arm64-apple-ios15.0','-fsyntax-only','-fobjc-arc','-Wall','-Wextra','-Werror',join(root,'TLinkauto/TLinkauto/LogViewController.m')]);
    }finally{assert.equal(await realpath(dirname(temp)),await realpath(tmpdir()));assert.ok(basename(temp).startsWith('ptios-log-reader-build-'));await rm(temp,{recursive:true,force:true});}
}else console.log('Root v2 log viewer source wiring PASS; actual Foundation/iPhoneOS checks require Apple CI.');
