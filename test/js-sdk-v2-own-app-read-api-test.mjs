import assert from 'node:assert/strict';
import vm from 'node:vm';
import {readFileSync} from 'node:fs';
const context=vm.createContext({});
const factory=vm.runInContext(readFileSync(new URL('../shared/jsruntime/TLinkJSOwnAppUI.js',import.meta.url),'utf8'),context);
const calls=[];const api=factory((...args)=>{calls.push(args);return 421;});
assert(Object.isFrozen(api)&&Object.isFrozen(api.ui)&&Object.isFrozen(api.observe));
assert.deepEqual(Object.keys(api.ui).sort(),['at','find','snapshot']);
assert.deepEqual(Object.keys(api.observe).sort(),['element','elementGone']);
assert.equal(vm.runInContext('typeof device',context),'undefined');
assert.equal(api.ui.snapshot(),421);assert.deepEqual(calls.pop(),[1,0,0,0]);
for(const [i,role] of ['element','button','link','image','heading','adjustable','search_field','text'].entries()){
  for(const [fn,op] of [[api.ui.find,2],[api.observe.element,4],[api.observe.elementGone,5]]){
    assert.equal(fn(role),421);assert.deepEqual(calls.pop(),[op,i+1,0,0]);
  }
}
const rejected=(v)=>{assert.equal(v.ok,false);assert.equal(v.code,'invalid_argument');assert.equal(v.retryable,false);};
const trap={valueOf(){throw Error('no coercion');},toString(){throw Error('no conversion');}};
for(const v of [trap,'toString','__proto__','',2,new String('text'),false,null,undefined])rejected(api.ui.find(v));
for(const xy of [[NaN,0],[0,Infinity],[0,16384],[-1,0],[trap,0],[3],[3,0,0],['0',2]])rejected(api.ui.at(...xy));
rejected(api.ui.snapshot(0));rejected(api.observe.element('button',0));assert.equal(calls.length,0);
assert.equal(api.ui.at(16383.5,0),421);assert.deepEqual(calls.pop(),[3,0,16383.5,0]);
console.log('Own-app JS read facade: fixed primitive ABI, no coercion, exact arity/bounds, no product UI or write route PASS.');
