import assert from 'node:assert/strict';
import {readSource} from '../scripts/lib/js-sdk-v2-contract.mjs';
import {scanSpecs,restoreSDKV2FrameScan} from '../scripts/lib/js-sdk-v2-frame-scan-baseline.mjs';
for(const path of Object.keys(scanSpecs.files)){
    const current=await readSource(path),prior=restoreSDKV2FrameScan(current,path);
    assert.notEqual(current,prior);assert.equal(restoreSDKV2FrameScan(prior,path),prior);
    assert.throws(()=>restoreSDKV2FrameScan(current+'\n// unrelated mutation',path),/complete S3g owned frame scan adapter/);
}
const [root,bridge,troll,core,pixels,binding]=await Promise.all(['pccontrol/TLinkSDKFrameReadRoot.inc','pccontrol/jsruntime/TLinkSDKFrameRoot.inc',
    'stream-app/streamd/POCSocketServer.mm','shared/jsruntime/TLinkJSFrameCore.h','shared/jsruntime/TLinkJSFramePixels.h','shared/jsruntime/TLinkJSFrameBindings.h'].map(readSource));
const rootScan=root.slice(root.indexOf('// S3g:'));
assert.match(rootScan,/TLinkColorRequest work[\s\S]*TLinkImageWork imageWork[\s\S]*zx_sdkOwnedFrame[\s\S]*snapshot!=current[\s\S]*zx_sdkOwnedFrameFinal/);
assert.match(rootScan,/findPixels\(expected,frame->bgra.data\(\)/);assert.match(rootScan,/testPixels\(expected,frame->bgra.data\(\)/);
assert.doesNotMatch(rootScan,/captureStoredFrame|searchFrameColor\(|testFrameColors\(|TLinkExecuteNative|releaseStoredFrames/);
assert.match(bridge,/findSDKOwnedRootFrameColor\(owner,expected,plan,pending,stop\)/);
const ts=troll.slice(troll.indexOf('// BEGIN SDK v2 S3g TrollStore stored-frame scan.'),troll.indexOf('// END SDK v2 S3g TrollStore stored-frame scan.'));
assert.match(ts,/TLinkImageWork work\(sTLinkVisionCompute\)[\s\S]*TLinkSDKFramePixelSnapshot[\s\S]*TLinkFrameReadScope[\s\S]*TLinkFrameStopped\(\)[\s\S]*current!=frame\|\|currentPixels!=pixels\|\|currentRow!=row[\s\S]*TLinkSDKFramePixelFinal/);
assert.doesNotMatch(ts,/TLinkEnsureFrameRGBA|TLinkRunCaptureOnMain|TLinkScriptRunTask|TLinkHandleColorInFrame|release\(0,true/);
assert.match(troll,/driver->find=[\s\S]*TLinkSDKOwnedFrameScan[\s\S]*findPixels/);
assert.match(troll,/driver->testColors=[\s\S]*TLinkSDKOwnedFrameScan[\s\S]*testPixels/);
assert.match(core,/MaxFindSamples=8\*1024\*1024/);assert.match(core,/return admitPickPublication\(token,stop,clock\)/);
assert.match(pixels,/TLinkColorRangePixels<2,0,true>[\s\S]*TLinkColorRangePixels<0,2,true>/);
assert.match(pixels,/TLinkColorPointsPixels<2,0>[\s\S]*TLinkColorPointsPixels<0,2>/);
assert.match(binding,/invokeScan[\s\S]*TLinkNativeDeadline\(3\)[\s\S]*NSJSONSerialization[\s\S]*admitScanPublication/);
console.log('SDK v2 S3g frame scan native owner/live rejoin, bounded legacy kernels, exact inverse and no raw route PASS.');
