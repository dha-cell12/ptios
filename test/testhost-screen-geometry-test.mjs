import assert from 'node:assert/strict';
import vm from 'node:vm';
import {readFile} from 'node:fs/promises';
const script=await readFile(new URL('../test/fixtures/legacy-js-v1/testhost/ScreenGeometry.js',import.meta.url),'utf8');
function run({mutated=false,wrongPixels=false,fakeVerified=false,acceptUI=false,cleanupFails=false,wrongContext=false}={}){
 let calls=0,saved,released=0;
 const snapshot={schema:'screen_geometry_v2',generation:1,scale:2,orientation:'unknown',orientationSource:'unavailable',uiMapping:'unsupported',verified:false,pixelsVerified:true,capturePixels:{width:780,height:1688}};
 const device={
  uiFind:()=>({ok:true,bundle_id:wrongContext?'other':'com.tlinkauto.testhost',partial:false,truncated:false,context_changed:false,found:true,match_count:1,element:{value:JSON.stringify({schema:'tlink_testhost_state_v1',viewport:{orientation:'portrait'},build_sha:'fixture',ios:'fixture'})}}),
  captureFrame:()=>({ok:true,id:1,width:780,height:1688}),
  screenGeometry(options={}){
   calls++;if(options.convert?.from==='ui_points')return {ok:acceptUI};
   return {ok:true,geometry:{...snapshot,generation:mutated&&calls>=4?2:1,verified:fakeVerified,
    capturePixels:{width:wrongPixels?800:780,height:1688},...(options.convert?{converted:[390,844]}:{})}};
  },
  releaseFrame(id){assert.equal(id,1);released++;return {ok:!cleanupFails};},
  writeJSON(path,report){assert.equal(path,'qualification/testhost-screen-geometry.json');saved=JSON.parse(JSON.stringify(report));return {ok:true};}
 };
 let failed=false;try{vm.runInNewContext(script,{device,console:{log(){}}},{timeout:3000});}catch{failed=true;}
 return {saved,released,failed};
}
const good=run();assert.equal(good.saved.status,'PARTIAL');assert.equal(good.released,1);assert.equal(good.failed,false);
assert.equal(good.saved.device_verified,false);assert.equal(good.saved.cases.at(-1).status,'SKIP');
for(const fault of [{mutated:true},{wrongPixels:true},{fakeVerified:true},{acceptUI:true},{cleanupFails:true},{wrongContext:true}]){
 const result=run(fault);assert.equal(result.failed,true,JSON.stringify(fault));assert.equal(result.saved.status,'FAIL');
 if(!fault.wrongContext)assert.equal(result.released,1);
}
console.log('G1 TestHost companion passed: partial/unsupported stays explicit; wrong pixels/context, mutation, fake verification, UI bypass and cleanup faults rejected. No device executed.');
