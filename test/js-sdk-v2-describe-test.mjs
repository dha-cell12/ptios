import assert from 'node:assert/strict';
import vm from 'node:vm';
import {readSource} from '../scripts/lib/js-sdk-v2-contract.mjs';
const [args,bootstrap,loader,wait]=await Promise.all(['shared/jsruntime/TLinkJSArguments.js','shared/jsruntime/TLinkJSSDKBootstrap.js','shared/jsruntime/TLinkJSModuleLoader.js','shared/jsruntime/TLinkJSWait.js'].map(readSource));
const base='Examples-JavaScript-v2/ScreenDescribe.tl/',manifest=JSON.parse(await readSource(base+'manifest.json')),source=await readSource(base+'main.js'),scenario=JSON.parse(await readSource(base+'scenario.json'));
function boot(platform,{execution='native',required=manifest.requiredCapabilities,optional=manifest.optionalCapabilities,enabled=false,denied=false,ocrDenied=false}={}){
    const context=vm.createContext({}),prepare=vm.runInContext('(function(){var module={exports:{}};'+args+';return module.exports;})()',context);
    const factory=vm.runInContext(bootstrap,context),load=vm.runInContext(loader,context),waitFactory=vm.runInContext(wait,context);
    const all=[...manifest.requiredCapabilities,...manifest.optionalCapabilities],available=execution==='native';
    const features=Object.fromEntries(all.map(name=>[name,{apiAvailable:name==='module.require'||available,backendAvailable:name==='module.require'||available,
        authorized:(name==='module.require'||available)&&[...required,...optional].includes(name)&&!(denied&&name==='screen.describe')&&!(ocrDenied&&name==='ocr.tesseract'),
        authorizationCode:denied&&name==='screen.describe'||ocrDenied&&name==='ocr.tesseract'?'license_required':'permission_denied'}]));
    let calls=0,reads=0,last=null,stopped=null;
    const host={info:{manifest:{...manifest,requiredCapabilities:required,optionalCapabilities:optional},runtime:platform,execution},capabilities:{features},stopCode:()=>stopped,
        readModule:path=>{reads++;return {ok:true,code:'ok',id:path,source:path==='main.js'?source:JSON.stringify({...scenario,enabled})};},
        screenDescribe:options=>{calls++;last=JSON.parse(JSON.stringify(options));return {ok:true,code:'ok',value:{schema:'screen_describe_v2',version:2,status:'partial',atomic:false,uiStateVerified:false,
            capture:{width:100,height:80,retained:false,released:true},geometry:{capturePixels:{width:100,height:80},uiMapping:'unsupported'},ax:{status:'unsupported'},context:{status:'unsupported'},
            ocr:options.ocr?{status:'success',text:'literal'}:{status:'skipped'},inlineImageStatus:'unsupported'}};}};
    return {context,install:()=>factory(context,host,prepare,load,{},waitFactory),stop:code=>{stopped=code;},stats:()=>({calls,reads,last})};
}
const ocr={region:{x:1,y:2,width:30,height:10}};
for(const platform of ['rootfull','trollstore']){
    let b=boot(platform);assert(b.install().run().preview);assert.equal(b.stats().calls,0);
    b=boot(platform,{enabled:true});const result=b.install().run();assert(result.ok&&!result.value.atomic&&result.value.capture.released&&result.value.ax.status==='unsupported');assert.equal(b.stats().calls,1);
    b=boot(platform);b.install();const d=b.context.device;
    assert(d.screen.describe().ok);assert.deepEqual(b.stats().last,{timeoutMs:3000,maxOutputBytes:65536,ocr:null,ocrTimeoutMs:1500});
    assert(d.screen.describe({timeoutMs:4000,maxOutputBytes:8192,ocr,ocrTimeoutMs:25}).ok);
    assert.deepEqual(b.stats().last,{timeoutMs:4000,maxOutputBytes:8192,ocr:{region:{x:1,y:2,width:30,height:10},language:'eng',psm:7,scaleUp:2,thresholdMode:0,whitelist:''},ocrTimeoutMs:25});
    let getters=0;const calls=b.stats().calls;
    for(const bad of [null,[],true,{timeoutMs:49},{timeoutMs:4001},{timeoutMs:true},{timeoutMs:300.5},{maxOutputBytes:8191},{maxOutputBytes:65537},{ocr:true},{ocr:{}},{ocrTimeoutMs:25},
        {ocr,ocrTimeoutMs:24},{ocr,ocrTimeoutMs:3001},{ocr:{region:{x:8191,y:0,width:2,height:1}}},{ocr:{region:{x:0,y:0,width:1001,height:1000}}},
        {ocr:{region:ocr.region,language:'../x'}},{ax:true},{retainFrame:true},{frameId:3},{path:'x'},{get ocr(){getters++;return ocr;}},
        {ocr:{get region(){getters++;return ocr.region;}}}, {[Symbol('x')]:true}])assert.equal(d.screen.describe(bad).code,'invalid_argument');
    assert.equal(d.screen.describe({},{}).code,'invalid_argument');assert.equal(getters,0);assert.equal(b.stats().calls,calls);
    b.stop('cancelled');assert.equal(d.screen.describe().code,'cancelled');assert.equal(b.stats().calls,calls);
    b=boot(platform,{optional:[]});b.install();assert(b.context.device.screen.describe().ok);
    assert.equal(b.context.device.screen.describe({ocr}).code,'permission_denied');assert.equal(b.stats().calls,1);
    b=boot(platform,{ocrDenied:true});b.install();assert.equal(b.context.device.screen.describe({ocr}).code,'license_required');assert.equal(b.stats().calls,0);
    b=boot(platform,{required:['module.require','screen.capture']});b.install();assert.equal(b.context.device.screen.describe().code,'permission_denied');assert.equal(b.stats().calls,0);
}
let b=boot('rootfull',{execution:'helper'});assert.throws(()=>b.install(),/unsupported/);assert.equal(b.stats().reads,0);
b=boot('trollstore',{denied:true});assert.throws(()=>b.install(),/license_required/);assert.equal(b.stats().reads,0);
const [binding,probe,native]=await Promise.all(['shared/jsruntime/TLinkJSDescribeBindings.h','shared/jsruntime/TLinkJSDescribeProbe.h','shared/jsruntime/TLinkJSSDKBootstrap.mm'].map(readSource));
assert.match(binding,/screen\.capture[\s\S]*screen\.describe[\s\S]*ocr\.tesseract[\s\S]*TLinkNativeBudget::IsolatedOutput[\s\S]*describeObservation[\s\S]*run->capture[\s\S]*run->ocr/);
assert.match(probe,/admitDescribe[\s\S]*capture\(\)[\s\S]*storedGeometry[\s\S]*readOCR\(frame\.token\)[\s\S]*storedGeometry[\s\S]*guard\.close/);
assert.match(native,/host\[@"screenDescribe"\][\s\S]*Frame::invokeDescribe/);
assert(!/executeRawPayload|TLinkDescribeRun|FrameForId|base64EncodedString|sourceFrameId/.test(binding+probe));
console.log('SDK v2 screen.describe strict data-only options, explicit OCR capability, shared preview and one-frame typed partial observation PASS.');
