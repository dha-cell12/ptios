import assert from 'node:assert/strict';
import vm from 'node:vm';
import {readSource} from '../scripts/lib/js-sdk-v2-contract.mjs';

const source = await readSource('shared/jsruntime/TLinkJSModuleLoader.js');
const fixture = {
  'main.js': "var workflow = require('./lib/workflow'); module.exports = workflow;",
  'lib/workflow.js': "var config = require('./config.json'); exports.message = config.message; exports.deferred = function(){return require('./utils');};",
  'lib/config.json': JSON.stringify({message: 'Tiếng Việt 👩🏽‍💻'}),
  'lib/utils.js': 'module.exports = {answer: 42};',
  'cycle/a.js': "exports.a = 'A'; exports.other = require('./b').b;",
  'cycle/b.js': "exports.b = 'B'; exports.other = require('./a').a;",
  'counter.js': "device.calls++; module.exports = {value: device.calls};",
  'broken.js': 'throw new Error("broken module");',
  'broken.json': '{broken}',
  'package/index.js': 'module.exports = 7;',
  'constructor.js': 'module.exports = 8;',
};
function create(files = fixture, entry = 'main.js') {
  const context = vm.createContext({});
  const factory = vm.runInContext(source, context);
  const calls = [], device = {calls: 0};
  const loader = factory(path => {
    calls.push(path);
    return Object.hasOwn(files, path) ? {ok: true, id: path, source: files[path]} : {ok: false, code: 'not_found'};
  }, entry, device);
  return {loader, calls, device, context};
}
const first = create();
const main = first.loader.run();
assert.equal(main.message, 'Tiếng Việt 👩🏽‍💻');
assert.equal(main.deferred().answer, 42, 'Captured require keeps module-relative base after main returns');
assert.equal(first.loader.require('./lib/../counter').value, 1);
assert.equal(first.loader.require('counter.js').value, 1);
assert.equal(first.calls.filter(path => path === 'counter.js').length, 1, 'Cache lookup precedes descriptor I/O');
assert.equal(first.loader.require('./package'), 7);
assert.equal(first.loader.require('./constructor'), 8, 'Module IDs cannot collide with Object prototype');
assert.equal(first.loader.require('./cycle/a').other, 'B');
assert.equal(first.loader.require('./cycle/b').other, 'A');
assert.equal(first.context.device, undefined, 'Factory parameters are not privileged globals');
assert.equal(first.context.require, undefined, 'Native installer chooses the only exported require');

for (const path of ['../outside', '../../x', '/absolute', 'https://example.com/x.js', 'C:/x.js',
  'lib\\utils', 'x\0.js', 'x\n.js', 'x.py', '', '.', 'lib/../../x']) {
  const before = first.calls.length;
  assert.throws(() => first.loader.require(path));
  assert.equal(first.calls.length, before, `Reject ${JSON.stringify(path)} before calling native reader`);
}
for (const name of ['broken.js', 'broken.json']) {
  assert.throws(() => first.loader.require(name));
  assert.throws(() => first.loader.require(name), 'Failed modules are evicted, never returned as successful cached exports');
}
const second = create();
assert.equal(second.loader.require('counter').value, 1, 'Each run gets a fresh module cache');
assert.equal(first.device.calls, 1);
const deniedCalls = [];
const deniedFactory = vm.runInNewContext(source, {});
const denied = deniedFactory(path => {deniedCalls.push(path); return {ok: false, code: 'invalid_argument', error: 'symlink refused'};}, 'main.js', {});
assert.throws(() => denied.require('module'), /symlink refused/);
assert.deepEqual(deniedCalls, ['module.js'], 'Reader failures must not silently fall through to a different module');
assert.throws(() => create({'main.js': 'x'.repeat(524289)}).loader.run(), /budget/);
const many = Object.fromEntries(Array.from({length: 129}, (_, index) => [`f${index}.js`, 'module.exports=1;']));
const budgeted = create(many);
for (let index = 0; index < 128; ++index) budgeted.loader.require(`f${index}`);
assert.throws(() => budgeted.loader.require('f128'), /budget/);
console.log('SDK v2 ES5 module loader behavior PASS (Node; Apple JSCore not claimed).');
