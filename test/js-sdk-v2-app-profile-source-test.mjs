import assert from 'node:assert/strict';
import vm from 'node:vm';
import {readSource} from '../scripts/lib/js-sdk-v2-contract.mjs';
for(const [example,method] of [['AppList','list'],['RunningApps','running']]){
  const source=await readSource('Examples-JavaScript-v2/'+example+'.tl/main.js');
  const value={items:[{bundleId:'PRIVATE_APP_CANARY',pid:987654321,path:'/PRIVATE_PATH_CANARY'}],
    rejectedCount:2,ambiguousCount:3,truncated:true,startedMonoMs:100,completedMonoMs:120};
  const logs=[];let calls=0;
  const context={module:{exports:null},console:{log:(...args)=>logs.push(args)},
    device:{runtime:{apiVersion:2},app:{[method]:options=>{assert.equal(options.limit,16);++calls;return {ok:true,value};}}}};
  vm.runInNewContext(source,context);
  assert.equal(calls,1);assert.equal(context.module.exports,value);assert.equal(logs.length,2);
  const text=JSON.stringify(logs);
  assert.doesNotMatch(text,/PRIVATE_APP_CANARY|PRIVATE_PATH_CANARY|987654321|bundleId/);
  assert.deepEqual(JSON.parse(JSON.stringify(logs[0][1])),{count:1,rejected:2,ambiguous:3,truncated:true,elapsedMs:20});
}
console.log('P2 AppList/RunningApps canonical examples: counts-only logs and unchanged typed exports PASS.');
