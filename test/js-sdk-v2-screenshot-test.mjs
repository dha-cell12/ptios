import assert from 'node:assert/strict';
import vm from 'node:vm';
import {readSource} from '../scripts/lib/js-sdk-v2-contract.mjs';
const [args,bootstrap,loader,wait]=await Promise.all(['shared/jsruntime/TLinkJSArguments.js','shared/jsruntime/TLinkJSSDKBootstrap.js','shared/jsruntime/TLinkJSModuleLoader.js','shared/jsruntime/TLinkJSWait.js'].map(readSource));
const base='Examples-JavaScript-v2/Screenshot.tl/',manifest=JSON.parse(await readSource(base+'manifest.json')),source=await readSource(base+'main.js'),scenario=JSON.parse(await readSource(base+'scenario.json'));
function boot(platform,execution='native',required=manifest.requiredCapabilities,enabled=false,denied=false){
    const context=vm.createContext({}),prepare=vm.runInContext('(function(){var module={exports:{}};'+args+';return module.exports;})()',context);
    const factory=vm.runInContext(bootstrap,context),load=vm.runInContext(loader,context),waitFactory=vm.runInContext(wait,context);
    const available=execution==='native',features=Object.fromEntries(manifest.requiredCapabilities.map(name=>[name,{apiAvailable:available,backendAvailable:available,
        authorized:available&&required.includes(name)&&!(denied&&name==='screen.screenshot'),authorizationCode:denied?'license_required':'permission_denied'}]));
    const files=new Set();let calls=0,captures=0,closes=0,reads=0,last=null,stopped=null,fault=null;
    const host={info:{manifest:{...manifest,requiredCapabilities:required},runtime:platform,execution},capabilities:{features},stopCode:()=>stopped,
        readModule:path=>{reads++;return {ok:true,code:'ok',id:path,source:path==='main.js'?source:JSON.stringify({...scenario,enabled})};},
        screenScreenshot:options=>{
            calls++;last=JSON.parse(JSON.stringify(options));if(files.has(options.path))return {ok:false,code:'context_changed',reason:'destination_exists',retryable:false};
            if(fault)return {ok:false,code:fault,effect:fault==='outcome_uncertain'?'maybe_created':undefined,retryable:false};
            captures++;closes++;files.add(options.path);return {ok:true,code:'ok',value:{format:options.format,width:options.region?.width??1080,height:options.region?.height??1920,bytesWritten:1000,created:true,mode:'createExclusive',atomic:true,crashDurable:false}};
        }};
    return {context,install:()=>factory(context,host,prepare,load,{},waitFactory),stop:code=>{stopped=code;},fault:code=>{fault=code;},stats:()=>({calls,captures,closes,reads,last,files:files.size})};
}
for(const platform of ['rootfull','trollstore']){
    const preview=boot(platform);assert(preview.install().run().preview);assert.equal(preview.stats().calls,0);
    const enabled=boot(platform,'native',manifest.requiredCapabilities,true);const r=enabled.install().run();assert(r.ok&&r.value.format==='png'&&r.value.created&&r.value.width===320&&r.value.height===200);
    assert.equal(enabled.stats().captures,1);assert.equal(enabled.stats().closes,1);for(const key of ['bytes','base64','path','pixel','token','id'])assert.equal(r.value[key],undefined);
    const b=boot(platform);b.install();const d=b.context.device;assert(d.screen.screenshot({path:'capture.png'}).ok);
    assert.deepEqual(b.stats().last,{path:'capture.png',format:'png',quality:85,region:null});
    assert.equal(d.screen.screenshot({path:'capture.png'}).reason,'destination_exists');assert.equal(b.stats().captures,1);
    assert(d.screen.screenshot({path:'folder/x.jpeg',format:'jpeg',quality:90,region:{x:1,y:2,width:100,height:80}}).ok);
    assert.deepEqual(b.stats().last,{path:'folder/x.jpeg',format:'jpeg',quality:90,region:{x:1,y:2,width:100,height:80}});
    let getters=0;const prior=b.stats().calls;
    for(const bad of [undefined,null,[],{}, {path:'/capture.png'},{path:'../capture.png'},{path:'folder/../x.png'},{path:'a\\b.png'},{path:'x:y.png'},
        {path:'folder/.ptios-sdk-stage-test.png'},{path:'X.PNG'},{path:'x.jpg'},{path:'x.png',format:'jpeg'},{path:'x.png',quality:85},{path:'x.jpeg',format:'jpeg',quality:0},
        {path:'x.jpeg',format:'jpeg',quality:1.5},{path:'x.png',format:'gif'},{path:'x.png',overwrite:true},{path:'x.png',album:true},
        {path:'x.png',region:{x:8191,y:0,width:2,height:1}},{path:'x.png',region:{x:0,y:0,width:3000,height:3000}},{path:'x.png',region:{x:0,y:0,width:1,height:2,space:'native-pixels'}},
        {path:'x.png',get quality(){getters++;return 85;}},{get path(){getters++;return 'x.png';}},{path:'x.png',[Symbol('x')]:1}])assert.equal(d.screen.screenshot(bad).code,'invalid_argument');
    assert.equal(d.screen.screenshot({path:'x.png'},1).code,'invalid_argument');assert.equal(getters,0);assert.equal(b.stats().calls,prior);
    b.fault('outcome_uncertain');const unknown=d.screen.screenshot({path:'new.png'});assert.equal(unknown.code,'outcome_uncertain');assert.equal(unknown.effect,'maybe_created');assert.equal(b.stats().calls,prior+1);
    b.stop('cancelled');assert.equal(d.screen.screenshot({path:'new.png'}).code,'cancelled');assert.equal(b.stats().calls,prior+1);
    const noIntent=boot(platform,'native',['module.require','screen.capture']);noIntent.install();assert.equal(noIntent.context.device.screen.screenshot({path:'x.png'}).code,'permission_denied');assert.equal(noIntent.stats().calls,0);
    const noCapture=boot(platform,'native',['module.require','screen.screenshot']);noCapture.install();assert.equal(noCapture.context.device.screen.screenshot({path:'x.png'}).code,'permission_denied');assert.equal(noCapture.stats().calls,0);
}
const helper=boot('rootfull','helper');assert.throws(()=>helper.install(),/unsupported/);assert.equal(helper.stats().calls,0);
const denied=boot('rootfull','native',manifest.requiredCapabilities,false,true);assert.throws(()=>denied.install(),/license_required/);
const [binding,probe,native,encoder]=await Promise.all(['shared/jsruntime/TLinkJSScreenshotBindings.h','shared/jsruntime/TLinkJSScreenshotProbe.h','shared/jsruntime/TLinkJSSDKBootstrap.mm','shared/jsruntime/TLinkJSFrameScreenshotDarwin.h'].map(readSource));
assert.match(binding,/Storage::Admission[\s\S]*quota->reserve[\s\S]*captureScreenshot[\s\S]*run->capture[\s\S]*ocrDeadline[\s\S]*run->encodeScreenshot[\s\S]*initWithBytesNoCopy[\s\S]*createScreenshotAtRelativePath[\s\S]*createUncertain/);
assert.match(probe,/run\.admitScreenshotProbe[\s\S]*capture\(\)[\s\S]*encode\(frame.token\)[\s\S]*guard\.close[\s\S]*admitScreenshotProbe/);
assert.match(encoder,/CGDataConsumerCreate[\s\S]*CGImageDestinationCreateWithDataConsumer[\s\S]*CGImageDestinationFinalize[\s\S]*Image::inspect/);
assert.match(native,/host\[@"screenScreenshot"\][\s\S]*Frame::invokeScreenshot/);
console.log('SDK v2 screenshot strict relative path/PNG/JPEG/ROI, shared preview, native exclusive transaction and uncertainty PASS.');
