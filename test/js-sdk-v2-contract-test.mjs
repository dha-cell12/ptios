import assert from 'node:assert/strict';
import vm from 'node:vm';
import {parseRegistry, validateRegistry, extractBindings, validateMapping, readSource} from '../scripts/lib/js-sdk-v2-contract.mjs';

const registrySource = await readSource('shared/jsruntime/TLinkJSContract.def');
const operations = parseRegistry(registrySource);
const copy = value => JSON.parse(JSON.stringify(value));
assert.throws(() => parseRegistry(`${registrySource}\nTLINK_JS_OP(broken)`), /Malformed/);
for (const key of ['id', 'name', 'symbol']) {
  const duplicate = copy(operations); duplicate[1][key] = duplicate[0][key];
  assert.throws(() => validateRegistry(duplicate), /Duplicate/);
}
for (const patch of [{deadlineMs: 0}, {deadlineMs: 300001}, {owner: 'global'}, {permission: 'admin'},
  {name: 'task'}, {name: 'frame.releaseAllFrames'}, {profile: 'privileged'}]) {
  const invalid = copy(operations); Object.assign(invalid[0], patch);
  assert.throws(() => validateRegistry(invalid));
}
assert.deepEqual(extractBindings('rootfull', '@protocol TLinkautoDeviceJSExport <JSExport>\n' +
  'JSExportAs(canonical,\n- (void)nativeSelector:(id)arg\n);\n- (id)plain;\n@end'), ['canonical', 'plain']);
assert.throws(() => extractBindings('trollstore', 'device[@"tap"] = call;'), /boundary/);

const baseline = JSON.parse(await readSource('test/js-sdk-v2-baseline.json'));
for (const patch of [{id: 65500}, {capability: 'admin.raw'}, {profile: 'extension'}, {deadlineMs: 2}]) {
  const changed = copy(operations); Object.assign(changed[0], patch);
  assert.throws(() => validateMapping(baseline, changed, baseline.nativeMethods), /Frozen operation/);
}
for (const mutate of [value => value.methods.pop(), value => value.methods.push(value.methods[0]),
  value => value.methods[0].destinations.push('admin.rawTask'), value => value.methods[0].retirementAuthorized = true,
  value => value.methods[0].runtimes = [], value => value.retainedInterfaces = [],
  value => value.internalJavaScriptConsumers = [], value => value.deviceVerified = true,
  value => value.protectedBoundaries = [], value => value.contractOperations = [],
  value => value.methods[0].bindingEvidence[0].runtime = 'unknown']) {
  const invalid = copy(baseline); mutate(invalid);
  assert.throws(() => validateMapping(invalid, operations, baseline.nativeMethods));
}

// Execute the same ES5 argument source in an isolated context, with no provider.
const source = await readSource('shared/jsruntime/TLinkJSArguments.js');
const context = vm.createContext({});
vm.runInContext(source, context);
const args = context.__TLinkJSArguments;
for (const durationMs of [1, 10, 20, 21, 100, 300, 1000, 60000]) {
  for (const kind of ['tap', 'longPress']) {
    const result = args.touch(kind, {x: 12.125, y: 40.75, durationMs});
    assert.equal(result.ok, true); assert.equal(result.value.durationMs, durationMs);
    assert.equal(result.value.x, 12.125, 'V2 must not round or stringify coordinates');
  }
  const swipe = args.touch('swipe', {from: {x: 1, y: 2}, to: {x: 4, y: 8}, durationMs});
  assert.equal(swipe.value.durationMs, durationMs);
}
for (const value of [NaN, Infinity, -Infinity, -1, '20', true, null, undefined, 0, 60001, 1e300, 1.5]) {
  assert.equal(args.touch('longPress', {x: 1, y: 2, durationMs: value}).code, 'invalid_argument');
}
for (const value of [NaN, Infinity, -1, '0', false, null, undefined, 2147483648]) {
  assert.equal(args.touch('tap', {x: value, y: 1}).ok, false);
}
assert.equal(args.touch('tap', {x: 1, y: 2, duration: 1}).ok, false, 'No legacy timing key');
assert.equal(args.touch('tap', {x: 1, y: 2, space: 'ui-points'}).ok, false, 'No inferred coordinate mapping');
assert.equal(args.touch('longPress', {x: 1, y: 2}).ok, false, 'Long press requires explicit durationMs');
assert.equal(args.touch('tap', {x: 1, y: 2}).value.durationMs, 50);
let getterCalls = 0;
assert.equal(args.touch('tap', {get x(){getterCalls++; return 1;}, y: 2}).ok, false);
assert.equal(args.touch('tap', Object.create({x: 1, y: 2})).ok, false, 'Coordinates must be own data properties');
assert.equal(args.batch([{get type(){getterCalls++; return 'tap';}, x: 1, y: 2}]).ok, false);
assert.equal(getterCalls, 0, 'Argument preparation never evaluates accessors');

const commands = [{type: 'tap', x: 1, y: 2},
  {type: 'gesture', points: [{x: 1, y: 2}, {x: 3, y: 4}], durationMs: 20}];
assert.equal(args.batch(commands).ok, true);
const plan = args.batch(commands).value;
commands[1].points[0].x = 999;
assert.equal(plan[1].points[0].x, 1, 'Prepared plans own a snapshot of their input');
assert.equal(args.batch([...commands, {type: 'swipe', from: {x: 1, y: 1}, to: {x: 2, y: 2}, durationMs: NaN}]).ok, false,
  'Invalid late command rejects the complete preparation');
for (const value of [[], ['620;;0'], [{type: 'raw', task: 62}], Array(257).fill(commands[0]),
  Array(6).fill({type: 'tap', x: 1, y: 1, durationMs: 60000})]) assert.equal(args.batch(value).ok, false);
assert.equal(args.touch('gesture', {points: [{x: 1, y: 1}], durationMs: 20}).ok, false);
assert.equal(args.touch('gesture', {points: Array(513).fill({x: 1, y: 1}), durationMs: 20}).ok, false);
assert.equal(args.touch('gesture', {points: [{x: 1, y: 1}, {x: 2, y: 2}], durationMs: 20, finger: 10}).ok, false);
for (const value of [0, 1, 20, 300000]) assert.equal(args.milliseconds(value).value, value);
for (const value of [-1, NaN, Infinity, '1000', 300001, 0.5]) assert.equal(args.milliseconds(value).ok, false);
assert.equal(args.wait({timeoutMs: 0, intervalMs: 1}).ok, true);
for (const value of [null, {timeout: 1}, {timeoutMs: NaN}, {intervalMs: 0}, {timeoutMs: 300001}])
  assert.equal(args.wait(value).ok, false);
for(const path of ['file.txt','nested/hello.json','tệp.txt','👩🏽‍💻.txt','%2e%2e.txt','a'.repeat(255)])assert.equal(args.storagePath(path).value,path);
for(const path of [undefined,null,0,true,{},[],new String('file.txt'),'','/file.txt','../file.txt','a/../b','a/./b',
  'a//b','a/','a\\b','a:b','a\0b','a\nb','a\u007fb','a\ud800b','a\udc00b','a'.repeat(256),'é'.repeat(128),'a/'.repeat(509)+'x'])
  assert.equal(args.storagePath(path).code,'invalid_argument');
console.log('SDK v2 contract mutation and argument preparation tests PASS.');

assert.equal(args.storagePath(Array(65).fill('x').join('/')).code,'invalid_argument');
assert.equal(args.storagePath(Array(64).fill('x').join('/')).ok,true);

// Strict create-only payload preparation uses valid Unicode and data descriptors.
assert.equal(args.storageText('a\0\ufeffé😀').value,'a\0\ufeffé😀');
assert.equal(args.storageText('x'.repeat(524288)).ok,true);
assert.equal(args.storageText('😀'.repeat(131072)).ok,true);
assert.equal(args.storageText('😀'.repeat(131073)).code,'output_limit');
for(const bad of [null,undefined,1,true,{},new String('x'),'x\ud800','x\udc00'])assert.equal(args.storageText(bad).code,'invalid_argument');
for(const bad of ['.ptios-sdk-stage-a','nested/.PTIOS-SDK-STAGE-ab'])assert.equal(args.storagePath(bad).code,'invalid_argument');
for(const value of [null,true,false,42,-0,'Tiếng Việt\0😀'])assert.deepEqual(JSON.parse(args.storageJSON(value).value),value===0?0:value);
const prepared=vm.runInContext('this.__TLinkJSArguments.storageJSON({a:[1,null,"x"],b:{yes:true}})',context);
assert.deepEqual(JSON.parse(prepared.value),{a:[1,null,'x'],b:{yes:true}});
for(const expression of [
 '({get x(){throw new Error("getter must not run")}})',
 '({toJSON:function(){throw new Error("toJSON must not run")}})',
 'Object.create({inherited:1})',
 'Object.defineProperty({},"hidden",{value:1})',
 'Object.defineProperty([],"0",{get:function(){throw new Error("getter must not run")},enumerable:true})',
 'new Array(2)', 'Object.assign([1],{extra:1})',
 '(function(){var a={};a.self=a;return a;}())', 'new Date()', '({bad:undefined})', '(function(){})',
 '({n:Infinity})', '({s:"\\ud800"})'
])assert.equal(vm.runInContext('this.__TLinkJSArguments.storageJSON('+expression+')',context).code,'invalid_argument',expression);
assert.equal(vm.runInContext('this.__TLinkJSArguments.storageJSON(Array(65537).fill(0))',context).code,'output_limit');
assert.equal(vm.runInContext('this.__TLinkJSArguments.storageJSON(Array(64).fill(0).reduce(function(a){return [a]},0))',context).ok,true);
assert.equal(vm.runInContext('this.__TLinkJSArguments.storageJSON(Array(65).fill(0).reduce(function(a){return [a]},0))',context).code,'output_limit');
assert.equal(args.storageJSON('\0'.repeat(100000)).code,'output_limit','Escaped bytes, not only raw bytes, are bounded');
assert.equal(args.storageJSON('x'.repeat(524286)).ok,true);
assert.equal(args.storageJSON('x'.repeat(524287)).code,'output_limit');
