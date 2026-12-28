import assert from 'node:assert/strict';
import vm from 'node:vm';
import {readSource} from '../scripts/lib/js-sdk-v2-contract.mjs';
import {cropSpecs,restoreSDKV2FrameCrop} from '../scripts/lib/js-sdk-v2-frame-crop-baseline.mjs';
import {restoreManagedTrollOCR} from '../scripts/lib/js-sdk-v2-recording-baseline.mjs';
for(const path of Object.keys(cropSpecs.files)){
    const current=await readSource(path),before=restoreSDKV2FrameCrop(current,path);
    assert.notEqual(current,before);assert.equal(restoreSDKV2FrameCrop(before,path),before);
    const isServer=path==='stream-app/streamd/POCSocketServer.mm';
    const expected=isServer?/complete managed SDK OCR production source/:/complete S3l/;
    assert.throws(()=>restoreSDKV2FrameCrop(current+'\n// mutation',path),expected);
    if(isServer){
        const beforeManaged=restoreManagedTrollOCR(current,path);
        assert.notEqual(beforeManaged,current);
        assert.throws(()=>restoreSDKV2FrameCrop(beforeManaged+'\n// mutation',path),/complete S5c/);
    }
}
const [bootstrap,args,loader]=await Promise.all(['shared/jsruntime/TLinkJSSDKBootstrap.js','shared/jsruntime/TLinkJSArguments.js','shared/jsruntime/TLinkJSModuleLoader.js'].map(readSource));
const base='Examples-JavaScript-v2/FrameCrop.tl/';
const manifest=JSON.parse(await readSource(base+'manifest.json')),source=await readSource(base+'main.js');
assert(!manifest.requiredCapabilities.includes('image.open'));
function create(platform='rootfull',execution='native',required=manifest.requiredCapabilities,denied=false){
    const context=vm.createContext({});
    const prepare=vm.runInContext('(function(){var module={exports:{}};'+args+';return module.exports;})()',context);
    const factory=vm.runInContext(bootstrap,context),load=vm.runInContext(loader,context);
    const actualManifest={...manifest,requiredCapabilities:required};
    const frames=new Set(),images=new Map();let next=0,reads=0,crops=0,captures=0,opens=0,matches=0,stopped=null;
    const available=execution==='native';
    const features=Object.fromEntries([...manifest.requiredCapabilities,'image.open'].map(name=>[name,{apiAvailable:available,backendAvailable:available,
        authorized:available&&(required.includes(name)||name.endsWith('.close'))&&!(denied&&name==='frame.crop'),
        authorizationCode:denied?'license_required':'permission_denied'}]));
    const host={info:{manifest:actualManifest,runtime:platform,execution},capabilities:{features},stopCode:()=>stopped,
        readModule:path=>{++reads;return {ok:true,code:'ok',id:path,source};},
        screenCapture:()=>{++captures;frames.add(++next);return {ok:true,code:'ok',value:{token:next,width:64,height:64,pixelFormat:platform==='rootfull'?'BGRA':'RGBA',coordinateSpace:'frame-pixels',ttlMs:5000,deviceQualified:false}};},
        frameClose:id=>({ok:true,code:'ok',value:{alreadyClosed:!frames.delete(id)}}),
        frameCrop:(id,region)=>{
            ++crops;if(!frames.has(id))return {ok:false,code:'expired'};
            if(region.x+region.width>64||region.y+region.height>64)return {ok:false,code:'invalid_argument'};
            if(images.size>=16)return {ok:false,code:'busy'};
            images.set(++next,'frame.crop');return {ok:true,code:'ok',value:{token:next,width:region.width,height:region.height,deviceQualified:false}};
        },
        imageOpen:()=>{++opens;images.set(++next,'image.open');return {ok:true,code:'ok',value:{token:next,width:2,height:2,deviceQualified:false}};},
        imageClose:id=>({ok:true,code:'ok',value:{closed:true,alreadyClosed:!images.delete(id)}}),
        frameMatch:(frame,image,plan)=>{
            ++matches;if(!frames.has(frame)||!images.has(image))return {ok:false,code:'expired'};
            if(!required.includes(images.get(image)))return {ok:false,code:'permission_denied'};
            return {ok:true,code:'ok',value:{matched:true,scorePermille:1000,rect:{...plan.region,space:'frame-pixels'}}};
        }};
    return {context,install:()=>factory(context,host,prepare,load,{},null),reads:()=>reads,crops:()=>crops,captures:()=>captures,
        opens:()=>opens,matches:()=>matches,images,frames,stop:()=>{stopped='cancelled';}};
}
const roi={x:1,y:2,width:3,height:4};
for(const platform of ['rootfull','trollstore']){
    const f=create(platform),entry=f.install(),d=f.context.device,frame=d.screen.capture().value;
    let getters=0;
    for(const invalid of [undefined,null,{},[],{...roi,x:-1},{...roi,width:0},{...roi,height:1.5},{...roi,width:'3'},
        {...roi,space:'native-pixels'},{...roi,clamp:true},{...roi,step:1},{...roi,get x(){++getters;return 1;}}])
        assert.equal(frame.crop(invalid).code,'invalid_argument');
    assert.equal(frame.crop(roi,null).code,'invalid_argument');assert.equal(getters,0);assert.equal(f.crops(),0);
    assert.equal(d.image.open('sample.png').code,'permission_denied');assert.equal(f.opens(),0);
    const cropped=frame.crop(roi);assert(cropped.ok&&Object.isFrozen(cropped.value));assert.equal(cropped.value.width,3);assert.equal(cropped.value.height,4);
    assert.deepEqual(Object.keys(cropped.value).sort(),['close','deviceQualified','height','width']);
    assert.equal(frame.matchImage({...cropped.value},{region:roi}).code,'owner_mismatch');
    assert.equal(frame.matchImage(cropped.value,{region:roi}).value.scorePermille,1000);
    assert.equal(f.captures(),1);assert.equal(f.crops(),1);assert.equal(f.opens(),0);
    assert(frame.close().ok);assert.equal(f.images.size,1);assert.equal(frame.crop(roi).code,'expired');
    const later=d.screen.capture().value;assert.equal(later.matchImage(cropped.value,{region:roi}).code,'ok');
    assert.equal(cropped.value.close().ok,true);assert.equal(cropped.value.close().value.alreadyClosed,true);assert(later.close().ok);
    const result=entry.run();assert(result.matched);assert.equal(f.images.size,0);assert.equal(f.frames.size,0);assert.equal(f.opens(),0);
}
const denied=create('rootfull','native',manifest.requiredCapabilities,true);assert.throws(()=>denied.install(),/license_required/);assert.equal(denied.reads(),0);
const helper=create('rootfull','helper');assert.throws(()=>helper.install(),/unsupported/);assert.equal(helper.reads(),0);
const noCrop=create('trollstore','native',['screen.capture']);noCrop.install();assert.equal(noCrop.context.device.screen.capture().value.crop(roi).code,'permission_denied');
const [root,ts,kernel,binding,bootstrapNative]=await Promise.all(['pccontrol/TLinkSDKImageRoot.inc','stream-app/streamd/POCSocketServer.mm',
    'shared/jsruntime/TLinkJSFrameCrop.h','shared/jsruntime/TLinkJSFrameBindings.h','shared/jsruntime/TLinkJSSDKBootstrap.mm'].map(readSource));
const rootPart=root.slice(root.indexOf('// S3l:')),tsPart=ts.slice(ts.indexOf('// BEGIN SDK v2 S3l'),ts.indexOf('// END SDK v2 S3l'));
assert.match(rootPart,/zx_sdkOwnedFrame[\s\S]*zx_reservePayload[\s\S]*copyCropPixels[\s\S]*zx_sdkOwnedFrameFinal/);
assert.match(tsPart,/TLinkSDKOwnedFrameScan[\s\S]*TLinkSDKCropOwnedImage/);
for(const part of [rootPart,tsPart])assert.doesNotMatch(part,/captureStoredFrame|imdecode|TLinkScriptRunTask|TLinkEnsureFrameRGBA|imageWithContentsOfFile/);
assert.match(kernel,/std::memcpy/);
assert.match(binding,/invokeCrop[\s\S]*run->crop[\s\S]*admitCropPublication/);
assert.match(binding,/imageOriginAllowed[\s\S]*lease.origin==Image::Origin::Asset&&assetDeclared[\s\S]*lease.origin==Image::Origin::Crop&&cropDeclared/);
assert.match(binding,/invokeMatch[\s\S]*!imageOriginAllowed\(lease,assetDeclared,cropDeclared\)/);
assert.match(bootstrapNative,/requiresAnyImageSource[\s\S]*image.open[\s\S]*frame.crop/);
console.log('SDK v2 crop-only common example, exact data ROI, opaque independent handle, provenance, no recapture/reopen and historical inverse PASS.');
