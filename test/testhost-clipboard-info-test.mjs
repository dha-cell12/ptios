import assert from 'node:assert/strict';
import {readFile} from 'node:fs/promises';
import vm from 'node:vm';
const source=await readFile(new URL('../test/fixtures/legacy-js-v1/testhost/ClipboardInfo.js',import.meta.url),'utf8');
const metadata=extra=>({schema:'clipboard_info_v1',version:1,status:'partial',availability:'unsupported',source:'not_observed',accessPolicy:'runtime_context_unqualified',
 contentIncluded:false,rawTypeIdentifiersIncluded:false,deviceQualified:false,verified:false,complete:false,changeCount:null,itemCount:null,reportedEmpty:null,
 samplesAgree:null,representationKinds:[],representationKindsKnown:false,...extra});
const closedCapabilities={apiAvailable:true,metadataReadSupported:false,remoteSupported:false,deviceQualified:false,
 contentReadSupported:false,imageDimensionsSupported:false,postWriteVerificationSupported:false};
const run=(changes={})=>{let saved,calls=0,forbiddenCalls=0;const forbidden=()=>{++forbiddenCalls;throw new Error('content/mutation fallback called');};
 const device={runtimeInfo:()=>({clipboardInfo:{...closedCapabilities}}),
  clipboardInfo:()=>{++calls;return {ok:true,clipboardInfo:metadata()};},getClipboard:forbidden,setClipboard:forbidden,getClipboardImage:forbidden,
  runTask:forbidden,keyboard:forbidden,writeJSON:(path,value)=>{assert.equal(path,'qualification/testhost-clipboard-info.json');saved=JSON.parse(JSON.stringify(value));},...changes};
 vm.runInNewContext(source,{device},{timeout:1000});assert.equal(forbiddenCalls,0);assert.ok(saved);assert.equal(saved.device_verified,false);assert.equal(saved.qualification_complete,false);
 assert.equal(saved.independent_verification,false);assert.equal(saved.content_included,false);assert.doesNotMatch(JSON.stringify(saved),/private-secret|changeCount|itemCount|representationKinds/);return {saved,calls};};
assert.equal(run().saved.availability,'unsupported');assert.equal(run().saved.status,'PARTIAL');
assert.equal(run({runtimeInfo:()=>({clipboardInfo:{apiAvailable:false}})}).calls,0);
assert.equal(run({clipboardInfo:undefined}).saved.availability,'api_unavailable');
for(const key of Object.keys(closedCapabilities).filter(key=>key!=='apiAvailable')){
 for(const invalid of [true,undefined]){
  const observed=run({runtimeInfo:()=>({clipboardInfo:{...closedCapabilities,[key]:invalid}})});
  assert.equal(observed.calls,0,key);assert.equal(observed.saved.status,'FAIL',key);
 }
}
for(const extra of [{availability:'available'},{contentIncluded:true},{deviceQualified:true},{verified:true},{complete:true},{changeCount:'0'},{itemCount:'0'},
 {reportedEmpty:true},{samplesAgree:true},{representationKinds:['private-secret']},{representationKindsKnown:true},{source:'UIPasteboard_metadata_only'}]){
 assert.equal(run({clipboardInfo:()=>({ok:true,clipboardInfo:metadata(extra)})}).saved.status,'FAIL');
}
assert.equal(run({clipboardInfo:()=>({ok:false,error:'clipboard_info_cancelled'})}).saved.status,'PARTIAL');
console.log('C1b TestHost companion passed: closed runtime policy is unsupported, no content/fallback, false capability/data rejection and status-only PARTIAL report. No device clipboard accessed.');
