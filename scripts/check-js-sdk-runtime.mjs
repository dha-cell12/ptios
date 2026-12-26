import {spawnSync} from 'node:child_process';
import {mkdtemp, rm} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {basename, join, resolve} from 'node:path';
import {root} from './lib/js-sdk-v2-contract.mjs';

function run(command, args, allowMissing = false) {
  const result = spawnSync(command, args, {cwd: root, encoding: 'utf8', timeout: 120000});
  if (allowMissing && result.error?.code === 'ENOENT') return false;
  if (result.stdout) process.stdout.write(result.stdout);
  if (result.stderr) process.stderr.write(result.stderr);
  if (result.error) throw result.error;
  if (result.status !== 0) throw new Error(`${command} failed (${result.status ?? result.signal})`);
  return true;
}
run(process.execPath, ['scripts/generate-js-sdk-v2-sources.mjs', '--check']);
run(process.execPath, ['test/js-sdk-v2-contract-test.mjs']);
run(process.execPath, ['test/js-sdk-v2-module-test.mjs']);
run(process.execPath, ['test/js-sdk-v2-bootstrap-test.mjs']);
run(process.execPath, ['test/js-sdk-v2-adoption-test.mjs']);
const requireApple=process.argv.includes('--require-apple');
const requireNative=process.argv.includes('--require-native');
if(process.argv.slice(2).some(arg=>!['--require-apple','--require-native'].includes(arg)))throw new Error('Usage: check-js-sdk-runtime.mjs [--require-apple] [--require-native]');
if(requireApple && process.platform!=='darwin')throw new Error('SDK v2 Q1 NOT RUN: --require-apple requires macOS/Foundation/JavaScriptCore');
const temp = await mkdtemp(join(tmpdir(), 'ptios-js-sdk-v2-'));
try {
  const apple=process.platform==='darwin', windows=process.platform==='win32';
  const compiler=process.env.CXX || (apple?'xcrun':windows?'cl':'clang++');
  const msvc=/^(cl|cl\.exe)$/i.test(basename(compiler));
  const touchCore=join(temp,windows?'touch-core.exe':'touch-core');
  const source=resolve(root,'test/js-sdk-v2-touch-core-test.cpp');
  const coreArgs=msvc?['/nologo','/std:c++14','/W4','/WX','/EHsc',source,`/Fe${touchCore}`,`/Fo${join(temp,'touch-core.obj')}`]:
    [...(apple&&!process.env.CXX?['clang++']:[]),'-std=c++14','-Wall','-Wextra','-Werror',
      '-fsanitize=address,undefined','-fno-omit-frame-pointer',source,'-o',touchCore];
  const compiled=run(compiler,coreArgs,!apple&&!requireNative&&!process.env.CXX);
  if(compiled)run(touchCore,[]);
  else console.log(`SDK v2 native C++ touch fixture SKIP: ${compiler} not found. Use CXX or --require-native to require compilation; no native PASS claimed.`);
  if(!apple){
    console.log('SDK v2 JavaScript/source Q0 PASS. Q1 Foundation/JSCore fixtures SKIP: require macOS/Xcode.');
  }else{
    const binary = join(temp, 'bundle-test');
    run('xcrun', ['clang++', '-std=c++14', '-fobjc-arc', '-fobjc-arc-exceptions', '-Wall', '-Wextra', '-Werror',
      '-Wno-nullability-completeness', '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
      '-framework', 'Foundation', '-framework', 'CoreFoundation', '-framework', 'JavaScriptCore',
      resolve(root, 'shared/jsruntime/TLinkJSManifest.mm'), resolve(root, 'shared/jsruntime/TLinkJSSDKBootstrap.mm'),
      resolve(root, 'test/js-sdk-v2-bundle-test.mm'), '-o', binary]);
    run(binary, []);
    const touchRuntime=join(temp,'touch-runtime');
    run('xcrun',['clang++','-std=c++14','-fobjc-arc','-fobjc-arc-exceptions','-Wall','-Wextra','-Werror',
      '-Wno-nullability-completeness','-fsanitize=address,undefined','-fno-omit-frame-pointer',
      '-framework','Foundation','-framework','CoreFoundation','-framework','JavaScriptCore',
      resolve(root,'shared/jsruntime/TLinkJSManifest.mm'),resolve(root,'shared/jsruntime/TLinkJSSDKBootstrap.mm'),
      resolve(root,'test/js-sdk-v2-touch-runtime-test.mm'),'-o',touchRuntime]);
    run(touchRuntime,[]);
  }
} finally { await rm(temp, {recursive: true, force: true}); }
console.log('S1 routes are wired; S2 typed touch components are gated. No production driver/RPC expansion or physical touch qualification is claimed; S2 exit and S3-S5 remain outstanding.');
