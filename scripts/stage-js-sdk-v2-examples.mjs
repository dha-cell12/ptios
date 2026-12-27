import assert from 'node:assert/strict';
import {stageSuite, verifySuite, targets, stageTargets} from './lib/js-sdk-v2-examples.mjs';
import {verifyCompiledInventory} from './lib/js-sdk-v2-example-inventory.mjs';

const [mode, target, rootFlag, packageRoot, ...extra] = process.argv.slice(2);
assert.ok(['--stage','--verify'].includes(mode) && targets.includes(target) && rootFlag==='--root' &&
  packageRoot && !extra.length && (mode!=='--stage'||stageTargets.includes(target)),
  'Usage: stage-js-sdk-v2-examples.mjs --stage root-stage|troll-app --root BUILD_ROOT or --verify TARGET --root PACKAGE_ROOT');
await verifyCompiledInventory();
const {bundleCount,fileCount,totalBytes,sha256} = await (mode==='--stage'?stageSuite:verifySuite)(packageRoot,target);
console.log('SDK v2 example package ' + mode.slice(2) + ' ' + target + ': ' + bundleCount + ' bundles, ' +
  fileCount + ' files, ' + totalBytes + ' bytes, inventory SHA-256 ' + sha256 +
  ' (byte equality only; runtime/device not qualified).');
