import assert from 'node:assert/strict';
import {readSource} from '../scripts/lib/js-sdk-v2-contract.mjs';
import {frameSpecs,restoreSDKV2Frame} from '../scripts/lib/js-sdk-v2-frame-baseline.mjs';
for(const path of Object.keys(frameSpecs.files)){
    const source=await readSource(path),before=restoreSDKV2Frame(source,path);
    assert.notEqual(source,before);assert.equal(restoreSDKV2Frame(before,path),before);
    assert.throws(()=>restoreSDKV2Frame(source+'\n// unrelated mutation\n',path),/complete frame SDK v2 adoption/);
}
const [root,troll,bootstrap,core]=await Promise.all([
    'pccontrol/jsruntime/TLinkSDKFrameRoot.inc','stream-app/streamd/POCSocketServer.mm','shared/jsruntime/TLinkJSSDKBootstrap.mm','shared/jsruntime/TLinkJSFrameCore.h'].map(readSource));
assert.match(root,/captureStoredFrame\(request,out.id,value/);
assert.match(root,/TLinkRootfullLicenseTaskAllowed\(19,&denial\)&&TLinkRootfullLicenseTaskAllowed\(66,&denial\)/);
assert.match(root,/request.frameId=frameId;request.scoped=true/);
assert.match(root,/request.sessionId=owner.sessionId;request.runId=owner.runId;request.runtime=owner.runtime/);
assert.match(root,/\[Screen isKeeping\]/);
const adapter=troll.slice(troll.indexOf('// BEGIN SDK v2 TrollStore typed capture adapter.'),troll.indexOf('// END SDK v2 TrollStore typed capture adapter.'));
assert.match(adapter,/TLinkHandleFrameCapture\(nil,&out,ttl,check\)/);
assert.match(adapter,/session.frameRunGeneration!=generation/);
assert.match(adapter,/frame.ownerGeneration!=generation\|\|!frame->owner.matches\(owner\)/);
assert.match(adapter,/sTLinkFrames.release\(frameId,false,&owner\)/);
assert.doesNotMatch(adapter,/TLinkScriptRunTask|TLinkHandleFrameRelease|release\(0,true/);
assert.match(troll,/DriverScope sdkFrames\(TLinkSDKFrameDriver\(session\)\)/);
assert.match(troll,/if\(!TLinkNativeStopped\(\)&&admission&&admission\(\)==TLinkJSSDK::Frame::Code::OK\)\{\s*sample=TLinkRunCaptureOnMain\(\)/);
assert.match(troll,/sdkCapture->id=candidate;[\s\S]*if\(sdkCapture\)sdkCapture->id=frameId;/);
assert.match(bootstrap,/frames->closeAll\(\)/);
assert.match(core,/execution!="native"/);
console.log('SDK v2 frame producer/owner gates, direct adapter wiring and exact predecessor restoration PASS (source only).');
