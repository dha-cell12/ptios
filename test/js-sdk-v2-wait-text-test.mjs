import assert from 'node:assert/strict';
import vm from 'node:vm';
import {readSource} from '../scripts/lib/js-sdk-v2-contract.mjs';
const [waitSource,argsSource,bootstrap,loader]=await Promise.all(['shared/jsruntime/TLinkJSWait.js','shared/jsruntime/TLinkJSArguments.js','shared/jsruntime/TLinkJSSDKBootstrap.js','shared/jsruntime/TLinkJSModuleLoader.js'].map(readSource));
const region={x:0,y:0,width:335,height:120,space:'frame-pixels'}, options={region};
function rig(){
    const context=vm.createContext({});
    const prepare=vm.runInContext('(function(){var module={exports:{}};'+argsSource+';return module.exports;})()',context);
    const factory=vm.runInContext(waitSource,context);
    const state={now:100,stop:null,matched:false,captures:0,ocr:0,closes:0,live:0,probes:[],sleeps:[],events:[],hook:null,error:null,clockHook:null,denied:null,badReply:false};
    const host={stopCode:()=>state.stop,waitClock:()=>{if(state.clockHook)state.clockHook();return {ok:true,value:state.now};},sleep:ms=>{
        assert.equal(state.live,0);state.sleeps.push(ms);state.now+=ms;return {ok:true};},
        waitTextProbe:(ocr,search,deadline)=>{
            assert.equal(state.live,0);state.live++;state.captures++;state.events.push('capture');state.probes.push({ocr:JSON.parse(JSON.stringify(ocr)),search:JSON.parse(JSON.stringify(search)),deadline});
            try{state.ocr++;state.events.push('ocr');if(state.hook)state.hook();return state.error?{ok:false,code:state.error}:{ok:true,value:state.badReply?{text:'private'}:state.matched};}
            finally{state.live--;state.closes++;state.events.push('close');}
        }};
    const api=factory(host,prepare,names=>{assert(names.includes('wait.text')||names.includes('wait.until'));return state.denied?{ok:false,code:state.denied}:{ok:true};},null,null);
    return {context,api,state,prepare};
}
{
    const {api,state}=rig();state.matched=true;
    const result=api.text('READY',options,{timeoutMs:0});assert(result.ok&&result.value.kind==='text'&&result.value.attempts===1);
    assert.deepEqual(state.probes,[{ocr:{region:{x:0,y:0,width:335,height:120},language:'eng',psm:7,scaleUp:2,thresholdMode:0,whitelist:''},search:{expected:'READY',matchMode:'contains',caseMode:'exact',minConfidence:null},deadline:0}]);
    assert.deepEqual(state.events,['capture','ocr','close']);assert.equal(state.live,0);
    for(const name of ['text','expected','confidence','frame','token','rect','point'])assert.equal(result.value[name],undefined);
}
{
    const {api,state}=rig();state.hook=()=>{if(state.probes.length===3)state.matched=true;};
    const result=api.text('Tiếng Việt',{...options,language:'vie+eng',matchMode:'equals',caseMode:'ascii-insensitive',minConfidence:80},{timeoutMs:1000,intervalMs:20});
    assert(result.ok&&result.value.attempts===3&&result.value.elapsedMs===40);assert(state.probes.every(p=>p.deadline===1100&&p.search.minConfidence===80&&p.search.matchMode==='equals'&&p.ocr.language==='vie+eng'));
    assert.deepEqual(state.sleeps,[20,20]);assert.equal(state.captures,state.closes);
}
{
    const {api,state}=rig();const result=api.text('x',options,{timeoutMs:25,intervalMs:20});
    assert.equal(result.code,'timeout');assert.equal(result.value.attempts,2);assert.equal(result.value.elapsedMs,25);
    assert.deepEqual(state.probes.map(p=>p.deadline),[125,125]);assert.deepEqual(state.sleeps,[20,5]);
}
{
    const {api,state}=rig();state.matched=true;let nested;
    assert(api.until(()=>{nested=api.text('x',options,{timeoutMs:0});return nested.ok;},{timeoutMs:25}).ok);
    assert.equal(state.probes[0].deadline,125);assert.equal(nested.value.attempts,1);
    assert.equal(api.until(()=>api.text('x',options,{timeoutMs:0}),{timeoutMs:0}).code,'timeout');assert.equal(state.probes.length,1);
}
{
    const {api,state}=rig();state.error='timeout';const early=api.text('x',options,{timeoutMs:50});assert.equal(early.code,'timeout');assert.equal(early.value,undefined);
    state.hook=()=>{state.now+=50;};const hit=api.text('x',options,{timeoutMs:50});assert.equal(hit.code,'timeout');assert.equal(hit.value.attempts,1);assert.equal(state.closes,2);
}
{
    const {api,state}=rig();let clocks=0;state.clockHook=()=>{if(++clocks===3)state.now+=1;};
    const result=api.text('x',options,{timeoutMs:1});assert.equal(result.code,'timeout');assert.equal(result.value.attempts,1);assert.equal(state.probes.length,0);
}
for(const code of ['busy','cancelled','license_required','permission_denied','expired','context_changed','output_limit','backend_unavailable','ocr_model_missing','ocr_model_corrupt','ocr_language_unsupported','ocr_engine_init_failed','outcome_uncertain']){
    const {api,state}=rig();state.error=code;const result=api.text('x',options,{timeoutMs:1000});assert.equal(result.code,code);assert.equal(state.captures,1);assert.equal(state.closes,1);assert.deepEqual(state.sleeps,[]);
}
{
    const {api,state}=rig();state.badReply=true;assert.equal(api.text('x',options).code,'backend_unavailable');assert.equal(state.closes,1);
    state.badReply=false;state.matched=true;state.hook=()=>{state.stop='cancelled';};assert.equal(api.text('x',options).code,'cancelled');assert.equal(state.closes,2);
    state.stop='cancelled';assert.equal(api.text('x',options).code,'cancelled');assert.equal(state.captures,2);
}
{
    const {api,state,context}=rig();let getters=0;
    for(const bad of [null,undefined,{},42,'','a\0b','\ud800','é'.repeat(257),'a'.repeat(513),{toString(){getters++;return 'x';}}])assert.equal(api.text(bad,options).code,'invalid_argument');
    for(const bad of [undefined,null,[],{}, {...options,region:{...region,space:'native-pixels'}},{...options,region:{...region,x:8191,width:2}},
        {...options,region:{x:8190,y:8190,width:1,height:1}},{...options,psm:3},{...options,scaleUp:8},{...options,language:'../eng'},
        {...options,matchMode:'regex'},{...options,matchMode:'startsWith'},{...options,caseMode:'ignoreCase'},{...options,minConfidence:-1},{...options,minConfidence:1.5},{...options,minConfidence:'60'},
        {...options,caseSensitive:false},{...options,get matchMode(){getters++;return 'contains';}},{...options,[Symbol('z')]:1},{get region(){getters++;return region;}}])
        assert.equal(api.text('x',bad).code,'invalid_argument');
    for(const bad of [null,[],{timeoutMs:-1},{intervalMs:0},{timeoutMs:1.5},{get timeoutMs(){getters++;return 1;}},{[Symbol('z')]:1}])assert.equal(api.text('x',options,bad).code,'invalid_argument');
    assert.equal(getters,0);assert.equal(state.captures,0);state.denied='permission_denied';assert.equal(api.text('x',options).code,'permission_denied');assert.equal(state.captures,0);
    state.denied=null;state.matched=true;vm.runInContext('String.prototype.charCodeAt=function(){throw Error("mutated")};Math.min=function(){throw Error("mutated")};',context);
    assert(api.text('é',options,{timeoutMs:0}).ok);
}
const base='Examples-JavaScript-v2/WaitText.tl/';const manifest=JSON.parse(await readSource(base+'manifest.json')),source=await readSource(base+'main.js'),scenario=JSON.parse(await readSource(base+'scenario.json'));
function boot(platform,execution='native',required=manifest.requiredCapabilities,enabled=false,denied=false){
    const context=vm.createContext({});const prepare=vm.runInContext('(function(){var module={exports:{}};'+argsSource+';return module.exports;})()',context);
    const factory=vm.runInContext(bootstrap,context),load=vm.runInContext(loader,context),wait=vm.runInContext(waitSource,context);
    const available=execution==='native',features=Object.fromEntries(manifest.requiredCapabilities.map(name=>[name,{apiAvailable:available,backendAvailable:available,
        authorized:available&&required.includes(name)&&!(denied&&name==='wait.text'),authorizationCode:denied?'license_required':'permission_denied'}]));
    let calls=0,reads=0,now=100,closed=0;
    const host={info:{manifest:{...manifest,requiredCapabilities:required},runtime:platform,execution},capabilities:{features},stopCode:()=>null,waitClock:()=>({ok:true,value:now}),sleep:ms=>{now+=ms;return {ok:true};},
        readModule:path=>{reads++;return {ok:true,code:'ok',id:path,source:path==='main.js'?source:JSON.stringify({...scenario,enabled})};},
        waitTextProbe:(ocr,search,deadline)=>{assert.equal(ocr.region.width,335);assert.equal(search.expected,scenario.expected);assert(deadline>=now);calls++;closed++;return {ok:true,value:calls>=2};}};
    return {context,install:()=>factory(context,host,prepare,load,{},wait),stats:()=>({calls,reads,closed})};
}
for(const platform of ['rootfull','trollstore']){
    const preview=boot(platform);assert(preview.install().run().preview);assert.equal(preview.stats().calls,0);
    const enabled=boot(platform,'native',manifest.requiredCapabilities,true);const result=enabled.install().run();assert(result.ok&&result.value.attempts===2&&enabled.stats().calls===2&&enabled.stats().closed===2);
    const noIntent=boot(platform,'native',['module.require','screen.capture','ocr.tesseract']);noIntent.install();assert.equal(noIntent.context.device.wait.text('x',options).code,'permission_denied');assert.equal(noIntent.stats().calls,0);
}
const helper=boot('rootfull','helper');assert.throws(()=>helper.install(),/unsupported/);assert.equal(helper.stats().calls,0);
const denied=boot('rootfull','native',manifest.requiredCapabilities,false,true);assert.throws(()=>denied.install(),/license_required/);
const [binding,probe,native]=await Promise.all(['shared/jsruntime/TLinkJSFrameBindings.h','shared/jsruntime/TLinkJSWaitTextProbe.h','shared/jsruntime/TLinkJSSDKBootstrap.mm'].map(readSource));
const section=binding.slice(binding.indexOf('inline NSDictionary *invokeWaitTextProbe'),binding.indexOf('inline NSDictionary *invokeCrop'));
assert.match(section,/imageProbeDeadline[\s\S]*const Stop captureStop=\[&\]\{return budgetCode\(stop,child\);\};[\s\S]*run->capture[\s\S]*ocrDeadline[\s\S]*observeOCRText[\s\S]*NSJSONSerialization[\s\S]*admitOCRProbe/);
assert.match(probe,/run\.ocr[\s\S]*matchOCRText[\s\S]*admitOCRPublication[\s\S]*guard\.close[\s\S]*admitOCRProbe/);
assert.match(native,/host\[@"waitTextProbe"\][\s\S]*@"wait.text",@"screen.capture",@"ocr.tesseract"[\s\S]*Frame::invokeWaitTextProbe/);
console.log('SDK v2 wait.text literal data/options, same example, private bounded native probe, nested/zero/timeout and no OCR text leak PASS.');
