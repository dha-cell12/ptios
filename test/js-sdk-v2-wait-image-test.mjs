import assert from 'node:assert/strict';
import vm from 'node:vm';
import {readSource} from '../scripts/lib/js-sdk-v2-contract.mjs';
import {readFile} from 'node:fs/promises';
const [waitSource,argsSource,bootstrap,moduleSource]=await Promise.all(['shared/jsruntime/TLinkJSWait.js','shared/jsruntime/TLinkJSArguments.js',
    'shared/jsruntime/TLinkJSSDKBootstrap.js','shared/jsruntime/TLinkJSModuleLoader.js'].map(readSource));
const scan={region:{x:0,y:0,width:4,height:4},minScorePermille:900,step:1};
function rig(){
    const context=vm.createContext({});
    const prepare=vm.runInContext('(function(){var module={exports:{}};'+argsSource+';return module.exports;})()',context);
    const factory=vm.runInContext(waitSource,context);
    const image=Object.freeze({width:2,height:2}),identities=new WeakMap([[image,7]]);
    const state={now:100,stop:null,matched:false,live:0,captures:0,closes:0,probes:[],sleeps:[],events:[],open:true,denied:null,hook:null,error:null,clockHook:null};
    const host={stopCode:()=>state.stop,waitClock:()=>{if(state.clockHook)state.clockHook();return {ok:true,value:state.now};},sleep:ms=>{
        assert.equal(state.live,0);state.sleeps.push(ms);state.now+=ms;return {ok:true};},
        waitImageProbe:(token,plan,deadline)=>{
            assert.equal(token,7);assert.equal(plan.region.width,4);assert.equal(plan.minScorePermille,900);
            state.probes.push(deadline);
            if(!state.open)return {ok:false,code:'expired'};
            assert.equal(state.live,0);state.live++;state.captures++;state.events.push('capture');
            try{if(state.hook)state.hook();return state.error?{ok:false,code:state.error}:{ok:true,code:'ok',value:state.matched};}
            finally{state.live--;state.closes++;state.events.push('close');}
        }};
    const api=factory(host,prepare,names=>state.denied?{ok:false,code:state.denied}:{ok:true},null,identities.get.bind(identities));
    return {context,api,state,image};
}
{
    const {api,state,image}=rig();state.matched=true;
    const result=api.image(image,scan,{timeoutMs:0});assert(result.ok&&result.value.kind==='image'&&result.value.attempts===1);
    assert.deepEqual(state.probes,[0]);assert.deepEqual(state.events,['capture','close']);assert.equal(state.live,0);
    for(const key of ['rect','point','scorePermille','frame','token','image'])assert.equal(result.value[key],undefined);
}
{
    const {api,state,image}=rig();state.hook=()=>{if(state.probes.length===3)state.matched=true;};
    const result=api.image(image,scan,{timeoutMs:1000,intervalMs:20});
    assert(result.ok&&result.value.attempts===3&&result.value.elapsedMs===40);
    assert.deepEqual(state.probes,[1100,1100,1100]);assert.deepEqual(state.sleeps,[20,20]);assert.equal(state.captures,state.closes);
}
{
    const {api,state,image}=rig();const result=api.image(image,scan,{timeoutMs:25,intervalMs:20});
    assert.equal(result.code,'timeout');assert.equal(result.value.attempts,2);assert.equal(result.value.elapsedMs,25);
    assert.deepEqual(state.probes,[125,125]);assert.deepEqual(state.sleeps,[20,5]);
}
{
    const {api,state,image}=rig();let nested;
    state.matched=true;
    assert(api.until(()=>{nested=api.image(image,scan,{timeoutMs:0});return nested.ok;},{timeoutMs:25}).ok);
    assert.deepEqual(state.probes,[125]);assert.equal(nested.value.attempts,1);
    assert.equal(api.until(()=>api.image(image,scan,{timeoutMs:0}),{timeoutMs:0}).code,'timeout');assert.equal(state.probes.length,1);
}
{
    const {api,state,image}=rig();state.error='timeout';state.hook=()=>{state.now+=10;};
    const result=api.image(image,scan,{timeoutMs:10});assert.equal(result.code,'timeout');assert.equal(result.value.kind,'image');
    assert.equal(result.value.attempts,1);assert.equal(state.closes,1);assert.deepEqual(state.sleeps,[]);
}
{
    const {api,state,image}=rig();let clocks=0;
    state.clockHook=()=>{if(++clocks===3)state.now+=1;};
    const result=api.image(image,scan,{timeoutMs:1});assert.equal(result.code,'timeout');assert.equal(result.value.attempts,1);
    assert.equal(state.probes.length,0);assert.equal(state.captures,0);
}
for(const code of ['timeout','expired','owner_mismatch','context_changed','license_required','permission_denied','output_limit','cancelled','busy','backend_unavailable','outcome_uncertain']){
    const {api,state,image}=rig();state.error=code;
    const result=api.image(image,scan,{timeoutMs:5000});assert.equal(result.code,code);assert.equal(result.value,undefined);
    assert.equal(state.captures,1);assert.equal(state.closes,1);assert.deepEqual(state.sleeps,[]);
}
{
    const {api,state,image}=rig();state.open=false;
    assert.equal(api.image(image,scan).code,'expired');assert.equal(state.captures,0);assert.equal(state.closes,0);
    state.open=true;state.hook=()=>{state.stop='cancelled';};state.matched=true;
    assert.equal(api.image(image,scan).code,'cancelled');assert.equal(state.captures,1);assert.equal(state.closes,1);
}
{
    const {api,state,image}=rig();let getters=0;
    for(const forged of [undefined,null,{},Object.create(image),{...image},42])assert.equal(api.image(forged,scan).code,'owner_mismatch');
    for(const bad of [undefined,null,[],{}, {...scan,step:0},{...scan,minScorePermille:1.1},{...scan,region:{...scan.region,space:'native-pixels'}},
        {...scan,get region(){getters++;return scan.region;}}])assert.equal(api.image(image,bad).code,'invalid_argument');
    for(const bad of [null,[],{timeoutMs:-1},{intervalMs:0},{timeoutMs:1.5},{get timeoutMs(){getters++;return 1;}},{[Symbol('x')]:1}])
        assert.equal(api.image(image,scan,bad).code,'invalid_argument');
    assert.equal(getters,0);assert.equal(state.probes.length,0);
    state.denied='permission_denied';assert.equal(api.image(image,scan).code,'permission_denied');assert.equal(state.probes.length,0);
}
{
    const {context,api,state,image}=rig();
    vm.runInContext('Math.min=function(){throw Error("mutated")};Math.floor=Math.min;isFinite=Math.min;Array.prototype.push=Math.min;',context);
    state.matched=true;assert(api.image(image,scan,{timeoutMs:0}).ok);
}
const base='Examples-JavaScript-v2/WaitImage.tl/';
const manifest=JSON.parse(await readSource(base+'manifest.json')),source=await readSource(base+'main.js');
const scenario=JSON.parse(await readSource(base+'scenario.json'));
const png=await readFile(new URL('../'+base+'assets/sample.png',import.meta.url));assert.equal(png.readUInt32BE(16),2);
function boot(platform,execution='native',required=manifest.requiredCapabilities,enabled=false,denied=false){
    const context=vm.createContext({});const prepare=vm.runInContext('(function(){var module={exports:{}};'+argsSource+';return module.exports;})()',context);
    const factory=vm.runInContext(bootstrap,context),load=vm.runInContext(moduleSource,context),wait=vm.runInContext(waitSource,context);
    const m={...manifest,requiredCapabilities:required};
    const available=execution==='native',features=Object.fromEntries(['module.require','image.open','image.close','frame.crop','frame.close','screen.capture','frame.matchImage','wait.image'].map(name=>[name,
        {apiAvailable:available,backendAvailable:available,authorized:available&&required.includes(name)&&!(denied&&name==='wait.image'),authorizationCode:denied?'license_required':'permission_denied'}]));
    const liveImages=new Map(),frames=new Set();let issued=0,opens=0,closes=0,probes=0,captures=0,reads=0,now=100;
    const host={info:{manifest:m,runtime:platform,execution},capabilities:{features},stopCode:()=>null,waitClock:()=>({ok:true,value:now}),sleep:ms=>{now+=ms;return {ok:true};},
        readModule:path=>{reads++;return {ok:true,code:'ok',id:path,source:path==='main.js'?source:JSON.stringify({...scenario,enabled})};},
        imageOpen:path=>{assert.equal(path,'sample.png');opens++;liveImages.set(++issued,'image.open');return {ok:true,value:{token:issued,width:2,height:2,deviceQualified:false}};},
        imageClose:id=>{closes++;return {ok:true,value:{alreadyClosed:!liveImages.delete(id)}};},
        screenCapture:()=>{captures++;frames.add(++issued);return {ok:true,value:{token:issued,width:64,height:64,pixelFormat:'RGBA',deviceQualified:false}};},
        frameClose:id=>({ok:true,value:{alreadyClosed:!frames.delete(id)}}),
        frameCrop:(id,r)=>{assert(frames.has(id));liveImages.set(++issued,'frame.crop');return {ok:true,value:{token:issued,width:r.width,height:r.height}};},
        waitImageProbe:(id,p,deadline)=>{
            if(!liveImages.has(id))return {ok:false,code:'expired'};
            if(!required.includes(liveImages.get(id)))return {ok:false,code:'permission_denied'};
            assert(deadline===0||deadline>=now);probes++;captures++;return {ok:true,value:probes>=2};}};
    return {context,install:()=>factory(context,host,prepare,load,{},wait),stats:()=>({opens,closes,probes,captures,reads,images:liveImages.size,frames:frames.size})};
}
for(const platform of ['rootfull','trollstore']){
    const preview=boot(platform);assert(preview.install().run().preview);assert.equal(preview.stats().captures,0);assert.equal(preview.stats().opens,0);
    const enabled=boot(platform,'native',manifest.requiredCapabilities,true);const result=enabled.install().run();
    assert(result.ok&&result.value.attempts===2);assert.equal(enabled.stats().opens,1);assert.equal(enabled.stats().captures,2);assert.equal(enabled.stats().images,0);
    const cropOnly=boot(platform,'native',['screen.capture','frame.crop','frame.close','image.close','frame.matchImage','wait.image']);
    cropOnly.install();const d=cropOnly.context.device;const frame=d.screen.capture().value,crop=frame.crop({x:0,y:0,width:2,height:2}).value;
    assert(frame.close().ok);assert(d.wait.image(crop,scan,{timeoutMs:1000}).ok);assert.equal(cropOnly.stats().opens,0);assert(crop.close().ok);
}
const helper=boot('rootfull','helper');assert.throws(()=>helper.install(),/unsupported/);assert.equal(helper.stats().reads,0);
const denied=boot('rootfull','native',manifest.requiredCapabilities,false,true);assert.throws(()=>denied.install(),/license_required/);
const [binding,probe,native]=await Promise.all(['shared/jsruntime/TLinkJSFrameBindings.h','shared/jsruntime/TLinkJSWaitImageProbe.h',
    'shared/jsruntime/TLinkJSSDKBootstrap.mm'].map(readSource));
assert.match(binding,/invokeWaitImageProbe[\s\S]*images->acquire[\s\S]*imageOriginAllowed[\s\S]*probeImage[\s\S]*run->capture[\s\S]*run->matchImage/);
assert.match(binding,/invokeWaitImageProbe[\s\S]*TLinkNativeDeadline\(5\)[\s\S]*TLinkNativeDeadline\(3\)/);
// Main-queue capture admission must not inspect the JS owner-thread-only Image::Run.
assert.match(binding,/images->localLease\(lease\);if\(rejected.code!=Code::OK\)return rejected;\s*const Stop captureStop=\[&\]\{return budgetCode\(stop,child\);\};/);
assert.match(probe,/admitImageProbe[\s\S]*capture\(\)[\s\S]*match\(frame.token\)[\s\S]*guard.close/);
assert.match(native,/host\[@"waitImageProbe"\][\s\S]*@"wait.image",@"screen.capture",@"frame.matchImage"/);
console.log('SDK v2 wait.image absolute deadline, shared example, crop-only image identity, zero/nested probes, failures and bounded native lifecycle source PASS.');
