import assert from 'node:assert/strict';
import {readFile,mkdtemp,rm} from 'node:fs/promises';
import {basename,dirname,join,resolve} from 'node:path';
import {tmpdir} from 'node:os';
import {fileURLToPath} from 'node:url';
import {spawnSync} from 'node:child_process';
const root=resolve(dirname(fileURLToPath(import.meta.url)),'..');
const source=await readFile(join(root,'test-host/main.mm'),'utf8');
assert.doesNotMatch(source,/dlopen|dlsym|posix_spawn|CFMessagePort|socket\(|NSURLSession|AVFoundation|Photos\.h|entitlements/,
  'TestHost uses its own UIKit/AX state and public self-process metrics only');
const tempRoot=resolve(tmpdir()),temp=await mkdtemp(join(tempRoot,'tlink-testhost-'));
function run(command,args){
  const result=spawnSync(command,args,{cwd:root,encoding:'utf8',timeout:120000});
  if(result.stdout)process.stdout.write(result.stdout);if(result.stderr)process.stderr.write(result.stderr);
  if(result.error)throw result.error;assert.equal(result.status,0,`${command} failed signal=${result.signal}`);
}
try{
  const windows=process.platform==='win32',compiler=process.env.CXX||(windows?'cl':'clang++');
  const binary=join(temp,windows?'state.exe':'state'),file=join(root,'test/testhost-state-test.cpp');
  run(compiler,/^(cl|cl\.exe)$/i.test(basename(compiler))?
    ['/nologo','/std:c++14','/W4','/WX','/EHsc',file,`/Fe${binary}`,`/Fo${join(temp,'state.obj')}`]:
    ['-std=c++14','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-fno-omit-frame-pointer',file,'-o',binary]);
  run(binary,[]);
  run(process.env.PYTHON||(windows?'python':'python3'),['-m','unittest','discover','-s','test','-p','test_testhost_qualification.py','-v']);
  run(process.env.PYTHON||(windows?'python':'python3'),['-m','unittest','discover','-s','test','-p','test_testhost_evidence.py','-v']);
  run(process.execPath,['test/testhost-smart-wait-test.mjs']);
  run(process.execPath,['test/js-sdk-v2-testhost-observations-test.mjs']);
  run(process.execPath,['test/js-sdk-v2-unavailable-capabilities-test.mjs']);
  console.log('TestHost Q0 passed. Apple app compilation/package and all real-device qualification are NOT RUN by this checker.');
}finally{
  assert.equal(dirname(temp),tempRoot);assert.ok(basename(temp).startsWith('tlink-testhost-'));
  await rm(temp,{recursive:true,force:true,maxRetries:5,retryDelay:100});
}
