import assert from 'node:assert/strict';
import vm from 'node:vm';
import {readSource} from '../scripts/lib/js-sdk-v2-contract.mjs';
const [args,bootstrap,loader,wait]=await Promise.all(['shared/jsruntime/TLinkJSArguments.js','shared/jsruntime/TLinkJSSDKBootstrap.js','shared/jsruntime/TLinkJSModuleLoader.js','shared/jsruntime/TLinkJSWait.js'].map(readSource));
const base='Examples-JavaScript-v2/FrameOCR.tl/';
const manifest=JSON.parse(await readSource(base+'manifest.json')),source=await readSource(base+'main.js'),scenario=JSON.parse(await readSource(base+'scenario.json'));
const roi={x:0,y:0,width:335,height:120,space:'frame-pixels'};
function boot(platform, execution='native', declared=manifest.requiredCapabilities, enabled=false, denied=false){
    const context=vm.createContext({}),prepare=vm.runInContext('(function(){var module={exports:{}};'+args+';return module.exports;})()',context);
    const factory=vm.runInContext(bootstrap,context),load=vm.runInContext(loader,context),waitFactory=vm.runInContext(wait,context);
    const available=execution==='native',features=Object.fromEntries(['module.require','screen.capture','frame.close','ocr.tesseract'].map(name=>[name,
        {apiAvailable:available,backendAvailable:available,authorized:available&&declared.includes(name)&&!(denied&&name==='ocr.tesseract'),authorizationCode:denied?'license_required':'permission_denied'}]));
    let calls=0,captures=0,closes=0,reads=0,live=false,last=null,stopped=null,outcome=null;
    const host={info:{manifest:{...manifest,requiredCapabilities:declared},runtime:platform,execution},capabilities:{features},stopCode:()=>stopped,
        readModule:path=>{reads++;return {ok:true,code:'ok',id:path,source:path==='main.js'?source:JSON.stringify({...scenario,enabled})};},
        screenCapture:()=>{captures++;live=true;return {ok:true,value:{token:27,width:1080,height:1920,pixelFormat:'BGRA',deviceQualified:false}};},
        frameClose:id=>{assert.equal(id,27);closes++;let already=!live;live=false;return {ok:true,value:{alreadyClosed:already}};},
        frameOCR:(id,plan)=>{assert.equal(id,27);if(!live)return {ok:false,code:'expired'};calls++;last=JSON.parse(JSON.stringify(plan));
            return outcome?{ok:false,code:outcome}:{ok:true,value:{engine:'tesseract',text:'Tiếng Việt\n12',confidence:85.25}};}};
    return {context,prepare,install:()=>factory(context,host,prepare,load,{},waitFactory),stop:code=>{stopped=code;},fault:code=>{outcome=code;},stats:()=>({calls,captures,closes,reads,live,last})};
}
for(const platform of ['rootfull','trollstore']){
    const preview=boot(platform);assert(preview.install().run().preview);assert.equal(preview.stats().captures,0);
    const enabled=boot(platform,'native',manifest.requiredCapabilities,true);assert(enabled.install().run().ok);
    assert.equal(enabled.stats().captures,1);assert.equal(enabled.stats().calls,1);assert.equal(enabled.stats().closes,1);assert(!enabled.stats().live);
    const b=boot(platform);b.install();const f=b.context.device.screen.capture({ttlMs:5000}).value;assert(Object.isFrozen(f)&&f.token===undefined);
    assert(f.ocr({region:roi}).ok);assert.deepEqual(b.stats().last,{region:{x:0,y:0,width:335,height:120},language:'eng',psm:7,scaleUp:2,thresholdMode:0,whitelist:''});
    let getters=0;for(const bad of [null,[],{}, {region:{...roi,width:0}},{region:{...roi,space:'native-pixels'}},{region:{...roi,width:4000000}},{region:roi,psm:3},
        {region:roi,scaleUp:1.5},{region:roi,scaleUp:5},{region:roi,thresholdMode:-1},{region:roi,oem:1},{region:roi,language:'../eng'},{region:roi,language:'eng\n'},
        {region:roi,language:'eng+eng'},{region:roi,language:'eng+vie+jpn+kor'},{region:roi,language:'ENG'},{region:roi,language:'eng++vie'},
        {region:roi,whitelist:'a\0b'},{region:roi,whitelist:'\ud800'},{region:roi,whitelist:'é'.repeat(129)},{region:roi,whitelist:[]},
        {region:roi,[Symbol('x')]:1},{get region(){getters++;return roi;}},{region:roi,get language(){getters++;return 'eng';}}])
        assert.equal(f.ocr(bad).code,'invalid_argument',JSON.stringify(Object.keys(bad??{})));
    assert.equal(f.ocr({region:roi},1).code,'invalid_argument');assert.equal(getters,0);assert.equal(b.stats().calls,1);
    assert(f.ocr({region:roi,language:'vie+eng',whitelist:'0123é',psm:6,scaleUp:1,thresholdMode:2}).ok);
    assert.equal(b.stats().captures,1);assert.equal(b.stats().calls,2);
    for(const error of ['busy','cancelled','output_limit','timeout','expired','context_changed','license_required','backend_unavailable','ocr_model_missing','ocr_model_corrupt','ocr_language_unsupported','ocr_engine_init_failed']){b.fault(error);assert.equal(f.ocr({region:roi}).code,error);}
    b.fault(null);b.stop('cancelled');const prior=b.stats().calls;assert.equal(f.ocr({region:roi}).code,'cancelled');assert.equal(b.stats().calls,prior);
    b.stop(null);assert(f.close().ok);assert.equal(f.ocr({region:roi}).code,'expired');assert.equal(b.stats().captures,1);
    const noIntent=boot(platform,'native',['module.require','screen.capture','frame.close']);noIntent.install();assert.equal(noIntent.context.device.screen.capture().value.ocr({region:roi}).code,'permission_denied');assert.equal(noIntent.stats().calls,0);
}
const helper=boot('rootfull','helper');assert.throws(()=>helper.install(),/unsupported/);assert.equal(helper.stats().captures,0);
const denied=boot('rootfull','native',manifest.requiredCapabilities,false,true);assert.throws(()=>denied.install(),/license_required/);
const [native,binding]=await Promise.all(['shared/jsruntime/TLinkJSSDKBootstrap.mm','shared/jsruntime/TLinkJSFrameBindings.h'].map(readSource));
assert.match(native,/host\[@"frameOCR"\][\s\S]*@"screen.capture",@"ocr.tesseract"[\s\S]*Frame::invokeOCR/);
const ocr=binding.slice(binding.indexOf('inline NSDictionary *invokeOCR'),binding.indexOf('inline bool readImagePlan'));
assert.match(ocr,/ocrDeadline[\s\S]*run->ocr[\s\S]*NSJSONSerialization[\s\S]*admitOCRPublication/);assert.doesNotMatch(ocr,/capture\(|task\(/);
console.log('SDK v2 frame.ocr strict data/options, shared preview/native example, ownership/manifest, no recapture and typed result source PASS.');
