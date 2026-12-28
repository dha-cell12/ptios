import assert from 'node:assert/strict';
import vm from 'node:vm';
import {readFile} from 'node:fs/promises';
const source=await readFile(new URL('../test/fixtures/legacy-js-v1/testhost/SystemStatus.js',import.meta.url),'utf8');
function run(fault){
 const value={schema:'system_status_v1',version:1,status:'partial',atomic:false,cache:'none',startedMonoMs:10,completedMonoMs:11,byteEncoding:'uint64_decimal_string',
  memory:{physicalBytes:{status:'available',value:'18446744073709551615',unit:'byte'},availableBytes:{status:'unsupported',value:null}},
  storage:{status:'available',unit:'byte',totalBytes:'100',freeBytes:'0',availableBytes:'0'},uptime:{unit:'second'},
  battery:{monitoringEnabled:{value:false},levelPercent:{value:null},charging:{value:null}},services:[{source:'not_observed',status:'unknown',observedMonoMs:null,verified:false}]};
 if(fault==='number')value.memory.physicalBytes.value=2**60;
 if(fault==='memory')value.memory.availableBytes={status:'available',value:'100'};
 if(fault==='battery')value.battery.levelPercent.value=0;
 if(fault==='stale')value.services[0].status='running';
 if(fault==='identifier')value.serialNumber='private';
 if(fault==='clock')value.completedMonoMs=9;
 let saved,failed=false;
 const device={systemStatus:()=>({ok:true,systemStatus:value}),writeJSON(path,report){assert.equal(path,'qualification/testhost-system-status.json');saved=JSON.parse(JSON.stringify(report));return {ok:true};}};
 if(fault==='unsupported')delete device.systemStatus;
 try{vm.runInNewContext(source,{device,console:{log(){}}},{timeout:3000});}catch{failed=true;}
 return {saved,failed};
}
const good=run();assert.equal(good.saved.status,'PARTIAL');assert.equal(good.saved.device_verified,false);assert.equal(good.saved.qualification_complete,false);assert.equal(good.failed,false);
for(const fault of ['number','memory','battery','stale','identifier','clock','unsupported']){const result=run(fault);assert.equal(result.saved.status,'FAIL',fault);assert.equal(result.failed,true,fault);assert.equal(result.saved.systemStatus,null);}
console.log('S1 qualification companion passed: units/precision, unknown battery and unobserved services, no false freshness or available RAM, identifier/clock/capability faults. No device run.');
