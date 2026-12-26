import {spawnSync} from 'node:child_process';
import {mkdtemp, rm} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {join, resolve} from 'node:path';
import {root} from './lib/js-sdk-v2-contract.mjs';

function run(command, args) {
  const result = spawnSync(command, args, {cwd: root, encoding: 'utf8', timeout: 120000});
  if (result.stdout) process.stdout.write(result.stdout);
  if (result.stderr) process.stderr.write(result.stderr);
  if (result.error) throw result.error;
  if (result.status !== 0) throw new Error(`${command} failed (${result.status ?? result.signal})`);
}
run(process.execPath, ['scripts/generate-js-sdk-v2-sources.mjs', '--check']);
run(process.execPath, ['test/js-sdk-v2-contract-test.mjs']);
run(process.execPath, ['test/js-sdk-v2-module-test.mjs']);
if (process.platform !== 'darwin') {
  console.log('SDK v2 Q0 PASS. Q1 Foundation/JSCore component test SKIP: requires macOS/Xcode.');
} else {
  const temp = await mkdtemp(join(tmpdir(), 'ptios-js-sdk-v2-'));
  try {
    const binary = join(temp, 'bundle-test');
    run('xcrun', ['clang++', '-std=c++14', '-fobjc-arc', '-fobjc-arc-exceptions', '-Wall', '-Wextra', '-Werror',
      '-Wno-nullability-completeness', '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
      '-framework', 'Foundation', '-framework', 'CoreFoundation', '-framework', 'JavaScriptCore',
      resolve(root, 'shared/jsruntime/TLinkJSManifest.mm'), resolve(root, 'test/js-sdk-v2-bundle-test.mm'), '-o', binary]);
    run(binary, []);
  } finally { await rm(temp, {recursive: true, force: true}); }
}
console.log('S1 runner integration and Q2/Q3 package/device qualification remain outstanding. No runtime activation by this gate.');
