import assert from 'node:assert/strict';
import vm from 'node:vm';
import {readFile} from 'node:fs/promises';
const header=await readFile(new URL('../shared/TLinkSmartWaitPrelude.h',import.meta.url),'utf8');
const prelude=header.match(/R"TLINKWAIT\(\r?\n([\s\S]*?)\r?\n\)TLINKWAIT"/)[1];
const script=await readFile(new URL('../test/fixtures/legacy-js-v1/testhost/SmartWait.js',import.meta.url),'utf8');
function run({ackOnly=false,incomplete=false,late=false}={}){
  let now=0,due=null,written=null;
  const state={schema:'tlink_testhost_state_v1',generation:1,revision:1,active_touches:0,delayed_visible:false,delay_pending:false,build_sha:'fixture',ios:'fixture',viewport:{}};
  const base={ok:true,bundle_id:'com.tlinkauto.testhost',pid:1,partial:false,truncated:false,context_changed:false};
  function update(){if(due!==null&&now>=due){due=null;state.delay_pending=false;state.delayed_visible=true;state.revision++;}}
  const device={
    uiTreeCapability:()=>({runtime:'fixture'}),
    shouldStop:()=>false,
    sleep(seconds){now+=seconds*1000;update();return {ok:true};},
    uiTree:()=>({...base,partial:incomplete}),
    uiFind(selector){update();if(selector.identifier.endsWith('state'))return {...base,partial:incomplete,found:true,match_count:1,element:{value:JSON.stringify(state)}};
      if(!selector.identifier.endsWith('delayed'))return {...base,found:true,match_count:1,element:{}};
      return {...base,partial:incomplete,found:state.delayed_visible,match_count:state.delayed_visible?1:0,element:{}};},
    tapElement(selector){
      if(!ackOnly){
        if(selector.identifier.endsWith('.delay')){state.delay_pending=true;state.delayed_visible=false;due=now+500;}
        if(selector.identifier.endsWith('.hideDelay')){state.delayed_visible=false;state.delay_pending=false;due=null;}
        if(selector.identifier.endsWith('.reset')){state.generation++;state.delayed_visible=false;state.delay_pending=false;if(!late)due=null;}
        state.revision++;
      }
      return {...base,tapped:true};
    },
    writeJSON(path,report){assert.equal(path,'qualification/testhost-smart-wait.json');written=JSON.parse(JSON.stringify(report));return {ok:true};}
  };
  class FixtureDate extends Date {static now(){return now;}}
  const context=vm.createContext({device,Date:FixtureDate,console:{log(){}}});
  vm.runInContext(prelude,context,{timeout:3000});
  let failed=false;try{vm.runInContext(script,context,{timeout:3000});}catch{failed=true;}
  return {written,failed};
}
const good=run();assert.equal(good.failed,false);assert.equal(good.written.status,'PASS');assert.equal(good.written.cases.length,3);
for(const fault of [{ackOnly:true},{incomplete:true},{late:true}]){
  const result=run(fault);assert.equal(result.failed,true);assert.equal(result.written.status,'FAIL');
}
console.log('TestHost Smart Wait passed: actual shared prelude + qualification script, app ground truth, ack-only/incomplete/late-callback refusal. Fixture only; device NOT RUN.');
