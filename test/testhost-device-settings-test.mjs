import assert from 'node:assert/strict';
import {readFile} from 'node:fs/promises';
import vm from 'node:vm';
const source=await readFile(new URL('../test/fixtures/legacy-js-v1/testhost/DeviceSettings.js',import.meta.url),'utf8');
function field(status,value){return {status,value,readSupported:status!=='unsupported',writeSupported:false,verified:false,deviceQualified:false,samplesAgree:status==='available'?true:status==='inconsistent'?false:null};}
function fixture(){return {schema:'device_settings_v1',version:1,status:'partial',readOnly:true,atomic:false,cache:'none',startedMonoMs:100,completedMonoMs:101,
 brightness:{...field('available',0.25),unit:'normalized_0_1'},lowPowerMode:field('available',false),absoluteVolume:field('unsupported',null),
 rotationLock:field('unsupported',null),autoBrightness:field('unsupported',null),timezone:field('unsupported',null),volumeKind:'unsupported_no_audio_route_or_category_observed'};}
function run(value){let saved;const device={settings:()=>({ok:true,settings:value}),writeJSON:(path,report)=>{assert.equal(path,'qualification/testhost-device-settings.json');saved=JSON.parse(JSON.stringify(report));return {ok:true};}};
 let failed=false;try{vm.runInNewContext(source,{device,console:{log(){}},isFinite},{timeout:1000});}catch{failed=true;}return {saved,failed};}
assert.equal(run(fixture()).failed,false);
for(const status of ['unsupported','unavailable','inconsistent']){const value=fixture();value.brightness={...field(status,null),unit:'normalized_0_1'};assert.equal(run(value).failed,false);}
for(const mutate of [v=>v.version=true,v=>v.atomic=true,v=>v.readOnly=false,v=>v.completedMonoMs=99,v=>v.brightness.value=1.01,v=>v.brightness.value=NaN,
 v=>v.brightness.verified=true,v=>v.brightness.deviceQualified=true,v=>v.rotationLock=field('available',true),v=>v.lowPowerMode.value=1,
 v=>v.brightness.writeSupported=true,v=>v.brightness.readSupported=false,v=>v.lowPowerMode.status='inconsistent']){
 const value=fixture();mutate(value);const result=run(value);assert.equal(result.failed,true);assert.equal(result.saved.status,'FAIL');}
const report=run(fixture()).saved;assert.equal(report.status,'PARTIAL');assert.equal(report.device_verified,false);assert.equal(report.qualification_complete,false);
console.log('S2a qualification companion passed: read-only/units/range/unsupported/inconsistent states and no false setter/device verification. No device executed.');
