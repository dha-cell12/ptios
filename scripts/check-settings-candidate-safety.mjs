import assert from 'node:assert/strict';
import {readFile,mkdtemp,rm} from 'node:fs/promises';
import {basename,dirname,join,resolve} from 'node:path';
import {tmpdir} from 'node:os';
import {fileURLToPath} from 'node:url';
import {spawnSync} from 'node:child_process';
const root=resolve(dirname(fileURLToPath(import.meta.url)),'..'),read=async p=>(await readFile(join(root,p),'utf8')).replaceAll('\r\n','\n');
const tempRoot=resolve(tmpdir()),temp=await mkdtemp(join(tempRoot,'tlink-settings-lab-'));
function run(command,args){const r=spawnSync(command,args,{cwd:root,encoding:'utf8',timeout:240000});if(r.stdout)process.stdout.write(r.stdout);if(r.stderr)process.stderr.write(r.stderr);if(r.error)throw r.error;assert.equal(r.status,0,`${command} signal=${r.signal}`);}
try{
 const windows=process.platform==='win32',compiler=process.env.CXX||(windows?'cl':'clang++'),msvc=/^(cl|cl\.exe)$/i.test(basename(compiler));
 const binary=join(temp,windows?'policy.exe':'policy'),file=join(root,'test/settings-candidate-policy-test.cpp');
 run(compiler,msvc?['/nologo','/std:c++14','/W4','/WX','/EHsc',file,`/Fe${binary}`,`/Fo${join(temp,'policy.obj')}`]:['-std=c++14','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-fno-omit-frame-pointer','-pthread',file,'-o',binary]);run(binary,[]);
 run(process.env.PYTHON||(windows?'python':'python3'),['-m','unittest','discover','-s','test','-p','test_settings_candidate.py','-v']);
 const app=await read('test-host/settings-candidate/main.mm');
 assert.doesNotMatch(app,/setBrightness|setVolume|AVAudioSession|dlopen|dlsym|socket\(|CFMessagePort|NSURLSession|posix_spawn/);
 assert.match(app,/NSDataWritingAtomic/);assert.match(app,/if\(!\[self saveReport\]\)/);assert.match(app,/@"device_verified"\]=@NO/);
 for(const path of ['pccontrol/Makefile','stream-app/streamd/Makefile','test-host/main.mm'])assert.doesNotMatch(await read(path),/TH_SETTINGS_CANDIDATE_APP|THSettingsCandidateRun|settings-candidate\/main/);
 assert.match(await read('shared/TLinkSettingMutationNative.mm'),/static bool TLinkBrightnessMutationQualified\(\)\{return false;\}/);
 console.log('S2b2 UIKit app compilation/package and all device actions NOT RUN by this Q0 checker. Separate explicit TestHost build/qualification required; production write gate remains false.');
}finally{assert.equal(dirname(temp),tempRoot);assert.ok(basename(temp).startsWith('tlink-settings-lab-'));await rm(temp,{recursive:true,force:true,maxRetries:5,retryDelay:100});}
