import assert from 'node:assert/strict';
import vm from 'node:vm';
import {readSource} from '../scripts/lib/js-sdk-v2-contract.mjs';

const [waitSource,argsSource,bootstrap,moduleSource]=await Promise.all(['shared/jsruntime/TLinkJSWait.js','shared/jsruntime/TLinkJSArguments.js',
    'shared/jsruntime/TLinkJSSDKBootstrap.js','shared/jsruntime/TLinkJSModuleLoader.js'].map(readSource));
const target='com.apple.Preferences';
function rig(){
    const context=vm.createContext({});
    const prepare=vm.runInContext('(function(){var module={exports:{}};'+argsSource+';return module.exports;})()',context);
    const factory=vm.runInContext(waitSource,context);
    const state={now:100,stop:null,foreground:null,running:false,probes:[],sleeps:[],caps:[],error:null,hook:null,denied:null,modes:{running:{backendAvailable:true,authorized:true},foreground:{backendAvailable:true,authorized:true}}};
    const host={info:{manifest:{requiredCapabilities:['wait.app','app.frontmost'],optionalCapabilities:[]}},capabilities:{features:{'wait.app':{modes:state.modes}}},stopCode:()=>state.stop,waitClock:()=>({ok:true,value:state.now}),sleep:ms=>{state.sleeps.push(ms);state.now+=ms;return {ok:true};},
        appState:()=>{throw Error('legacy state path used by wait');},
        appFrontmost:()=>{throw Error('public foreground result used by wait');},
        waitAppProbe:(id,mode,deadline)=>{
            assert.equal(id,target);assert(['foreground','running'].includes(mode));assert(Number.isSafeInteger(deadline)&&deadline>=0);
            state.probes.push({id,mode,deadline});if(state.hook)state.hook();
            return state.error?{ok:false,code:state.error}:{ok:true,code:'ok',value:mode==='foreground'?state.foreground===id:state.running};
        }};
    const api=factory(host,prepare,names=>{state.caps.push(Array.from(names));return state.denied?{ok:false,code:state.denied}:{ok:true};});
    return {context,api,state};
}
const fg={state:'foreground',timeoutMs:0};
{
    const {api,state}=rig();state.foreground=target;
    const reply=api.app(target,fg);assert(reply.ok&&reply.value.schema==='wait_v2'&&reply.value.kind==='app'&&reply.value.matched&&reply.value.attempts===1);
    assert.deepEqual(state.probes,[{id:target,mode:'foreground',deadline:0}]);assert.deepEqual(state.caps,[['wait.app','app.frontmost']]);
    assert.deepEqual(Object.keys(reply.value).sort(),['attempts','elapsedMs','kind','matched','schema','timeoutMs'].sort());
    assert.deepEqual(state.sleeps,[]);
}
for(const observed of [null,'com.apple.preferences','com.apple.Other']){
    const {api,state}=rig();state.foreground=observed;
    const miss=api.app(target,fg);assert.equal(miss.code,'timeout');assert.equal(miss.value.attempts,1);assert(!miss.value.matched);
    assert.equal(state.probes.length,1);assert.deepEqual(state.sleeps,[]);
}
{
    const {api,state}=rig();state.hook=()=>{if(state.probes.length===3)state.foreground=target;};
    const reply=api.app(target,{state:'foreground',timeoutMs:100,intervalMs:20});assert(reply.ok&&reply.value.attempts===3&&reply.value.elapsedMs===40);
    assert.deepEqual(state.probes.map(x=>x.deadline),[200,200,200]);assert.deepEqual(state.sleeps,[20,20]);
}
{
    const {api,state}=rig();let nested;state.foreground=target;
    assert(api.until(()=>{nested=api.app(target,fg);return nested.ok;},{timeoutMs:25}).ok);
    assert.deepEqual(state.probes,[{id:target,mode:'foreground',deadline:125}]);assert.equal(nested.value.attempts,1);
    assert.equal(api.until(()=>api.app(target,fg),{timeoutMs:0}).code,'timeout');assert.equal(state.probes.length,1);
}
{
    const {api,state}=rig();state.error='timeout';state.hook=()=>{state.now+=10;};
    const reply=api.app(target,{state:'foreground',timeoutMs:10,intervalMs:1});
    assert.equal(reply.code,'timeout');assert.equal(reply.value.kind,'app');assert.equal(reply.value.attempts,1);assert(!reply.value.matched);
    assert.deepEqual(state.sleeps,[]);
}
for(const code of ['timeout','context_changed','owner_mismatch','permission_denied','license_required','cancelled','backend_unavailable','output_limit','busy','unsupported']){
    const {api,state}=rig();state.error=code;
    const reply=api.app(target,{state:'foreground',timeoutMs:100});assert.equal(reply.code,code);assert.equal(reply.value,undefined);
    assert.equal(state.probes.length,1);assert.deepEqual(state.sleeps,[]);
}
{
    const {api,state}=rig();state.stop='cancelled';assert.equal(api.app(target,fg).code,'cancelled');assert.equal(state.probes.length,0);
    state.stop=null;state.hook=()=>{state.stop='cancelled';state.foreground=target;};
    assert.equal(api.app(target,fg).code,'cancelled');assert.equal(state.probes.length,1);assert.deepEqual(state.sleeps,[]);
}
{
    const {api,state}=rig();let getters=0;
    for(const options of [null,[],{}, {state:null},{state:'stopped'},{state:'Foreground'},{state:true},{state:1},{state:'foreground',timeoutMs:-1},
        {state:'foreground',intervalMs:0},{get state(){getters++;return 'foreground';}},{state:'foreground',[Symbol('x')]:1}]){
        if(options&&Object.keys(options).length===0&&!Array.isArray(options)&&Object.getOwnPropertySymbols(options).length===0)continue;
        assert.equal(api.app(target,options).code,'invalid_argument');
    }
    assert.equal(api.app('../x',fg).code,'invalid_argument');
    assert.equal(api.app(target,fg,1).code,'invalid_argument');assert.equal(getters,0);assert.equal(state.probes.length,0);
    state.denied='permission_denied';assert.equal(api.app(target,fg).code,'permission_denied');assert.equal(state.probes.length,0);
}
{
    const {api,state}=rig();state.modes.foreground={backendAvailable:true,authorized:false,authorizationCode:'license_required'};
    assert.equal(api.app(target,fg).code,'license_required');assert.equal(state.probes.length,0);
    state.modes.foreground={backendAvailable:false,authorized:false};assert.equal(api.app(target,fg).code,'unsupported');assert.equal(state.probes.length,0);
    state.modes.running={backendAvailable:false,authorized:false};assert.equal(api.app(target,{timeoutMs:0}).code,'unsupported');assert.equal(state.probes.length,0);
}
{
    const {api,state}=rig();state.foreground=null;state.running=true;
    assert(api.app(target,{timeoutMs:0}).ok);assert(api.app(target,{state:'running',timeoutMs:0}).ok);
    assert.deepEqual(state.probes.map(x=>x.mode),['running','running']);assert.deepEqual(state.caps,[['wait.app','app.state'],['wait.app','app.state']]);
}
const base='Examples-JavaScript-v2/WaitForegroundApp.tl/';
const manifest=JSON.parse(await readSource(base+'manifest.json')),example=await readSource(base+'main.js');
function boot(platform,{execution='native',required=manifest.requiredCapabilities,optional=manifest.optionalCapabilities||[],
    unsupportedState=true,unsupportedForeground=false,deny=false,source=example}={}){
    const context=vm.createContext({});
    const prepare=vm.runInContext('(function(){var module={exports:{}};'+argsSource+';return module.exports;})()',context);
    const factory=vm.runInContext(bootstrap,context),load=vm.runInContext(moduleSource,context),wait=vm.runInContext(waitSource,context);
    const m={...manifest,requiredCapabilities:required,optionalCapabilities:optional};
    const declared=name=>required.includes(name)||optional.includes(name),native=execution==='native';
    const stateAvailable=native&&!unsupportedState,fgAvailable=native&&!unsupportedForeground;
    const feature=(available,authorized)=>({apiAvailable:true,backendAvailable:available,authorized,authorizationCode:deny?'license_required':'permission_denied'});
    const fgAuthorized=fgAvailable&&!deny&&declared('app.frontmost');
    const stateAuthorized=stateAvailable&&!deny;
    const features={'module.require':feature(true,true),'wait.until':feature(true,true),'app.state':feature(stateAvailable,stateAuthorized),
        'app.frontmost':feature(fgAvailable,fgAuthorized),
        'wait.app':feature(stateAvailable||(declared('app.frontmost')&&fgAvailable),stateAuthorized||(declared('wait.app')&&fgAuthorized))};
    let reads=0,probes=0,now=100;
    const host={info:{manifest:m,runtime:platform,execution},capabilities:{features},stopCode:()=>null,
        waitClock:()=>({ok:true,value:now}),sleep:ms=>{now+=ms;return {ok:true};},
        readModule:path=>{reads++;return {ok:true,code:'ok',id:path,source};},
        appState:()=>{throw Error('direct app.state must not be called by wait');},
        appFrontmost:()=>{throw Error('public foreground must not be called by wait');},
        waitAppProbe:(id,mode,deadline)=>{
            assert.equal(id,target);assert(deadline===0||deadline>=now);
            if(mode==='foreground'&&(!declared('wait.app')||!declared('app.frontmost')))return {ok:false,code:'permission_denied'};
            probes++;
            return {ok:true,code:'ok',value:true};
        }};
    return {install:()=>factory(context,host,prepare,load,{},wait),stats:()=>({reads,probes}),context};
}
for(const platform of ['rootfull','trollstore']){
    let f=boot(platform);assert(f.install().run().ok);assert.equal(f.stats().probes,1);
    f=boot(platform,{required:['wait.app'],unsupportedState:false,unsupportedForeground:true,source:"module.exports=device.wait.app('com.apple.Preferences',{timeoutMs:0});"});
    assert(f.install().run().ok&&f.stats().probes===1);
    f=boot(platform,{required:['wait.app'],unsupportedState:true});assert.throws(()=>f.install(),/unsupported/);assert.equal(f.stats().reads,0);
    f=boot(platform,{required:['app.frontmost'],unsupportedState:false});assert.equal(f.install().run().code,'permission_denied');assert.equal(f.stats().probes,0);
    f=boot(platform,{required:['wait.app'],unsupportedState:false});assert.equal(f.install().run().code,'permission_denied');assert.equal(f.stats().probes,0);
    f=boot(platform,{deny:true});assert.throws(()=>f.install(),/license_required/);assert.equal(f.stats().reads,0);
    f=boot(platform,{unsupportedForeground:true});assert.throws(()=>f.install(),/unsupported/);assert.equal(f.stats().reads,0);
}
const helper=boot('rootfull',{execution:'helper'});assert.throws(()=>helper.install(),/unsupported/);assert.equal(helper.stats().reads,0);
console.log('SDK v2 wait.app foreground/running typed probes, exact target, absolute/nested timing, manifest/permission, example and errors PASS (Node).');
