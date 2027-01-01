import assert from 'node:assert/strict';
import vm from 'node:vm';
import {readSource} from '../scripts/lib/js-sdk-v2-contract.mjs';
const [args,boot,loader,wait]=await Promise.all(['TLinkJSArguments.js','TLinkJSSDKBootstrap.js','TLinkJSModuleLoader.js','TLinkJSWait.js'].map(x=>readSource('shared/jsruntime/'+x)));
const caps=['wait.app','app.frontmost','wait.text','screen.capture','ocr.tesseract','touch.tap'];
const roi={region:{x:10,y:20,width:100,height:80,space:'frame-pixels'},language:'eng',psm:7};
const point={x:50,y:60,space:'touch-pixels',durationMs:100};
const bundle='com.apple.calculator';
function rig({platform='rootfull',omitted=null,denied=null,modeDenied=false}={}){
 const context=vm.createContext({});
 const prepare=vm.runInContext('(function(){var module={exports:{}};'+args+';return module.exports;})()',context);
 const f=vm.runInContext(boot,context),l=vm.runInContext(loader,context),w=vm.runInContext(wait,context);
 const features=Object.fromEntries(caps.map(n=>[n,{apiAvailable:true,backendAvailable:true,authorized:n!==denied,authorizationCode:'permission_denied'}]));
 features['wait.app'].modes={foreground:{backendAvailable:true,authorized:!modeDenied,authorizationCode:'permission_denied'}};
 const state={now:100,events:[],foreground:[true],text:[true],stop:null,touchResult:null,ocrHook:null};
 const take=(a)=>a.length>1?a.shift():a[0];
 const host={info:{runtime:platform,execution:'native',manifest:{entry:'main.js',requiredCapabilities:[],optionalCapabilities:caps.filter(n=>n!==omitted)}},
  capabilities:{features},stopCode:()=>state.stop,waitClock:()=>({ok:true,value:state.now}),sleep:ms=>{state.now+=ms;return {ok:true};},
  waitAppProbe:(id,mode,deadline)=>{assert.equal(id,bundle);assert.equal(mode,'foreground');state.events.push(['foreground',deadline]);return {ok:true,value:take(state.foreground)};},
  waitTextProbe:(ocr,search,deadline)=>{state.events.push(['ocr',deadline]);assert.equal(ocr.region.width,100);assert.equal(search.expected,'Ready');if(state.ocrHook)state.ocrHook();const r=take(state.text);return typeof r==='boolean'?{ok:true,value:r}:r;},
  touchOperations:[{name:'tap',capability:'touch.tap',id:10}],touch:(id,p)=>{assert.equal(id,10);assert.equal(p.space,'touch-pixels');assert.equal(p.x,50);assert.equal(p.y,60);state.events.push(['touch']);return state.touchResult||{ok:true,value:{effect:'injected',physicalCompletionVerified:false}};},
  readModule:()=>({ok:true,id:'main.js',source:'module.exports=true;'})};
 f(context,host,prepare,l,{},w);
 return {d:context.device,s:state};
}
for(const platform of ['rootfull','trollstore']){
 let {d,s}=rig({platform});
 assert(Object.isFrozen(d.visual));assert.equal(d.ui,undefined);assert.equal(d.wait.element,undefined);
 let r=d.visual.findText(bundle,'Ready',roi);assert(r.ok&&r.value.kind==='visualText'&&r.value.attempts===1);
 assert.deepEqual(s.events,[['foreground',0],['ocr',0],['foreground',0]]);
 s.events=[];s.text=[false,true];r=d.visual.waitText(bundle,'Ready',roi,{timeoutMs:1000,intervalMs:20});
 assert(r.ok&&r.value.attempts===2);assert.deepEqual(s.events.map(x=>x[0]),['foreground','ocr','foreground','foreground','ocr','foreground']);
 assert(s.events.every(x=>x[1]===1100));
 s.events=[];r=d.visual.tapText(bundle,'Ready',roi,point);
 assert(r.ok&&r.value.schema==='visual_tap_v1'&&!r.value.atomic&&!r.value.elementVerified&&!r.value.physicalCompletionVerified);
 assert.deepEqual(s.events.map(x=>x[0]),['foreground','ocr','foreground','foreground','touch']);
 assert(s.events.slice(0,-1).every(x=>x[1]===2120));
}
for(const foreground of [[false],[true,false],[true,true,false]]){
 const {d,s}=rig();s.foreground=[...foreground];
 assert.equal(d.visual.tapText(bundle,'Ready',roi,point).code,'context_changed');
 assert(!s.events.some(x=>x[0]==='touch'));
 if(!foreground[0])assert.equal(s.events.filter(x=>x[0]==='ocr').length,0);
}
for(const omitted of caps){
 const {d,s}=rig({omitted});assert.equal(d.visual.tapText(bundle,'Ready',roi,point).code,'permission_denied');assert.equal(s.events.length,0);
}
for(const denied of caps){
 const {d,s}=rig({denied});assert.equal(d.visual.tapText(bundle,'Ready',roi,point).code,'permission_denied');assert.equal(s.events.length,0);
}
{
 const {d,s}=rig({modeDenied:true});assert.equal(d.visual.findText(bundle,'Ready',roi).code,'permission_denied');assert.equal(s.events.length,0);
}
{
 const {d,s}=rig();s.text=[false];assert.equal(d.visual.tapText(bundle,'Ready',roi,point).code,'not_found');assert.equal(s.events.filter(x=>x[0]==='touch').length,0);
 assert.equal(d.visual.findText(bundle,'Ready',roi).code,'timeout');
}
for(const error of ['busy','cancelled','expired','context_changed','ocr_model_missing','timeout']){
 const {d,s}=rig();s.text=[{ok:false,code:error}];assert.equal(d.visual.tapText(bundle,'Ready',roi,point).code,error);assert(!s.events.some(x=>x[0]==='touch'));
}
{
 const {d,s}=rig();s.ocrHook=()=>{s.stop='cancelled';};assert.equal(d.visual.tapText(bundle,'Ready',roi,point).code,'cancelled');assert(!s.events.some(x=>x[0]==='touch'));
}
{
 const {d,s}=rig();s.ocrHook=()=>{s.now+=2000;};assert.equal(d.visual.tapText(bundle,'Ready',roi,point).code,'timeout');assert(!s.events.some(x=>x[0]==='touch'));
}
{
 const {d,s}=rig();s.touchResult={ok:false,code:'outcome_uncertain',retryable:false};assert.equal(d.visual.tapText(bundle,'Ready',roi,point).code,'outcome_uncertain');
 assert.equal(s.events.filter(x=>x[0]==='touch').length,1);
}
{
 const {d,s}=rig();let reads=0;
 for(const bad of [null,{...point,space:'frame-pixels'},{...point,durationMs:501},{...point,get x(){reads++;return 50;}},{...point,[Symbol('x')]:1}]){
  assert.equal(d.visual.tapText(bundle,'Ready',roi,bad).code,'invalid_argument');
 }
 assert.equal(d.visual.findText('com.apple.springboard','Ready',roi).code,'invalid_argument');
 assert.equal(d.visual.findText(bundle,'',roi).code,'invalid_argument');
 assert.equal(reads,0);assert.equal(s.events.length,0);
}
console.log('SDK v2 visual controls: actual shared JS facade, literal ROI/foreground guards, same deadlines, explicit touch, stop/miss/permission/fault and no AX claim PASS.');
