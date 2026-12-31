import assert from 'node:assert/strict';
import vm from 'node:vm';
import {parseRegistry, validateRegistry, extractBindings, validateMapping, readSource} from '../scripts/lib/js-sdk-v2-contract.mjs';

// Portable regression for the Apple Objective-C++ ADL collision with UIReady::failure.
const selectorBinding=await readSource('shared/jsruntime/TLinkJSUISelectorCompatBindings.h');
const selectorNative=selectorBinding.slice(selectorBinding.indexOf('inline Result findNative('),selectorBinding.indexOf('inline NSDictionary *box('));
assert.equal([...selectorNative.matchAll(/return ::TLinkJSSDK::UISelectorCompat::selectorFailure\(/g)].length,3);
assert.match(selectorNative,/return find\(snapshot,expected,endpoint,plan,descriptors,nativeMatcher\(plan\),stop,clock\);/);
assert.match(selectorBinding,/struct NativeMatcher[\s\S]*TLinkAXSelectorPlan::Text text,identifier;/);
assert.doesNotMatch(selectorNative,/\breturn\s+failure\s*\(/);

// A standalone Apple executable cannot depend on a weak undefined AX symbol.
// Only production images that compile both the SDK and AX source may link it.
const gateBinding=await readSource('shared/jsruntime/TLinkJSDeferredReadinessBindings.h');
assert.doesNotMatch(gateBinding,/weak_import|dlsym|dlopen/);
assert.equal([...gateBinding.matchAll(/#if defined\(TLINK_SDK_AX_EXISTING_READ_LANE\) && TLINK_SDK_AX_EXISTING_READ_LANE == 1/g)].length,2);
assert.match(gateBinding,/FOUNDATION_EXPORT NSDictionary \*TLinkAXInspectExistingReadLane\(void\);/);
for(const [path,target,linked] of [['pccontrol/Makefile','pccontrol',true],['stream-app/streamd/Makefile','streamd',true],['tlinkauto-jsd/Makefile','tlinkauto-jsd',false]]){
  const make=await readSource(path);
  assert.ok(make.includes('TLinkJSSDKBootstrap.mm'),target+' shared bootstrap');
  assert.equal(make.includes('TLinkAccessibilityTree.mm'),linked,target+' AX object');
  assert.equal(make.includes('-DTLINK_SDK_AX_EXISTING_READ_LANE=1'),linked,target+' exact strong-link selection');
}
const sdkChecker=await readSource('scripts/check-js-sdk-runtime.mjs');
assert.match(sdkChecker,/for\(const linked of \[false,true\]\)/);
assert.match(sdkChecker,/linked\?\['-DTLINK_SDK_AX_EXISTING_READ_LANE=1'\]:\[\]/);
const unavailableSpec=JSON.parse(await readSource('test/fixtures/js-sdk-v2-unavailable-capabilities.json'));
assert.deepEqual(unavailableSpec.blocked.find(row=>row.capability==='ui.snapshot').readiness.legacyReadLane,
  {schema:'ui_existing_read_lane_v1',probeAvailable:false,activationPerformed:false,metadataRead:false,authorizationVerified:false,privacyClassifierVerified:false});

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
for(const id of [101,102]){
  const index=operations.findIndex(row=>row.id===id),frozen=baseline.contractOperations.find(row=>row.id===id);
  assert.equal(frozen.deadlineMs,5000);assert.equal(frozen.value,'queued');
  assert.deepEqual(operations[index],{...frozen,deadlineMs:30000,value:'user_response'});
  for(const patch of [{deadlineMs:5000},{deadlineMs:30001},{value:'queued'},{permission:'none'},{owner:'handle'},{arguments:'raw'}]){
    const changed=copy(operations);Object.assign(changed[index],patch);
    assert.throws(()=>validateMapping(baseline,changed,baseline.nativeMethods),/Frozen operation/);
  }
  const tampered=copy(baseline);tampered.contractOperations.find(row=>row.id===id).deadlineMs=30000;
  assert.throws(()=>validateMapping(tampered,operations,baseline.nativeMethods),/Frozen P5b modal baseline/);
}
for(const id of [88,89]){
  const index=operations.findIndex(row=>row.id===id);assert(index>=0);
  for(const patch of [{profile:'rich'},{permission:'bundle-write'},{owner:'run'===operations[index].owner?'handle':'run'},{value:'raw'},{deadlineMs:5001}]){
    const changed=copy(operations);Object.assign(changed[index],patch);
    assert.throws(()=>validateMapping(baseline,changed,baseline.nativeMethods),/P5d metadata operation changed/);
  }
}
for(const id of [25,41,94]){
  const index=operations.findIndex(row=>row.id===id);assert(index>=0);
  for(const patch of [{permission:'bundle-write'},{owner:operations[index].owner==='run'?'handle':'run'},{value:'raw'},{deadlineMs:5001}]){
    const changed=copy(operations);Object.assign(changed[index],patch);
    assert.throws(()=>validateMapping(baseline,changed,baseline.nativeMethods),/P3b operation extension changed/);
  }
}
for(const id of [95,96]){
  const index=operations.findIndex(row=>row.id===id);assert(index>=0);
  for(const patch of [{permission:'bundle-write'},{owner:operations[index].owner==='run'?'handle':'run'},{value:'raw'},{deadlineMs:5001}]){
    const changed=copy(operations);Object.assign(changed[index],patch);
    assert.throws(()=>validateMapping(baseline,changed,baseline.nativeMethods),/Managed storage operation extension changed/);
  }
}
const missingStat=operations.filter(row=>row.id!==88);
assert.throws(()=>validateMapping(baseline,missingStat,baseline.nativeMethods),/registry expansion/);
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
const pixel = (x,y) => ({x,y,space:'touch-pixels'});
for (const durationMs of [1, 10, 20, 21, 100, 300, 1000, 60000]) {
  for (const kind of ['tap', 'longPress']) {
    const result = args.touch(kind, {x:0.125,y:0.75,space:'normalized',durationMs});
    assert.equal(result.ok, true); assert.equal(result.value.durationMs, durationMs);
    assert.equal(result.value.x, 0.125, 'V2 must preserve normalized precision until the native conversion');
    assert.equal(result.value.space,'normalized');
    const exact = args.touch(kind, {...pixel(12,40),durationMs});
    assert.equal(exact.ok,true);assert.equal(exact.value.x,12);assert.equal(exact.value.space,'touch-pixels');
  }
  const swipe = args.touch('swipe', {from:pixel(1,2),to:pixel(4,8),durationMs});
  assert.equal(swipe.value.durationMs, durationMs);
  assert.equal(swipe.value.to.space,'touch-pixels');
}
for (const value of [NaN, Infinity, -Infinity, -1, '20', true, null, undefined, 0, 60001, 1e300, 1.5]) {
  assert.equal(args.touch('longPress', {...pixel(1,2),durationMs:value}).code, 'invalid_argument');
}
for (const value of [NaN, Infinity, -1, '0', false, null, undefined, 2147483648, 12.125]) {
  assert.equal(args.touch('tap', pixel(value,1)).ok,false);
}
for (const value of [1,-0.1,NaN,Infinity]) {
  assert.equal(args.touch('tap',{x:value,y:0.5,space:'normalized'}).code,'invalid_argument');
  assert.equal(args.touch('tap',{x:0.5,y:value,space:'normalized'}).code,'invalid_argument');
}
assert.equal(args.touch('tap',{...pixel(1,2),duration:1}).ok,false,'No legacy timing key');
assert.equal(args.touch('tap',{x:1,y:2}).code,'invalid_argument','No implicit coordinate space');
assert.equal(args.touch('tap',{x:1,y:2,space:'unknown'}).code,'invalid_argument');
for(const space of ['ui-points','native-pixels','render-pixels','frame-pixels']){
  const result=args.touch('tap',{x:1,y:2,space});
  assert.equal(result.ok,true);assert.equal(result.value.space,space,'Preparation never relabels unsupported provenance; native alone checks transform proof');
}
assert.equal(args.touch('longPress',pixel(1,2)).ok,false,'Long press requires explicit durationMs');
assert.equal(args.touch('tap',pixel(1,2)).value.durationMs,50);
let getterCalls = 0;
assert.equal(args.touch('tap',{get x(){getterCalls++;return 1;},y:2,space:'touch-pixels'}).ok,false);
assert.equal(args.touch('tap',{x:1,y:2,get space(){getterCalls++;return 'touch-pixels';}}).ok,false);
assert.equal(args.touch('tap',Object.create(pixel(1,2))).ok,false,'Coordinates must be own data properties');
assert.equal(args.batch([{get type(){getterCalls++;return 'tap';},...pixel(1,2)}]).ok,false);
assert.equal(getterCalls,0,'Argument preparation never evaluates accessors');

const commands = [{type:'tap',...pixel(1,2)},
  {type:'gesture',points:[pixel(1,2),pixel(3,4)],durationMs:20}];
assert.equal(args.batch(commands).ok,true);
const plan=args.batch(commands).value;
commands[1].points[0].x=999;
commands[1].points[0].space='normalized';
assert.equal(plan[1].points[0].x,1,'Prepared plans own a snapshot of input');
assert.equal(plan[1].points[0].space,'touch-pixels','Prepared plan owns provenance too');
commands[1].points[0]=pixel(999,2);
assert.equal(args.batch([...commands,{type:'swipe',from:pixel(1,1),to:pixel(2,2),durationMs:NaN}]).ok,false,
  'Invalid late command rejects complete preparation');
assert.equal(args.batch([...commands,{type:'tap',x:1,y:2}]).code,'invalid_argument','Missing late provenance rejects entire preparation');
for(const value of [[],['620;;0'],[{type:'raw',task:62}],Array(257).fill(commands[0]),
  Array(6).fill({type:'tap',...pixel(1,1),durationMs:60000})])assert.equal(args.batch(value).ok,false);
assert.equal(args.touch('gesture',{points:[pixel(1,1)],durationMs:20}).ok,false);
assert.equal(args.touch('gesture',{points:Array(513).fill(pixel(1,1)),durationMs:20}).ok,false);
assert.equal(args.touch('gesture',{points:[pixel(1,1),pixel(2,2)],durationMs:20,finger:10}).ok,false);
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
