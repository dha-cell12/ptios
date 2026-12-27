import assert from 'node:assert/strict';
import vm from 'node:vm';
import {readFile} from 'node:fs/promises';
import {readSource} from '../scripts/lib/js-sdk-v2-contract.mjs';
import {matchSpecs,restoreSDKV2FrameMatch} from '../scripts/lib/js-sdk-v2-frame-match-baseline.mjs';
for(const path of Object.keys(matchSpecs.files)){
    const current=await readSource(path),before=restoreSDKV2FrameMatch(current,path);
    assert.notEqual(current,before);assert.equal(restoreSDKV2FrameMatch(before,path),before);
    assert.throws(()=>restoreSDKV2FrameMatch(current+'\n// mutation',path),/complete S3k/);
}
const [bootstrap,args,loader]=await Promise.all(['shared/jsruntime/TLinkJSSDKBootstrap.js','shared/jsruntime/TLinkJSArguments.js','shared/jsruntime/TLinkJSModuleLoader.js'].map(readSource));
const base='Examples-JavaScript-v2/FrameMatch.tl/';
const manifest=JSON.parse(await readSource(base+'manifest.json')),source=await readSource(base+'main.js');
const png=await readFile(new URL('../'+base+'assets/sample.png',import.meta.url));
assert.equal(png.readUInt32BE(16),2);assert.equal(png.readUInt32BE(20),2);
function create(platform='rootfull',execution='native',declared=true,authorized=true){
    const context=vm.createContext({});
    const prepare=vm.runInContext('(function(){var module={exports:{}};'+args+';return module.exports;})()',context);
    const factory=vm.runInContext(bootstrap,context),load=vm.runInContext(loader,context);
    const actualManifest={...manifest,requiredCapabilities:declared?manifest.requiredCapabilities:['screen.capture','image.open']};
    const liveImages=new Set(),liveFrames=new Set();let calls=0,reads=0,next=0,captures=0,opens=0,stopped=null,seen;
    const available=execution==='native';
    const features=Object.fromEntries(manifest.requiredCapabilities.map(name=>[name,{apiAvailable:available,backendAvailable:available,
        authorized:name==='frame.matchImage'?declared&&authorized:available,authorizationCode:declared?'license_required':'permission_denied'}]));
    const host={info:{manifest:actualManifest,runtime:platform,execution},capabilities:{features},stopCode:()=>stopped,
        readModule:path=>{++reads;return {ok:true,code:'ok',id:path,source};},
        imageOpen:()=>{++opens;liveImages.add(++next);return {ok:true,code:'ok',value:{token:next,width:2,height:2,deviceQualified:false}};},
        imageClose:id=>({ok:true,code:'ok',value:{alreadyClosed:!liveImages.delete(id)}}),
        screenCapture:()=>{++captures;liveFrames.add(++next);return {ok:true,code:'ok',value:{token:next,width:64,height:64,pixelFormat:platform==='rootfull'?'BGRA':'RGBA',coordinateSpace:'frame-pixels',ttlMs:5000,deviceQualified:false}};},
        frameClose:id=>({ok:true,code:'ok',value:{alreadyClosed:!liveFrames.delete(id)}}),
        frameMatch:(frame,image,plan)=>{++calls;seen=plan;
            if(!liveFrames.has(frame)||!liveImages.has(image))return {ok:false,code:'expired',retryable:false};
            return {ok:true,code:'ok',value:{matched:true,scorePermille:1000,rect:{x:0,y:0,width:2,height:2,space:'frame-pixels'}}};}};
    return {context,prepare,install:()=>factory(context,host,prepare,load,{},null),calls:()=>calls,reads:()=>reads,
        captures:()=>captures,opens:()=>opens,liveImages,liveFrames,seen:()=>seen,stop:()=>{stopped='cancelled';}};
}
const options={region:{x:0,y:0,width:64,height:64}};
for(const platform of ['rootfull','trollstore']){
    const f=create(platform),entry=f.install(),device=f.context.device;
    const image=device.image.open('sample.png').value,frame=device.screen.capture().value;
    const foreign=create(platform);foreign.install();const outside=foreign.context.device.image.open('sample.png').value;
    for(const forged of [undefined,null,{},Object.assign({},image),Object.create(image),outside,42])
        assert.equal(frame.matchImage(forged,options).code,'owner_mismatch');
    let getter=0;
    for(const bad of [undefined,null,[],{}, {get region(){++getter;return options.region;}}, {...options,minScorePermille:1001},
        {...options,minScorePermille:0.9},{...options,minScorePermille:'900'},{...options,step:0},{...options,step:1.5},
        {...options,step:undefined},{...options,scale:1},{region:{...options.region,space:'native-pixels'}},
        {region:{...options.region,x:-1}},{region:{...options.region,width:0}}])
        assert.equal(frame.matchImage(image,bad).code,'invalid_argument');
    assert.equal(getter,0);assert.equal(f.calls(),0);
    // Script prototype modification cannot intercept the private identity or forge it.
    vm.runInContext('WeakMap.prototype.get=function(){throw Error("must not be called")}; WeakMap.prototype.set=WeakMap.prototype.get;',f.context);
    assert.equal(frame.matchImage(image,options).value.scorePermille,1000);assert.equal(f.seen().minScorePermille,900);
    assert.equal(f.captures(),1);assert.equal(f.opens(),1);assert.equal(image.close().ok,true);
    assert.equal(frame.matchImage(image,options).code,'expired');assert(frame.close().ok);
    const result=entry.run();assert.equal(result.scorePermille,1000);assert.equal(f.liveImages.size,0);assert.equal(f.liveFrames.size,0);
}
const denied=create('rootfull','native',true,false);assert.throws(()=>denied.install(),/license_required/);assert.equal(denied.reads(),0);
const helper=create('rootfull','helper');assert.throws(()=>helper.install(),/unsupported/);assert.equal(helper.reads(),0);
const noIntent=create('trollstore','native',false);noIntent.install();const d=noIntent.context.device;
assert.equal(d.screen.capture().value.matchImage(d.image.open('sample.png').value,options).code,'permission_denied');assert.equal(noIntent.calls(),0);
const [root,ts,kernel,binding]=await Promise.all(['pccontrol/TLinkSDKFrameReadRoot.inc','stream-app/streamd/POCSocketServer.mm',
    'shared/jsruntime/TLinkJSFrameMatch.h','shared/jsruntime/TLinkJSFrameBindings.h'].map(readSource));
const rootPart=root.slice(root.indexOf('// S3k:')),tsPart=ts.slice(ts.indexOf('// BEGIN SDK v2 S3k'),ts.indexOf('// END SDK v2 S3k'));
assert.match(rootPart,/zx_sdkOwnedFrame[\s\S]*matchPixels[\s\S]*zx_sdkOwnedFrameFinal/);
assert.match(tsPart,/TLinkSDKOwnedFrameScan[\s\S]*matchPixels/);
for(const part of [rootPart,tsPart])assert.doesNotMatch(part,/captureStoredFrame|imdecode|TLinkScriptRunTask|TLinkEnsureFrameRGBA|imageWithContentsOfFile/);
assert.match(kernel,/matchRGB<true>[\s\S]*matchRGB<false>/);
assert.match(binding,/invokeMatch[\s\S]*images->acquire[\s\S]*run->matchImage[\s\S]*admitMatchPublication/);
console.log('SDK v2 matchImage opaque identity, strict typed ES5, same common example, no recapture or reread and exact historical inverse PASS.');
