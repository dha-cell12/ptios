import assert from 'node:assert/strict';
import {readFile,writeFile,mkdtemp,rm} from 'node:fs/promises';
import {dirname,basename,join,resolve} from 'node:path';
import {tmpdir} from 'node:os';
import {fileURLToPath} from 'node:url';
import {spawnSync} from 'node:child_process';
import {restoreTouchProfileFile,touchProfileSpecs} from './lib/touch-profile-baseline.mjs';
import {checkTouchProfileJS} from '../test/touch-profile-js-test.mjs';
const root=resolve(dirname(fileURLToPath(import.meta.url)),'..');
const read=async name=>(await readFile(join(root,name),'utf8')).replaceAll('\r\n','\n');
for(const [kind,spec]of Object.entries(touchProfileSpecs)){
    const source=await read(spec.file);restoreTouchProfileFile(source,kind);
    assert.throws(()=>restoreTouchProfileFile(source+'\n// unrelated\n',kind));
}
const prelude=await read('shared/TLinkTouchProfilePrelude.h');
const match=prelude.match(/R"TLINKPROFILE\(([\s\S]*?)\)TLINKPROFILE"/);assert.ok(match);checkTouchProfileJS(match[1]);
const rootEntry=await read('pccontrol/TouchProfileTask.inc'),trollEntry=await read('stream-app/streamd/TouchProfileTask.inc');
assert.match(rootEntry,/TLinkTouchProfileDecode[\s\S]*TLinkRootfullLicenseTaskAllowed[\s\S]*TLinkTouchProfile::run/);
for(const entry of [rootEntry,trollEntry])assert.match(entry,/@finally \{if\(state.down\)emit\(2,state.last\);\}/);
const server=await read(touchProfileSpecs.troll.file);assert.ok(server.indexOf('return TLinkHandleProfiledTouch(taskType,body)')>server.indexOf('TLinkLicenseFeatureAllowed(feature, &licenseError)'));
console.log('Touch profile source passed: full pre-feature source restoration, original task gates, bounded decode, shared executor and unconditional owned UP.');
const tempRoot=resolve(tmpdir()),temp=await mkdtemp(join(tempRoot,'tlink-touch-profile-'));
function run(command,args){const r=spawnSync(command,args,{cwd:root,encoding:'utf8',timeout:120000});if(r.stdout)process.stdout.write(r.stdout);if(r.stderr)process.stderr.write(r.stderr);if(r.error)throw r.error;assert.equal(r.status,0,`${command} failed signal=${r.signal}`);}
try{
    const win=process.platform==='win32',compiler=process.env.CXX||(win?'cl':'clang++'),msvc=/^(cl|cl\.exe)$/i.test(basename(compiler));
    const file=join(root,'test/touch-profile-safety-test.cpp'),binary=join(temp,win?'profile.exe':'profile');
    run(compiler,msvc?['/nologo','/std:c++14','/W4','/WX','/EHsc',file,`/Fe${binary}`,`/Fo${join(temp,'core.obj')}`]:['-std=c++14','-Wall','-Wextra','-Werror','-fsanitize=address,undefined',file,'-o',binary]);run(binary,[]);
    if(process.platform==='darwin'){
        const runtime=await read(touchProfileSpecs.runtime.file),start=runtime.indexOf('static BOOL TLinkautoJSHelperRPCMethodIsAdmin'),end=runtime.indexOf('@class TLinkautoJSRuntime;',start);
        assert.ok(start>=0&&end>start);await writeFile(join(temp,'ProfileHelperPolicyUnderTest.inc'),runtime.slice(start,end));
        const native=join(temp,'profile-runtime');
        run(compiler,['-std=c++14','-Wall','-Wextra','-Werror','-fobjc-arc','-fsanitize=address,undefined','-framework','Foundation','-framework','JavaScriptCore','-framework','CoreGraphics','-I',temp,join(root,'test/touch-profile-runtime-test.mm'),join(root,'pccontrol/TLinkTaskContext.mm'),join(root,'pccontrol/jsruntime/TLinkJSNativeRequest.mm'),join(root,'shared/TLinkHelperRPCFingerprint.mm'),'-o',native]);run(native,[]);
    }else console.log('Actual JavaScriptCore/native task plan/license/cancellation integration is included for macOS CI; device motion qualification pending.');
}finally{assert.equal(dirname(temp),tempRoot);assert.ok(basename(temp).startsWith('tlink-touch-profile-'));await rm(temp,{recursive:true,force:true,maxRetries:5,retryDelay:100});}
