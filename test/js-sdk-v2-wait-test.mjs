import assert from 'node:assert/strict';
import vm from 'node:vm';
import {readSource} from '../scripts/lib/js-sdk-v2-contract.mjs';

const [source,argsSource]=await Promise.all(['shared/jsruntime/TLinkJSWait.js','shared/jsruntime/TLinkJSArguments.js'].map(readSource));
function rig(enableUI=false){
  const context=vm.createContext({});
  const prepare=vm.runInContext(`(function(){var module={exports:{}};${argsSource};return module.exports;})()`,context);
  const factory=vm.runInContext(source,context);
  const state={now:100,stop:null,sleepCode:null,clockCode:null,clockValue:null,appCode:null,observed:null,sleepHook:null,reads:0,sleeps:[],caps:[],probes:[]};
  const host={stopCode:()=>state.stop,waitClock:()=>state.clockCode?{ok:false,code:state.clockCode}:{ok:true,value:state.clockValue===null?state.now:state.clockValue},
    sleep:ms=>{state.sleeps.push(ms);if(state.sleepHook)state.sleepHook(ms);else state.now+=ms;return state.sleepCode?{ok:false,code:state.sleepCode}:{ok:true};},
    waitAppProbe:(bundleId,mode,deadline)=>{state.reads++;state.probes.push({bundleId,mode,deadline});
      assert.equal(bundleId,'test.fixture');assert.equal(mode,'running');assert(Number.isSafeInteger(deadline)&&deadline>=0);
      return state.appCode?{ok:false,code:state.appCode}:{ok:true,value:state.observed===true};}};
  state.ui=[];state.uiProbes=[];state.admission=null;
  if(enableUI){
    const feature=()=>({apiAvailable:true,backendAvailable:true,authorized:true,readiness:{productionGateOpen:true}});
    host.capabilities={features:{'ui.find':feature(),'wait.element':feature(),'wait.elementGone':feature()}};
    host.info={manifest:{requiredCapabilities:['ui.find','wait.element','wait.elementGone'],optionalCapabilities:[]}};
    host.waitElementProbe=(selector,gone,deadline)=>{
      state.uiProbes.push({selector:JSON.parse(JSON.stringify(selector)),gone,deadline});
      return state.ui.shift()??{ok:true,value:{state:'unknown',complete:false}};
    };
  }
  const api=factory(host,prepare,names=>{state.caps.push(Array.from(names));return state.admission??{ok:true};});
  return {api,state,context,host};
}
{
  const {api,state}=rig();let calls=0;
  const result=api.until(attempt=>{calls++;return attempt===3;},{timeoutMs:1000,intervalMs:100});
  assert.equal(result.ok,true);assert.equal(result.value.attempts,3);assert.equal(result.value.elapsedMs,200);assert.equal(calls,3);
  assert.deepEqual(state.sleeps,[100,100]);assert.equal(result.value.schema,'wait_v2');
}
for(const matched of [true,false]){
  const {api,state}=rig();let calls=0;
  const result=api.until(()=>{calls++;state.now+=10;return matched;},{timeoutMs:0});
  assert.equal(result.ok,matched);assert.equal(result.value.attempts,1);assert.equal(calls,1);assert.deepEqual(state.sleeps,[]);
}
{
  const {api,state}=rig();const result=api.until(()=>false,{timeoutMs:250,intervalMs:100});
  assert.equal(result.code,'timeout');assert.equal(result.value.attempts,3);assert.equal(result.value.elapsedMs,250);
  assert.deepEqual(state.sleeps,[100,100,50],'Final sleep is clipped and no predicate executes at the deadline');
}
for(const overrun of [10,11]){
  const {api,state}=rig();const result=api.until(()=>{state.now+=overrun;return true;},{timeoutMs:10});
  assert.equal(result.code,'timeout');assert.equal(result.value.attempts,1);assert.deepEqual(state.sleeps,[]);
}
{
  const {api,state}=rig();let getters=0,predicates=0;
  const accessor={get timeoutMs(){getters++;return 1;}};
  for(const options of [null,1,'1',true,[],{timeout:1},{timeoutMs:-1},{timeoutMs:300001},{timeoutMs:NaN},{timeoutMs:Infinity},
    {timeoutMs:0.1},{intervalMs:0},{intervalMs:60001},{intervalMs:'20'},accessor])
    assert.equal(api.until(()=>{predicates++;return true;},options).code,'invalid_argument');
  for(const args of [[],[null],[true],[{}],[()=>true,{},1]])assert.equal(api.until(...args).code,'invalid_argument');
  assert.equal(getters,0);assert.equal(predicates,0);assert.equal(state.caps.length,0);assert.deepEqual(state.sleeps,[]);
}
for(const code of ['unsupported','permission_denied','license_required','expired','context_changed','owner_mismatch','backend_unavailable','output_limit','busy']){
  const {api,state}=rig();let attempts=0;const error={ok:false,code,error:'fixture',retryable:false};
  assert.equal(api.until(()=>{attempts++;return error;}),error);assert.equal(attempts,1);assert.deepEqual(state.sleeps,[]);
}
{
  const {api}=rig();const thrown=new Error('predicate bug');
  assert.throws(()=>api.until(()=>{throw thrown;}),error=>error===thrown);
  for(const value of [undefined,null,1,'true',{},[],Promise.resolve(true),{ok:true,value:{}},{ok:true,value:1}])
    assert.throws(()=>api.until(()=>value),/boolean or Result<boolean>/);
  assert.equal(api.until(()=>({ok:true,value:true})).ok,true,'Exception paths release nested-wait slots');
}
for(const code of ['cancelled','timeout','license_required','context_changed','owner_mismatch','output_limit']){
  const {api,state}=rig();let calls=0;state.stop=code;
  assert.equal(api.until(()=>{calls++;return true;}).code,code);assert.equal(calls,0);
  state.stop=null;assert.equal(api.until(()=>{state.stop=code;return true;}).code,code);assert.deepEqual(state.sleeps,[]);
}
{
  const {api,state}=rig();state.sleepHook=ms=>{state.now+=ms;state.stop='cancelled';};let calls=0;
  assert.equal(api.until(()=>{calls++;return false;}).code,'cancelled');assert.equal(calls,1);
}
for(const code of ['cancelled','timeout','output_limit','backend_unavailable']){
  const {api,state}=rig();state.sleepCode=code;assert.equal(api.until(()=>false).code,code);assert.equal(state.sleeps.length,1);
  state.clockCode=code;assert.equal(api.until(()=>true).code,code);
}
for(const now of [-1,NaN,Infinity,1.1,9007199254740992,'100',true]){
  const {api,state}=rig();state.clockValue=now;assert.equal(api.until(()=>true).code,'backend_unavailable');
}
{
  const {api,state}=rig();assert.equal(api.until(()=>{state.now--;return true;}).code,'backend_unavailable');
}
{
  const {api,state}=rig();state.sleepHook=()=>{};assert.equal(api.until(()=>false).code,'backend_unavailable');assert.equal(state.sleeps.length,1);
}
{
  const {api,state}=rig();state.now=9007199254740990;assert.equal(api.until(()=>true,{timeoutMs:2}).code,'backend_unavailable');
}
{
  const {api,context}=rig();vm.runInContext("Date.now=function(){throw new Error('wall clock must not be read');};",context);
  assert.equal(api.until(attempt=>attempt===2,{timeoutMs:1000,intervalMs:1}).value.elapsedMs,1);
}
{
  const {api,state}=rig();let nested;
  const result=api.until(()=>{nested=api.until(()=>false,{timeoutMs:1000,intervalMs:100});return true;},{timeoutMs:25});
  assert.equal(result.code,'timeout');assert.equal(nested.code,'timeout');assert.equal(nested.value.elapsedMs,25);assert.deepEqual(state.sleeps,[25]);
}
{
  const {api,state}=rig();let deepest;
  function recurse(){const result=api.until(recurse,{timeoutMs:100});if(result.code==='busy')deepest=result;return result;}
  assert.equal(api.until(recurse,{timeoutMs:100}).code,'busy');assert.equal(deepest.code,'busy');
  assert.equal(api.until(()=>true,{timeoutMs:0}).ok,true);assert.deepEqual(state.sleeps,[]);
  let innerProbes=0;
  assert.equal(api.until(()=>api.until(()=>{innerProbes++;return true;},{timeoutMs:0}),{timeoutMs:0}).code,'timeout');
  assert.equal(innerProbes,0,'A nested zero probe cannot bypass an expired parent deadline');
}
{
  const {api,state}=rig();assert.equal(api.app('test.fixture',{timeoutMs:0}).code,'timeout');assert.equal(state.reads,1);
  assert.deepEqual(state.probes,[{bundleId:'test.fixture',mode:'running',deadline:0}]);
  state.observed=true;assert.equal(api.app('test.fixture',{timeoutMs:0}).ok,true);
  state.observed=null;state.sleepHook=ms=>{state.now+=ms;state.observed=true;};
  assert.equal(api.app('test.fixture',{timeoutMs:500}).value.attempts,2);
  state.appCode='license_required';assert.equal(api.app('test.fixture').code,'license_required');
  for(const args of [[],[null],['../x'],['test.fixture',{},1],['test.fixture',{state:'stopped'}]])assert.equal(api.app(...args).code,'invalid_argument');
}
{
  const {api}=rig();assert.equal(typeof api.element,'undefined');assert.equal(typeof api.elementGone,'undefined');
}
const observed=(state,complete)=>({ok:true,value:{state,complete}});
for(const gone of [false,true]){
  const {api,state,host}=rig(true),wait=gone?api.elementGone:api.element;
  const selection={role:'button',text:'Tiếng Việt',match:'exact',index:0};
  state.ui.push(observed('unknown',false),gone?observed('absent_in_complete_scope',true):observed('present',false));
  const r=wait(selection,{timeoutMs:250,intervalMs:100});
  assert(r.ok&&r.value.attempts===2);assert.deepEqual(state.uiProbes.map(p=>p.deadline),[350,350]);
  assert.deepEqual(state.uiProbes[0],{selector:selection,gone,deadline:350});
  assert.deepEqual(state.caps[0],[gone?'wait.elementGone':'wait.element','ui.find']);
  const before=state.uiProbes.length;
  for(const bad of [{},{role:'unknown'},{text:'x',index:128},{text:'x',clickableOnly:1},{text:'x',match:'regex'},{text:'\u0000'}, {get text(){throw Error('must not execute');}}])
    assert.equal(wait(bad,{timeoutMs:0}).code,'invalid_argument');
  assert.equal(state.uiProbes.length,before);
  state.ui.push(observed('absent_in_complete_scope',false));assert.equal(wait(selection,{timeoutMs:0}).code,'backend_unavailable');
  state.ui.push(observed('unknown',false));assert.equal(wait(selection,{timeoutMs:0}).code,'timeout');
  assert.equal(state.uiProbes.at(-1).deadline,0);
  const denied={ok:false,code:'permission_denied'};state.admission=denied;
  assert.equal(wait(selection,{timeoutMs:0}),denied);
  state.admission=null;host.info.manifest.requiredCapabilities=['ui.find'];
  assert.equal(wait(selection,{timeoutMs:0}).code,'permission_denied');
  host.info.manifest.requiredCapabilities=['ui.find','wait.element','wait.elementGone'];
  host.capabilities.features['ui.find'].readiness.productionGateOpen=false;
  assert.equal(wait(selection,{timeoutMs:0}).code,'unsupported');
}
{
  const {api,state}=rig(true);
  state.ui.push(observed('unknown',false));state.sleepHook=ms=>{state.now+=ms;state.stop='cancelled';};
  assert.equal(api.element({role:'button'},{timeoutMs:500,intervalMs:100}).code,'cancelled');
  assert.equal(state.uiProbes.length,1);
}
console.log('SDK v2 shared ES5 wait timing, error propagation, nesting, stop/clock and app-observation behavior PASS (Node; Apple/device not claimed).');
