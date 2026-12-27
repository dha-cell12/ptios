import assert from 'node:assert/strict';
import vm from 'node:vm';
import {readSource} from '../scripts/lib/js-sdk-v2-contract.mjs';
const [args,bootstrap,loader,wait]=await Promise.all(['shared/jsruntime/TLinkJSArguments.js','shared/jsruntime/TLinkJSSDKBootstrap.js','shared/jsruntime/TLinkJSModuleLoader.js','shared/jsruntime/TLinkJSWait.js'].map(readSource));
const base='Examples-JavaScript-v2/ScreenDescribeContext.tl/',manifest=JSON.parse(await readSource(base+'manifest.json')),source=await readSource(base+'main.js'),scenario=JSON.parse(await readSource(base+'scenario.json'));
function boot(platform,{execution='native',required=manifest.requiredCapabilities,optional=manifest.optionalCapabilities,enabled=false,frontDenied=false,frontUnsupported=false,ocrDenied=false,observation='equal',fault=null}={}){
    const context=vm.createContext({}),prepare=vm.runInContext('(function(){var module={exports:{}};'+args+';return module.exports;})()',context);
    const factory=vm.runInContext(bootstrap,context),load=vm.runInContext(loader,context),waitFactory=vm.runInContext(wait,context);
    const all=[...manifest.requiredCapabilities,...manifest.optionalCapabilities],available=execution==='native';
    const features=Object.fromEntries(all.map(name=>{const backend=name==='module.require'||available&&!(name==='app.frontmost'&&frontUnsupported);
        return [name,{apiAvailable:backend,backendAvailable:backend,authorized:backend&&[...required,...optional].includes(name)&&
            !(name==='app.frontmost'&&frontDenied)&&!(name==='ocr.tesseract'&&ocrDenied),authorizationCode:(frontDenied&&name==='app.frontmost'||ocrDenied&&name==='ocr.tesseract')?'license_required':'permission_denied'}];}));
    let calls=0,reads=0,last=null,stopped=null;
    const provider=platform==='rootfull'?'springboard_in_process':'sbs_direct_display_identifier';
    function endpoint(bundleId,start){return {ok:true,status:bundleId===null?'unknown':'observed',code:'ok',bundleId,source:provider,
        startedMonoMs:start,firstObservedMonoMs:start+1,observedMonoMs:start+2,completedMonoMs:start+3};}
    const host={info:{manifest:{...manifest,requiredCapabilities:required,optionalCapabilities:optional},runtime:platform,execution},capabilities:{features},stopCode:()=>stopped,
        readModule:path=>{reads++;return {ok:true,code:'ok',id:path,source:path==='main.js'?source:JSON.stringify({...scenario,enabled})};},
        appFrontmost:()=>{throw Error('screen.describe must use private typed native path');},
        screenCapture:()=>{throw Error('screen.describe must own its native capture');},
        screenDescribe:options=>{
            calls++;last=JSON.parse(JSON.stringify(options));
            if(fault)return {ok:false,code:fault,retryable:false};
            const before=endpoint(observation==='unknown'?null:'com.example.front',100);
            const after=endpoint(observation==='changed'?'com.example.other':observation==='unknown'?null:'com.example.front',110);
            const included=options.foreground===true,consistency=observation==='equal'?'endpoints_equal_unverified':observation==='changed'?'context_changed':'unknown';
            return {ok:true,code:'ok',value:{schema:'screen_describe_v2',version:2,status:included&&observation==='changed'?'context_changed':'partial',
                consistency:included&&observation==='equal'?'foreground_endpoints_equal_unverified':included?consistency:'unknown',
                atomic:false,uiStateVerified:false,deviceQualified:false,capture:{width:100,height:80,retained:false,released:true},
                geometry:{capturePixels:{width:100,height:80},uiMapping:'unsupported'},ax:{status:'unsupported'},
                context:included?{status:observation==='changed'?'context_changed':'partial',consistency,before,after,captureStartedMonoMs:104,captureCompletedMonoMs:109,
                    atomic:false,uiStateVerified:false,pixelOwnershipVerified:false}:{status:'unsupported'},
                ocr:options.ocr?{status:'success',text:'literal'}:{status:'skipped'},inlineImageStatus:'unsupported'}};}};
    return {context,install:()=>factory(context,host,prepare,load,{},waitFactory),stop:code=>{stopped=code;},stats:()=>({calls,reads,last})};
}
for(const platform of ['rootfull','trollstore']){
    let b=boot(platform);assert(b.install().run().preview);assert.equal(b.stats().calls,0);
    b=boot(platform,{enabled:true});const result=b.install().run();assert(result.ok&&result.value.capture.released&&!result.value.atomic&&result.value.context.consistency==='endpoints_equal_unverified'&&!result.value.context.pixelOwnershipVerified);
    assert.equal(b.stats().calls,1);assert.equal(b.stats().last.foreground,true);assert.equal(result.value.ax.status,'unsupported');
    b=boot(platform);b.install();const d=b.context.device;
    assert.deepEqual(JSON.parse(JSON.stringify(d.screen.describe().value.context)),{status:'unsupported'});
    assert.deepEqual(b.stats().last,{timeoutMs:3000,maxOutputBytes:65536,ocr:null,ocrTimeoutMs:1500});assert(d.screen.describe({foreground:false}).ok);assert.equal(b.stats().last.foreground,undefined);
    const ocr={region:{x:0,y:0,width:20,height:20}};
    assert(d.screen.describe({foreground:true,ocr,ocrTimeoutMs:50}).ok);assert.equal(b.stats().last.foreground,true);assert.deepEqual(b.stats().last.ocr.region,ocr.region);
    let getters=0;const count=b.stats().calls;
    for(const bad of [{foreground:null},{foreground:1},{foreground:'true'},{foreground:undefined},{foreground:{}},{foreground:[]},
        {get foreground(){getters++;return true;}},{foreground:true,[Symbol('x')]:1},{foreground:true,ocr:{region:{x:-1,y:0,width:2,height:2}}},{context:true},{foreground:true,ax:true},{foreground:true,retainFrame:true}])
        assert.equal(d.screen.describe(bad).code,'invalid_argument');
    assert.equal(getters,0);assert.equal(b.stats().calls,count);
    const baseRequired=manifest.requiredCapabilities.filter(name=>name!=='app.frontmost');
    b=boot(platform,{required:baseRequired,optional:[]});b.install();
    assert(b.context.device.screen.describe().ok);assert(b.context.device.screen.describe({foreground:false}).ok);
    assert.equal(b.context.device.screen.describe({foreground:true}).code,'permission_denied');assert.equal(b.stats().calls,2);
    b=boot(platform,{required:baseRequired,optional:['app.frontmost'],frontDenied:true});b.install();
    assert.equal(b.context.device.screen.describe({foreground:true}).code,'license_required');assert.equal(b.stats().calls,0);
    b=boot(platform,{required:baseRequired,optional:['app.frontmost'],frontUnsupported:true});b.install();
    assert.equal(b.context.device.screen.describe({foreground:true}).code,'unsupported');assert.equal(b.stats().calls,0);
    b=boot(platform,{ocrDenied:true});b.install();assert(b.context.device.screen.describe({foreground:true}).ok);
    assert.equal(b.context.device.screen.describe({foreground:true,ocr}).code,'license_required');assert.equal(b.stats().calls,1);
    for(const observation of ['changed','unknown']){
        b=boot(platform,{observation});b.install();const r=b.context.device.screen.describe({foreground:true});
        assert(r.ok&&!r.value.context.pixelOwnershipVerified&&!r.value.context.atomic&&r.value.context.consistency===(observation==='changed'?'context_changed':'unknown'));
        assert(r.value.context.before.observedMonoMs<=r.value.context.captureStartedMonoMs);
        assert(r.value.context.captureCompletedMonoMs<=r.value.context.after.startedMonoMs);
        for(const key of ['pid','raw','path','frameId','token','pixels'])assert.equal(r.value.context.before[key],undefined);
    }
    for(const fault of ['owner_mismatch','context_changed','cancelled','license_required','expired']){
        b=boot(platform,{fault});b.install();assert.equal(b.context.device.screen.describe({foreground:true}).code,fault);assert.equal(b.stats().calls,1);
    }
}
let b=boot('rootfull',{execution:'helper'});assert.throws(()=>b.install(),/unsupported/);assert.equal(b.stats().reads,0);
b=boot('trollstore',{frontDenied:true});assert.throws(()=>b.install(),/license_required/);assert.equal(b.stats().reads,0);
const [binding,probe,native]=await Promise.all(['shared/jsruntime/TLinkJSDescribeBindings.h','shared/jsruntime/TLinkJSDescribeProbe.h','shared/jsruntime/TLinkJSSDKBootstrap.mm'].map(readSource));
assert.match(binding,/app\.frontmost[\s\S]*describeObservation[\s\S]*run->capture/);
assert.match(probe,/readForeground\(0\)[\s\S]*capture\(\)[\s\S]*readForeground\(frame\.token\)[\s\S]*readOCR\(frame\.token\)/);
assert.match(native,/host\[@"screenDescribe"\][\s\S]*Frame::invokeDescribe[\s\S]*appProvider,frontmostRunBound/);
assert(!/executeRawPayload|TLinkDescribeRun|TLinkResolvePidForBundleId|FrameForId|base64EncodedString|sourceFrameId/.test(binding+probe));
console.log('SDK v2 screen.describe opt-in foreground context, old shape preserved, manifest/strict options, one capture bracket/no raw metadata and shared preview PASS (Node).');
