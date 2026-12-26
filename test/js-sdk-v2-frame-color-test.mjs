import assert from 'node:assert/strict';
import {readSource} from '../scripts/lib/js-sdk-v2-contract.mjs';
import {colorSpecs,restoreSDKV2FrameColor} from '../scripts/lib/js-sdk-v2-frame-color-baseline.mjs';
for(const path of Object.keys(colorSpecs.files)){
    const current=await readSource(path),prior=restoreSDKV2FrameColor(current,path);
    assert.notEqual(current,prior);assert.equal(restoreSDKV2FrameColor(prior,path),prior);
    assert.throws(()=>restoreSDKV2FrameColor(current+'\n// unrelated mutation',path),/complete S3f owned frame pixel adapter/);
}
const [root,bridge,troll,core,binding]=await Promise.all(['pccontrol/TLinkSDKFrameReadRoot.inc','pccontrol/jsruntime/TLinkSDKFrameRoot.inc',
    'stream-app/streamd/POCSocketServer.mm','shared/jsruntime/TLinkJSFrameCore.h','shared/jsruntime/TLinkJSFrameBindings.h'].map(readSource));
assert.match(root,/frame->ownerSessionId!=owner.sessionId[\s\S]*frame->ownerRunId!=owner.runId[\s\S]*frame->ownerRuntime!=owner.runtime/);
assert.match(root,/TLinkColorRequest work[\s\S]*TLinkImageWork imageWork[\s\S]*zx_sdkOwnedFrame[\s\S]*readPixels[\s\S]*snapshot!=current/);
assert.doesNotMatch(root,/captureStoredFrame|readFramePixel\(|readFramePixels\(|TLinkExecuteNative|releaseStoredFrames/);
assert.match(bridge,/TLinkRootfullLicenseTaskAllowed\(69,&denial\)/);
assert.match(bridge,/readSDKOwnedRootFramePixels\(owner,expected,points,pending,stop\)/);
const ts=troll.slice(troll.indexOf('static TLinkJSSDK::Frame::Code TLinkSDKFramePixelSnapshot('),troll.indexOf('// END SDK v2 TrollStore typed capture adapter.'));
const picks=ts.slice(ts.indexOf('driver->authorizePick=authority;'));
assert.match(ts,/snapshot.ownerGeneration!=generation\|\|!snapshot->owner.matches\(owner\)/);
assert.match(picks,/TLinkImageWork work\(sTLinkVisionCompute\)[\s\S]*readPixels[\s\S]*current!=frame\|\|currentPixels!=pixels\|\|currentRow!=row/);
assert.doesNotMatch(picks,/TLinkEnsureFrameRGBA|TLinkRunCaptureOnMain|TLinkScriptRunTask|TLinkHandleColorInFrame|release\(0,true/);
assert.match(core,/MaxPickPoints=512/);
assert.match(core,/driver_->validatePick\(expected,check\)/);
assert.match(root,/zx_sdkOwnedFrameFinal\(expected,snapshot\)/);
assert.match(picks,/return TLinkSDKFramePixelFinal\(session,owner,generation,expected,frame,pixels,row\)/);
assert.match(binding,/TLinkNativeDeadline\(3\)/);
assert.match(binding,/NSJSONSerialization[\s\S]*admitPickPublication/);
console.log('SDK v2 S3f native ownership/live store, exact direct pixel adapters, predecessor hashes and bounded reply source PASS.');
