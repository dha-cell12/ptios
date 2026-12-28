import assert from 'node:assert/strict';
import vm from 'node:vm';
import {readFile} from 'node:fs/promises';
const source=await readFile(new URL('../test/fixtures/legacy-js-v1/testhost/DescribeScreen.js',import.meta.url),'utf8');
function run({wrongFrame=false,recapture=false,atomic=false,timeout=false,cleanup=false,wrongContext=false}={}){
 let frame='A',released=0,saved;
 const base={ok:true,bundle_id:wrongContext?'other':'com.tlinkauto.testhost',partial:false,truncated:false,context_changed:false};
 const device={
  uiFind:()=>({...base,found:true,match_count:1,element:{value:JSON.stringify({schema:'tlink_testhost_state_v1',active_touches:0,frame,build_sha:'fixture',ios:'fixture',viewport:{}})}}),
  tapElement(selector){if(selector.identifier.endsWith('reset'))frame='A';if(selector.identifier.endsWith('toggleFrame'))frame='B';return {...base,tapped:true};},
  describeScreen:()=>({ok:true,schema:'screen_describe_v1',atomic,uiStateVerified:false,status:'partial',consistency:'endpoints_equal_unverified',
   capture:{retained:true,sourceFrameId:7,width:8,height:8,status:'success'},geometry:{frameId:wrongFrame?8:7,pixelsVerified:true,status:'partial'},
   ax:{status:'partial'},ocr:timeout?{ok:false,status:'timeout'}:{ok:true,status:'success',sourceFrameId:7,text:'FRAME A'}}),
  ocrFrame:(identifier,options)=>{assert.equal(identifier,7);assert.equal(options.psm,3);return {ok:true,text:recapture?'FRAME B':'FRAME A'};},
  releaseFrame(identifier){assert.equal(identifier,7);released++;return {ok:!cleanup};},
  writeJSON(path,report){assert.equal(path,'qualification/testhost-screen-describe.json');saved=JSON.parse(JSON.stringify(report));return {ok:true};}
 };
 let failed=false;try{vm.runInNewContext(source,{device,console:{log(){}}},{timeout:3000});}catch{failed=true;}
 return {saved,released,failed};
}
for(const options of [{},{timeout:true}]){const result=run(options);assert.equal(result.saved.status,'PARTIAL');assert.equal(result.released,1);assert.equal(result.failed,false);assert.equal(result.saved.device_verified,false);}
for(const options of [{wrongFrame:true},{recapture:true},{atomic:true},{cleanup:true},{wrongContext:true}]){const result=run(options);assert.equal(result.saved.status,'FAIL');assert.equal(result.failed,true);if(!options.wrongContext)assert.equal(result.released,1);}
console.log('D1 TestHost companion passed: frame identity, optional timeout/partial, false atomic/context/recapture rejection and owned cleanup. No device run.');
