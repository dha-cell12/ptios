import assert from 'node:assert/strict';
import {readSource} from '../scripts/lib/js-sdk-v2-contract.mjs';
import {touchRPCSpecs,restoreSDKV2TouchRPC} from '../scripts/lib/js-sdk-v2-touch-rpc-baseline.mjs';
for(const path of Object.keys(touchRPCSpecs.files)){
    const source=await readSource(path),prior=restoreSDKV2TouchRPC(source,path);
    assert.notEqual(source,prior);assert.equal(restoreSDKV2TouchRPC(prior,path),prior);
    assert.throws(()=>restoreSDKV2TouchRPC(source+'\n// unrelated mutation\n',path),/complete C1b clipboard bindings SDK v2 adoption helper touch RPC/);
}
const [root,helper,rpc,identity,transport]=await Promise.all([
    'pccontrol/TLinkautoJSRuntime.mm','tlinkauto-jsd/TLinkJSHelperServer.mm',
    'shared/jsruntime/TLinkJSTouchRPCBindings.h','shared/TLinkHelperRPCIdentity.h','shared/jsruntime/TLinkJSTouchRPC.h'].map(readSource));
assert.match(identity,/startingSnapshot=\[payload\[@"state"\] isEqual:@"starting"\]&&\[pending\[@"method"\] isEqual:@"sdkV2.touch.capabilities"\]/);
assert.match(root,/TLinkHelperRPCStatusError\(statusResponse, helperInstanceId, _helperSessionId\)[\s\S]*TLinkHelperRPCDispatch\(_helperNativeRPCReplay, nativeRequestId, method, arguments[\s\S]*RPC::method\(method\)/);
assert.match(root,/!sdkV2\|\|!\[TLinkautoJSHelperConfigSnapshot\(\)\[@"enabled"\] boolValue\]/);
assert.match(root,/RPC::effectMethod\(\)\]&&(!?\[state isEqual:@"running"\])/);
assert.match(root,/RPC::PeerWatch[\s\S]*statusForSessionId:[\s\S]*nativeRPCRequest[\s\S]*RPC::serve/);
assert.match(helper,/if\(receipt&&TLinkJSSDKRequested\(manifest\)\)self.sdkTouchOwnerSessionId=sessionId/);
assert.match(helper,/hasOwner=\[self.sdkTouchOwnerSessionId isEqual:sessionId\]/);
assert.match(helper,/!published&&!self.pendingNativeRequest[\s\S]*self.pendingNativeRequest=request;published=true/);
assert.match(helper,/published&&effect\?Code::OutcomeUncertain:failure/);
assert.match(rpc,/Window window[\s\S]*RPC::result\(response,plan,parsed\)\?parsed:failure\(Code::OutcomeUncertain,true\)/);
assert.match(rpc,/send_\(effectMethod\(\),body\)/);
assert.equal((rpc.match(/send_\(effectMethod\(\),body\)/g)||[]).length,1);
assert.match(rpc,/window.admits\(TLinkHelperIO::nowMs\(\),plan.durationMs\)[\s\S]*execute\(plan,safe.owner\(\),safe\)/);
assert.match(rpc,/contract\(\)\{return @"sdk_v2_touch_rpc_2";\}/);
assert.doesNotMatch(rpc,/@"native-pixels"|sdk_v2_touch_rpc_1/);
assert.match(rpc,/decodeWire[\s\S]*point\.space!=Coordinate::Space::TouchPixels/);
assert.match(rpc,/expectedGeneration!=generation[\s\S]*prepare\(commands,width,height,plan\)/);
assert.match(rpc,/geometryGeneration\(\)override\{return generation_;\}/);
assert.match(transport,/Code::GeometryTransformUnsupported/);
assert.doesNotMatch(rpc,/executeNativeRequest|RawTask|allowAdminRPC|releaseAllFrames/);
assert.match(transport,/WindowMs=5000,ReplyReserveMs=250/);
console.log('SDK v2 helper touch RPC source wiring, one-operation boundary and predecessor checks PASS.');
