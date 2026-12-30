import assert from 'node:assert/strict';
import vm from 'node:vm';
import {readSource} from '../scripts/lib/js-sdk-v2-contract.mjs';

const [args,bootstrap,loader,wait,nativeSource,manifestSource]=await Promise.all([
  'shared/jsruntime/TLinkJSArguments.js','shared/jsruntime/TLinkJSSDKBootstrap.js',
  'shared/jsruntime/TLinkJSModuleLoader.js','shared/jsruntime/TLinkJSWait.js',
  'shared/jsruntime/TLinkJSSDKBootstrap.mm','shared/jsruntime/TLinkJSManifest.mm'].map(readSource));
const caps=['screen.coordinateBasis','screen.capture','frame.geometry','storage.sha256'];
const basis={ok:true,code:'ok',value:{schema:'screen_coordinate_basis_v2',uiToFixedQuarterTurnsClockwise:1,touchMappingVerified:false,captureMappingVerified:false}};
const geometry={ok:true,code:'ok',value:{schema:'frame_geometry_v2',capturePixels:{width:40,height:80},pixelFormat:'BGRA',touchMappingVerified:false,captureMappingVerified:false}};
const digest={ok:true,code:'ok',value:{schema:'storage_sha256_v2',algorithm:'sha256',sha256:'ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad',sizeBytes:'3',atomic:false,deviceQualified:false}};
const opaque='never-visible-frame-token';
function boot(execution='native',declared=caps,{inconsistent=false,stopCode=null,missingFrame=false}={}){
  const context=vm.createContext({});
  const prepare=vm.runInContext('(function(){var module={exports:{}};'+args+';return module.exports;})()',context);
  const calls=[], features=Object.fromEntries(caps.map(cap=>[cap,{apiAvailable:true,
    backendAvailable:execution==='native'||cap==='storage.sha256',
    authorized:(execution==='native'||cap==='storage.sha256')&&(inconsistent||declared.includes(cap)),authorizationCode:'permission_denied'}]));
  let closed=false;
  const host={info:{manifest:{entry:'main.js',requiredCapabilities:[],optionalCapabilities:declared},runtime:'rootfull',execution},capabilities:{features},
    stopCode:()=>stopCode,readModule:()=>{throw Error('Unexpected module read');},
    screenCoordinateBasis:input=>{assert.equal(input.length,0);calls.push('basis');return basis;},
    screenCapture:()=>{calls.push('capture');return {ok:true,value:{token:opaque,width:40,height:80,pixelFormat:'BGRA',coordinateSpace:'frame-pixels',ttlMs:1000,deviceQualified:false}};},
    frameClose:token=>{assert.equal(token,opaque);closed=true;calls.push('close');return {ok:true,value:{closed:true}};},
    storageRead:(id,path)=>{assert.equal(id,94);calls.push(['digest',path]);return digest;}};
  if(!missingFrame)host.frameGeometry=token=>{assert.equal(token,opaque);calls.push('geometry');return closed?{ok:false,code:'expired',retryable:false}:geometry;};
  vm.runInContext(bootstrap,context)(context,host,prepare,vm.runInContext(loader,context),{},vm.runInContext(wait,context));
  return {device:context.device,calls,setStop:code=>{stopCode=code;}};
}
function fail(result,code){assert.equal(result.ok,false);assert.equal(result.code,code);assert.equal(result.retryable,false);assert.equal(Object.hasOwn(result,'value'),false);}
let b=boot();
assert.equal(b.device.screen.coordinateBasis(),basis);fail(b.device.screen.coordinateBasis(1),'invalid_argument');
const opened=b.device.screen.capture().value;assert(Object.isFrozen(opened));assert.equal(opened.token,undefined);assert(!JSON.stringify(opened).includes(opaque));
assert.equal(opened.geometry(),geometry);assert.equal(opened.geometry.call({token:'forged'}),geometry);
fail(opened.geometry({}),'invalid_argument');assert(opened.close().ok);fail(opened.geometry(),'expired');
assert.equal(b.device.storage.sha256('fixture.txt'),digest);
for(const p of [null,'','/var/private','../outside','x/../y','x//y','x\\y','x\0y',{},new String('x')])fail(b.device.storage.sha256(p),'invalid_argument');
fail(b.device.storage.sha256('fixture.txt',true),'invalid_argument');
assert.deepEqual(b.calls,['basis','capture','geometry','geometry','close','geometry',['digest','fixture.txt']]);
b.setStop('cancelled');fail(b.device.screen.coordinateBasis(),'cancelled');fail(opened.geometry(),'cancelled');fail(b.device.storage.sha256('fixture.txt'),'cancelled');
assert.equal(b.calls.length,7);
b=boot('native',['screen.capture'],{inconsistent:true});const noDecl=b.device.screen.capture().value;
fail(b.device.screen.coordinateBasis(),'permission_denied');fail(noDecl.geometry(),'permission_denied');fail(b.device.storage.sha256('x'),'permission_denied');
assert.deepEqual(b.calls,['capture']);
b=boot('helper');fail(b.device.screen.coordinateBasis(),'unsupported');fail(b.device.screen.capture(),'unsupported');assert.equal(b.device.storage.sha256('fixture.txt'),digest);
b=boot('native',caps,{missingFrame:true});fail(b.device.screen.capture().value.geometry(),'unsupported');
assert.match(nativeSource,/host\[@"screenCoordinateBasis"\][\s\S]*?Device::availability\(deviceProvider,TLinkJSSDK::Operation::ScreenGeometry\)/);
assert.match(nativeSource,/host\[@"frameGeometry"\][\s\S]*?@"screen.capture",@"frame.geometry"[\s\S]*?Frame::invokeFrameGeometry/);
assert.match(manifestSource,/if\(\[operation isEqual:@"sha256"\]\)[\s\S]*?walk\.open\(_rootFD,relativePath,stop,&error\)[\s\S]*?digestReadOnlyDescriptor\(walk\.fd\(\),snapshot[\s\S]*?sameFileStat\(snapshot,current\)/);
// Keep the platform-negative state isolated in the actual Apple fixture,
// including when the Windows checker cannot execute the JSC program.
const frameFixture=await readSource('test/js-sdk-v2-frame-geometry-runtime-test.mm');
assert.match(frameFixture,/Fixture rootLane,trollLane;[\s\S]*?Fixture &f=rootPlatform\?rootLane:trollLane;[\s\S]*?assert\(f\.auth==F::Code::OK&&f\.mode==Fixture::Normal[\s\S]*?TLinkJSSDKCapabilities\(platform,@"native"\)/);
assert.match(frameFixture,/f\.auth=F::Code::Unsupported;[\s\S]*?blocked\[@"authorizationCode"\] isEqual:@"unsupported"[\s\S]*?assert\(!execute\(denied,/);
console.log('SDK v2 P3b and managed SHA256 JS: explicit capabilities, same owned closure, expired handles, no hidden recapture/cross-space mapping or storage path escape PASS.');

// Actual canonical on-disk examples, separately controlled host results.
for(const name of ['ScreenCoordinateBasis','FrameGeometry','StorageDigest']){
  const code=await readSource('Examples-JavaScript-v2/'+name+'.tl/main.js');
  const module={exports:null};let capture=0,closed=0,reads=0;
  const frameValue={schema:'frame_geometry_v2',capturePixels:{width:40,height:80},pixelFormat:'BGRA',coordinateSpace:'frame-pixels',touchMappingVerified:false,captureMappingVerified:false,atomic:false,deviceQualified:false};
  const basisValue={schema:'screen_coordinate_basis_v2',status:'observed',coordinateConvention:'continuous_edges',uiToFixedQuarterTurnsClockwise:1,touchMappingVerified:false,captureMappingVerified:false,physicalMappingVerified:false,atomic:false,deviceQualified:false};
  const mock={screen:{coordinateBasis:()=>{reads++;return {ok:true,value:basisValue};},capture:opts=>{assert.equal(opts.ttlMs,5000);capture++;return {ok:true,value:{width:40,height:80,pixelFormat:'BGRA',geometry:()=>{reads++;return {ok:true,value:frameValue};},close:()=>{closed++;return {ok:true,value:{closed:true}};}}};}},storage:{sha256:path=>{assert.equal(path,'fixture.txt');reads++;return digest;}}};
  vm.runInNewContext(code,{device:mock,module,console:{log(){}}});
  assert.equal(module.exports,name==='ScreenCoordinateBasis'?basisValue:name==='FrameGeometry'?frameValue:digest.value);
  assert.deepEqual([capture,closed,reads],name==='FrameGeometry'?[1,1,1]:[0,0,1]);
}
console.log('SDK v2 P3b canonical examples: exact one owned frame/disposal, metadata observation and known SHA256 PASS (controlled Node).');
