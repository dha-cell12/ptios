import assert from 'node:assert/strict';
import vm from 'node:vm';
import {readSource} from '../scripts/lib/js-sdk-v2-contract.mjs';
const [source,argsSource]=await Promise.all(['shared/jsruntime/TLinkJSWait.js','shared/jsruntime/TLinkJSArguments.js'].map(readSource));
const scan={region:{x:1,y:1,width:4,height:4},color:{red:4,green:2,blue:2},tolerance:0,step:1};
function rig(){
  const context=vm.createContext({});
  const prepare=vm.runInContext(`(function(){var module={exports:{}};${argsSource};return module.exports;})()`,context);
  const factory=vm.runInContext(source,context);
  const state={now:100,stop:null,matched:false,live:0,captures:0,queries:0,closes:0,sleeps:[],events:[],
    captureCode:null,queryCode:null,closeCode:null,queryThrow:null,closeThrow:null,captureHook:null,queryHook:null,closeHook:null,sleepHook:null,denied:null};
  const host={stopCode:()=>state.stop,waitClock:()=>({ok:true,value:state.now}),sleep:ms=>{
    assert.equal(state.live,0,'Every frame is closed before sleep');state.sleeps.push(ms);state.now+=ms;if(state.sleepHook)state.sleepHook();return {ok:true};}};
  const device={screen:{capture:options=>{
    assert.equal(state.live,0,'No frame survives into another capture');assert.equal(options.format,'native');assert.equal(options.ttlMs,5000);
    state.captures++;state.events.push('capture');if(state.captureHook)state.captureHook();if(state.captureCode)return {ok:false,code:state.captureCode};state.live++;
    return {ok:true,value:{findColor:plan=>{state.queries++;state.events.push('query');assert.equal(plan.region.width,4);
      if(state.queryHook)state.queryHook();if(state.queryThrow)throw state.queryThrow;
      return state.queryCode?{ok:false,code:state.queryCode}:{ok:true,value:{matched:state.matched,point:null}};},
      close:()=>{state.closes++;state.events.push('close');state.live--;if(state.closeHook)state.closeHook();
        if(state.closeThrow)throw state.closeThrow;return state.closeCode?{ok:false,code:state.closeCode}:{ok:true};}}};}}};
  const api=factory(host,prepare,names=>state.denied?{ok:false,code:state.denied}:{ok:true},device);
  return {api,state};
}
{
  const {api,state}=rig();state.matched=true;const result=api.color(scan,{timeoutMs:0});
  assert.equal(result.ok,true);assert.equal(result.value.kind,'color');assert.equal(result.value.attempts,1);
  assert.deepEqual(state.events,['capture','query','close']);assert.equal(state.live,0);
  assert.equal(result.value.point,undefined);assert.equal(result.value.frame,undefined);
}
{
  const {api,state}=rig();state.sleepHook=()=>{if(state.sleeps.length===2)state.matched=true;};
  const result=api.color(scan,{timeoutMs:1000,intervalMs:20});assert.equal(result.value.attempts,3);assert.equal(result.value.elapsedMs,40);
  assert.equal(state.captures,3);assert.equal(state.closes,3);assert.equal(state.live,0);
}
{
  const {api,state}=rig();const result=api.color(scan,{timeoutMs:25,intervalMs:20});
  assert.equal(result.code,'timeout');assert.equal(result.value.attempts,2);assert.deepEqual(state.sleeps,[20,5]);assert.equal(state.closes,2);
}
for(const field of ['captureCode','queryCode','closeCode'])for(const code of ['expired','owner_mismatch','context_changed','license_required','unsupported','output_limit','cancelled','timeout','backend_unavailable']){
  const {api,state}=rig();state[field]=code;
  assert.equal(api.color(scan).code,code);assert.equal(state.captures,1);assert.deepEqual(state.sleeps,[]);
  assert.equal(state.closes,field==='captureCode'?0:1);assert.equal(state.live,0);
}
{
  const {api,state}=rig();const bug=new Error('predicate provider bug');state.queryThrow=bug;
  assert.throws(()=>api.color(scan),error=>error===bug);assert.equal(state.closes,1);assert.equal(state.live,0);
  state.closeThrow=new Error('cleanup also threw');assert.throws(()=>api.color(scan),error=>error===bug);assert.equal(state.live,0);
  state.queryThrow=null;state.queryCode='expired';assert.equal(api.color(scan).code,'expired');
  state.queryCode=null;assert.throws(()=>api.color(scan),error=>error===state.closeThrow);
}
for(const hook of ['queryHook','closeHook']){
  const {api,state}=rig();state.matched=true;state[hook]=()=>{state.stop='cancelled';};
  assert.equal(api.color(scan).code,'cancelled');assert.equal(state.closes,1);assert.equal(state.live,0);assert.deepEqual(state.sleeps,[]);
}
for(const reason of ['timeout','cancelled']){
  const {api,state}=rig();state.captureHook=()=>{if(reason==='timeout')state.now+=10;else state.stop='cancelled';};
  assert.equal(api.color(scan,{timeoutMs:10}).code,reason);assert.equal(state.queries,0);assert.equal(state.closes,1);assert.equal(state.live,0);
}
{
  const {api,state}=rig();state.matched=true;state.queryHook=()=>{state.now+=10;};
  assert.equal(api.color(scan,{timeoutMs:10}).code,'timeout');assert.equal(state.closes,1);assert.equal(state.live,0);
}
{
  const {api,state}=rig();let getters=0;const accessor={...scan,get color(){getters++;return scan.color;}};
  for(const options of [undefined,null,{},accessor,{...scan,region:{...scan.region,space:'native-pixels'}},{...scan,tolerance:-1},{...scan,step:0}])
    assert.equal(api.color(options).code,'invalid_argument');
  assert.equal(api.color(scan,{timeoutMs:NaN}).code,'invalid_argument');assert.equal(api.color(scan,{},{}).code,'invalid_argument');
  assert.equal(state.captures,0);assert.equal(getters,0);state.stop='cancelled';assert.equal(api.color(scan).code,'cancelled');assert.equal(state.captures,0);
}
{
  const {api,state}=rig();state.denied='permission_denied';assert.equal(api.color(scan).code,'permission_denied');assert.equal(state.captures,0);
}
console.log('SDK v2 owned color wait ES5 capture/query/close lifecycle, explicit failures, timing and exception identity PASS (Node; device not claimed).');
