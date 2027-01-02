import assert from 'node:assert/strict';
import {readSource} from '../scripts/lib/js-sdk-v2-contract.mjs';
import {nativeTouchSpecs,restoreSDKV2NativeTouch} from '../scripts/lib/js-sdk-v2-native-touch-baseline.mjs';
for(const path of Object.keys(nativeTouchSpecs.files)){
    const source=await readSource(path),before=restoreSDKV2NativeTouch(source,path);
    assert.notEqual(source,before);assert.equal(restoreSDKV2NativeTouch(before,path),before);
    assert.throws(()=>restoreSDKV2NativeTouch(source+'\n// unrelated mutation\n',path),/complete numeric touch.*native provider/);
}
const [root,troll,bootstrap,native]=await Promise.all([
    'pccontrol/Touch.xm','stream-app/streamd/TouchInjector.mm','shared/jsruntime/TLinkJSSDKBootstrap.mm',
    'shared/jsruntime/TLinkJSTouchNative.h'].map(readSource));
assert.match(root,/installNativeEndpoint\(numericEndpoint\(NativePlatform::Rootfull/);
assert.match(root,/TLinkRootfullLicenseTaskAllowed\(62,&denial\)/);
assert.match(root,/TLinkRootfullLicenseTaskAllowed\(19,&denial\)/);
assert.match(root,/performTouchFrame,RasterBasis::FixedUIKitRenderPixels\)\)/);
assert.match(troll,/POCPerformTouchFrame,RasterBasis::FixedUIKitRenderPixels\)\)/);
assert.match(troll,/installNativeEndpoint\(numericEndpoint\(NativePlatform::TrollStore/);
assert.match(troll,/TLinkLicenseFeatureAllowed\(@"automation",&error\)/);
assert.match(troll,/TLinkLicenseFeatureAllowed\(@"script",&error\)/);
for(const [source,symbol,client] of [[root,'postSDKIOHIDEvent','ioSystemClient'],[troll,'POCPostSDKEvent','client']]){
    const start=source.lastIndexOf('static TLinkJSSDK::Touch::Delivery '+symbol+'('),end=source.indexOf('\n}',start);
    assert.ok(start>=0&&end>start);const body=source.slice(start,end);
    assert.ok(body.indexOf('Delivery::Rejected')<body.indexOf('IOHIDEventSystemClientDispatchEvent'));
    assert.match(body,new RegExp('!'+client));assert.match(body,/return TLinkJSSDK::Touch::Delivery::Accepted;/);
    assert.ok(body.indexOf('permitDispatch()')>=0&&body.indexOf('permitDispatch()')<body.indexOf('IOHIDEventSystemClientDispatchEvent'));
    assert.match(source,/recordDispatch\(delivery\)/);assert.match(source,/Delivery::Rejected\)input.notDispatched\(\)/);
    assert.match(source,/if\(!sdk\)memcpy\(/,'Legacy state timing is retained');
    assert.match(source,/InputBroker::Configuration snapshot\(processInputBroker\(\),false\)/);
}
assert.match(bootstrap,/SDKNativeTouch\(platform,execution,stopCode\)/,'Default runner binds the actual stop callback');
assert.match(bootstrap,/safe.close\(\)/,'Run terminal also closes native admission');
assert.match(native,/if\(execution!="native"\)return \{\}/,'Helper cannot inherit an in-process endpoint');
assert.match(native,/platform=="rootfull"&&endpoint.platform==NativePlatform::Rootfull/);
assert.match(native,/platform=="trollstore"&&endpoint.platform==NativePlatform::TrollStore/);
assert.match(native,/contracts\[i\].deadlineMs/);assert.match(native,/5000000,target-current/);
assert.match(native,/callbacks.beforeDispatch=\[run\]\{return run->dispatchAdmission\(\);\}/);
assert.doesNotMatch(native,/executeNativeRPC|TaskLine|allowAdminRPC|base64|performTouchFromRawData/);
console.log('SDK v2 native endpoint/dispatch wiring, permission boundaries and exact historical inverses PASS (source; native/device execution not claimed).');
