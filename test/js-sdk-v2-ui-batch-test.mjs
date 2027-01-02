import assert from 'node:assert/strict';
import vm from 'node:vm';
import {readSource} from '../scripts/lib/js-sdk-v2-contract.mjs';
const [args,boot,loader,wait]=await Promise.all(['shared/jsruntime/TLinkJSArguments.js','shared/jsruntime/TLinkJSSDKBootstrap.js','shared/jsruntime/TLinkJSModuleLoader.js','shared/jsruntime/TLinkJSWait.js'].map(readSource));
const caps=['runtime.capabilities','app.frontmost','app.state','touch.tap','ui.snapshot','ui.find','ui.at','ui.tap','wait.element','wait.elementGone'];
function create({ready=true,omit=null,deny=null}={}){
    const context=vm.createContext({}),calls=[];let now=100,stage='present';
    const prepare=vm.runInContext('(function(){var module={exports:{}};'+args+';return module.exports;})()',context);
    const host={info:{runtime:'rootfull',execution:'native',manifest:{entry:'main.js',uiTargets:['example.one','example.two'],requiredCapabilities:[],optionalCapabilities:caps.filter(x=>x!==omit)}},
      capabilities:{features:Object.fromEntries(caps.map(x=>[x,{apiAvailable:ready,backendAvailable:ready,authorized:x!==deny,readiness:{productionGateOpen:ready}}]))},
      stopCode:()=>null,waitClock:()=>({ok:true,value:now}),sleep:ms=>{now+=ms;return {ok:true};},
      uiBatch:(kind,target,options,deadline)=>{calls.push({kind,target,options,deadline});
          return {ok:true,code:'ok',value:{state:stage,complete:stage!=='unknown'}};},
      readModule:()=>({ok:true,id:'main.js',source:'module.exports=true;'})};
    vm.runInContext(boot,context)(context,host,prepare,vm.runInContext(loader,context),{},vm.runInContext(wait,context));
    return {device:context.device,calls,setStage:v=>{stage=v;}};
}
const r=create();
for(const [target,text] of [['example.one','Seven'],['example.two','Start']]){
    assert(r.device.ui.snapshot(target).ok);
    assert(r.device.ui.find(target,{role:'button',text}).ok);
    assert(r.device.ui.at(target,{x:20,y:20,space:'ui-points'}).ok);
    assert(r.device.ui.tap(target,{role:'button',text}).ok);
    r.setStage('present');assert(r.device.wait.element(target,{text},{timeoutMs:0}).ok);
    r.setStage('absent_in_complete_scope');assert(r.device.wait.elementGone(target,{text},{timeoutMs:0}).ok);
}
assert.equal(r.calls.length,12);
assert.equal(r.calls[0].target,'example.one');assert.equal(r.calls[6].target,'example.two');
assert.equal(r.device.ui.at('example.one',{x:2,y:2,space:'touch-pixels'}).code,'invalid_argument');
assert.equal(r.device.ui.snapshot('com.apple.springboard').code,'invalid_argument');
assert.equal(r.device.ui.snapshot('example.unknown').code,'permission_denied');
assert.equal(r.device.wait.element('example.unknown',{text:'x'},{timeoutMs:0}).code,'permission_denied');
assert.equal(create({omit:'app.state'}).device.ui.find('example.one',{text:'x'}).code,'permission_denied');
assert.equal(create({deny:'ui.find'}).device.ui.find('example.one',{text:'x'}).code,'permission_denied');
assert.equal(create({ready:false}).device.ui,undefined);
assert.equal(create({ready:false}).device.wait.element,undefined);
r.setStage('unknown');assert.equal(r.device.wait.elementGone('example.one',{text:'x'},{timeoutMs:0}).code,'timeout');
console.log('Canonical UI batch ES5: dynamic targets, typed options, six routes, explicit dependencies, absent provider and partial absence PASS.');
