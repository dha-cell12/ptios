import assert from 'node:assert/strict';
import vm from 'node:vm';
import {readSource} from '../scripts/lib/js-sdk-v2-contract.mjs';
import {multiSpecs,restoreSDKV2FrameMulti} from '../scripts/lib/js-sdk-v2-frame-multi-baseline.mjs';
for(const path of Object.keys(multiSpecs.files)){
  const current=await readSource(path),before=restoreSDKV2FrameMulti(current,path);
  assert.notEqual(current,before);assert.equal(restoreSDKV2FrameMulti(before,path),before);
  assert.throws(()=>restoreSDKV2FrameMulti(current+'\n// unrelated mutation',path),/complete S3i owned multi-color adapter/);
}
const context=vm.createContext({});vm.runInContext(await readSource('shared/jsruntime/TLinkJSArguments.js'),context);
const prepare=context.__TLinkJSArguments.frameMulti;
const plan={region:{x:1,y:1,width:5,height:5},points:[{dx:0,dy:0,red:4,green:2,blue:2},{dx:-1,dy:1,red:4,green:3,blue:1}]};
const ready=prepare(plan);assert.equal(ready.ok,true);assert.equal(ready.value.step,1);assert.equal(ready.value.tolerance,0);
plan.points[1].dx=10;assert.equal(ready.value.points[1].dx,-1,'Prepared offset table owns its values');plan.points[1].dx=-1;
let getters=0;const accessor={...plan,get points(){getters++;return plan.points;}};
const sparse=[];sparse.length=2;sparse[0]=plan.points[0];
const inherited=[Object.create(plan.points[0])];
const hidden=[{...plan.points[0]}];Object.defineProperty(hidden[0],'dx',{value:0,enumerable:false});
for(const value of [null,[],{},accessor,{...plan,points:[]},{...plan,points:sparse},{...plan,points:inherited},{...plan,points:hidden},
  {...plan,points:[{...plan.points[0],dx:1}]},{...plan,points:[{...plan.points[0],dy:-1}]},
  {...plan,points:[{...plan.points[0],red:256}]},{...plan,points:[plan.points[0],{...plan.points[1],dx:NaN}]},
  {...plan,points:[plan.points[0],{...plan.points[1],dx:'1'}]},{...plan,points:[plan.points[0],{...plan.points[1],dy:1.5}]},
  {...plan,points:Array(513).fill(plan.points[0])},{...plan,mode:'similarity'},{...plan,tolerance:256},{...plan,step:1025},
  {...plan,region:{...plan.region,space:'native-pixels'}}])assert.equal(prepare(value).code,'invalid_argument');
assert.equal(getters,0);assert.equal(prepare({...plan,points:Array(512).fill(plan.points[0])}).ok,true);
const table=[plan.points[0]];Object.defineProperty(table,0,{get(){getters++;return plan.points[0];},enumerable:true});
assert.equal(prepare({...plan,points:table}).code,'invalid_argument');assert.equal(getters,0);
const [root,bridge,ts,pixels,binding]=await Promise.all(['pccontrol/TLinkSDKFrameReadRoot.inc','pccontrol/jsruntime/TLinkSDKFrameRoot.inc',
  'stream-app/streamd/POCSocketServer.mm','shared/jsruntime/TLinkJSFramePixels.h','shared/jsruntime/TLinkJSFrameBindings.h'].map(readSource));
assert.equal((binding.match(/inline NSDictionary \*invokeMulti\(/g)||[]).length,1,'One native binding definition for Apple compilation');
assert.equal(((await readSource('shared/jsruntime/TLinkJSArguments.js')).match(/function frameMulti\(/g)||[]).length,1,'One shared argument preparer');
assert.match(root,/findSDKOwnedRootFrameMultiColor[\s\S]*zx_sdkOwnedFrameScan[\s\S]*multiPixels/);
assert.match(bridge,/driver->findMulti=[\s\S]*findSDKOwnedRootFrameMultiColor\(owner,expected,plan,pending,stop\)/);
const added=ts.slice(ts.indexOf('// BEGIN SDK v2 S3i'),ts.indexOf('// END SDK v2 S3i'));
assert.match(added,/driver->findMulti=[\s\S]*validMultiPlan[\s\S]*TLinkSDKOwnedFrameScan[\s\S]*multiPixels/);
assert.doesNotMatch(added,/capture|TLinkScriptRunTask|TLinkEnsureFrameRGBA|release\(/);
assert.match(pixels,/TLinkColorMultiPixels<2,0,true>[\s\S]*TLinkColorMultiPixels<0,2,true>/);
assert.match(binding,/invokeMulti[\s\S]*TLinkNativeDeadline\(3\)[\s\S]*admitScanPublication\(Operation::FrameFindMultiColor/);
console.log('SDK v2 multi-color strict ES5 plans, signed offsets, typed native source and exact S3i historical inverse PASS.');
