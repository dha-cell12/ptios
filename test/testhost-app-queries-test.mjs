import assert from 'node:assert/strict';
import {readFile} from 'node:fs/promises';
import vm from 'node:vm';
const source=await readFile(new URL('../test/fixtures/legacy-js-v1/testhost/AppQueries.js',import.meta.url),'utf8');
const query=(operation,extra={})=>({schema:'app_query_v1',version:1,operation,status:'partial',complete:false,verified:false,deviceQualified:false,readOnly:true,items:[],...extra});
const run=(changes={})=>{
 let saved;let calls=0;
 const forbidden=()=>{throw new Error('unexpected side effect/fallback');};
 const device={listRunningApps:options=>{assert.equal(options.limit,64);++calls;return {ok:true,query:query('running',{items:[{bundleId:'test.private-app',pid:12,executable:'Fixture',state:'unknown',verified:false}]})};},
  canHandleURL:(url,options)=>{assert.equal(url,'tlink-testhost-qualification-probe:');assert.equal(options.limit,1);++calls;return {ok:true,query:query('urlHandler',{status:'unsupported',canHandle:null})};},
  openApp:forbidden,killApp:forbidden,openUrl:forbidden,runTask:forbidden,listBundles:forbidden,frontMostAppId:forbidden,
  writeJSON:(path,value)=>{assert.equal(path,'qualification/testhost-app-queries.json');saved=JSON.parse(JSON.stringify(value));},...changes};
 vm.runInNewContext(source,{device},{timeout:1000});assert.ok(saved);assert.equal(saved.device_verified,false);assert.equal(saved.qualification_complete,false);
 assert.equal(saved.complete,false);assert.equal(saved.independent_verification,false);assert.doesNotMatch(JSON.stringify(saved),/test\.private-app|Fixture|"pid"/);return {saved,calls};
};
assert.equal(run().saved.status,'PARTIAL');
assert.equal(run().saved.inventory_count,1);
assert.equal(run({listRunningApps:undefined,canHandleURL:undefined}).calls,0);
for(const extra of [{complete:true},{verified:true},{deviceQualified:true},{readOnly:false},{items:new Array(65).fill({})},{status:'unsupported',items:[{}]}]){
 assert.equal(run({listRunningApps:()=>({ok:true,query:query('running',extra)})}).saved.status,'FAIL');
}
assert.equal(run({canHandleURL:()=>({ok:true,query:query('urlHandler',{status:'partial',canHandle:true})})}).saved.status,'FAIL');
assert.equal(run({listRunningApps:()=>({ok:false,error:'app_query_cancelled'})}).saved.status,'PARTIAL');
console.log('A2b2 TestHost companion passed: explicit local query only, bounded partial/unsupported contract, no launch/kill/raw fallback, metadata counts only and never device-qualified.');
