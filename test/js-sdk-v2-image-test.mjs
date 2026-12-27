import assert from 'node:assert/strict';
import vm from 'node:vm';
import {readSource} from '../scripts/lib/js-sdk-v2-contract.mjs';
import {readFile} from 'node:fs/promises';
import {imageSpecs,restoreSDKV2Image} from '../scripts/lib/js-sdk-v2-image-baseline.mjs';
const [bootstrap,args,loader]=await Promise.all(['shared/jsruntime/TLinkJSSDKBootstrap.js','shared/jsruntime/TLinkJSArguments.js','shared/jsruntime/TLinkJSModuleLoader.js'].map(readSource));
for(const path of Object.keys(imageSpecs.files)){
    const current=await readSource(path),before=restoreSDKV2Image(current,path);
    assert.notEqual(current,before);assert.equal(restoreSDKV2Image(before,path),before);
    assert.throws(()=>restoreSDKV2Image(current+'\n// mutation',path),/complete S3j/);
}
const base='Examples-JavaScript-v2/ImageOpen.tl/';
const manifest=JSON.parse(await readSource(base+'manifest.json')),source=await readSource(base+'main.js');
const png=await readFile(new URL('../'+base+'assets/sample.png',import.meta.url));
assert.equal(png.readUInt32BE(16),2);assert.equal(png.readUInt32BE(20),2);
function create(platform='rootfull',execution='native',declared=true,authorized=true){
    const context=vm.createContext({});
    const prepare=vm.runInContext('(function(){var module={exports:{}};'+args+';return module.exports;})()',context);
    const factory=vm.runInContext(bootstrap,context),load=vm.runInContext(loader,context);
    const actualManifest={...manifest,requiredCapabilities:declared?manifest.requiredCapabilities:[]};
    let calls=0,reads=0,stopped=null,token=0;const live=new Set();
    const available=execution==='native';
    const host={info:{manifest:actualManifest,runtime:platform,execution},capabilities:{features:{
        'image.open':{apiAvailable:available,backendAvailable:available,authorized:declared&&authorized,authorizationCode:declared?'license_required':'permission_denied'},
        'image.close':{apiAvailable:available,backendAvailable:available,authorized:available}}},
        stopCode:()=>stopped,readModule:path=>{++reads;return {ok:true,code:'ok',id:path,source};},
        imageOpen:path=>{++calls;assert.equal(path,'sample.png');live.add(++token);return {ok:true,code:'ok',value:{token,width:2,height:2,deviceQualified:false}};},
        imageClose:id=>({ok:true,code:'ok',value:{closed:true,alreadyClosed:!live.delete(id)}})};
    return {context,install:()=>factory(context,host,prepare,load,{},null),calls:()=>calls,reads:()=>reads,live,stop:()=>{stopped='cancelled';}};
}
for(const platform of ['rootfull','trollstore']){
    const f=create(platform),entry=f.install(),open=f.context.device.image.open;
    for(const bad of [undefined,null,{},new String('sample.png'),'', '../sample.png','/sample.png','a//b.png','a\\b.png','a/./b.png','a:b.png','a.png\u0000','a.gif','a.js','a/../b.png','a'.repeat(256)+'.png'])assert.equal(open(bad).code,'invalid_argument');
    assert.equal(open('sample.png',null).code,'invalid_argument');assert.equal(f.calls(),0);
    const h=open('sample.png').value;assert(Object.isFrozen(h));assert.deepEqual(Object.keys(h).sort(),['close','deviceQualified','height','width']);
    assert.equal(h.close(1).code,'invalid_argument');assert.equal(h.close().value.alreadyClosed,false);assert.equal(h.close().value.alreadyClosed,true);
    const value=entry.run();assert.equal(value.width,2);assert.equal(value.height,2);assert.equal(f.live.size,0);
    const owned=open('sample.png').value;f.stop();assert.equal(open('sample.png').code,'cancelled');assert.equal(owned.close().ok,true);assert.equal(f.live.size,0);
}
const helper=create('rootfull','helper');assert.throws(()=>helper.install(),/unsupported/);assert.equal(helper.calls(),0);assert.equal(helper.reads(),0);
const denied=create('rootfull','native',true,false);assert.throws(()=>denied.install(),/license_required/);assert.equal(denied.reads(),0);
const undeclared=create('trollstore','native',false);undeclared.install();assert.equal(undeclared.context.device.image.open('sample.png').code,'permission_denied');assert.equal(undeclared.calls(),0);
const [root,ts,manifestNative,bindings]=await Promise.all(['pccontrol/TLinkSDKImageRoot.inc','stream-app/streamd/TLinkSDKImageTroll.inc','shared/jsruntime/TLinkJSManifest.mm','shared/jsruntime/TLinkJSImageBindings.h'].map(readSource));
assert.match(root,/TLinkImageWork work\(gImageCompute\)[\s\S]*zx_reservePayload[\s\S]*CGImageSourceCreateImageAtIndex[\s\S]*zx_renderBGRAFromCGImage/);
assert.match(ts,/TLinkImageWork work\(sTLinkVisionCompute\)[\s\S]*sTLinkVisionMemory.reserve[\s\S]*TLinkRGBADataFromCGImage/);
for(const body of [root,ts])assert.doesNotMatch(body,/openStoredImage\(|imageWithContentsOfFile|sTLinkImages\.publish|zx_storeImageLocked|TLinkScriptRunTask/);
assert.match(manifestNative,/imageAssetAtRelativePath:[\s\S]*walk\.open\(_rootFD,relativePath,stop,error,@"assets"\)[\s\S]*walk\.recheck/);
assert.match(bindings,/invokeOpen[\s\S]*TLinkNativeDeadline\(5\)[\s\S]*admitPublication/);
console.log('SDK v2 owned image ES5, same example, no token/path tunnel, manifest/helper refusal and exact S3j inverse PASS.');
