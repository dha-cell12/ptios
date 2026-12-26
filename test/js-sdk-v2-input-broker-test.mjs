import assert from 'node:assert/strict';
import {readSource} from '../scripts/lib/js-sdk-v2-contract.mjs';
import {inputBrokerSpecs,restoreSDKV2InputBroker} from '../scripts/lib/js-sdk-v2-input-broker-baseline.mjs';
import {restoreNativeTouchFrames} from '../scripts/lib/native-touch-frames-baseline.mjs';
for(const path of Object.keys(inputBrokerSpecs.files)){
    const source=await readSource(path),before=restoreSDKV2InputBroker(source,path);
    assert.notEqual(before,source);assert.equal(restoreSDKV2InputBroker(before,path),before);
    assert.throws(()=>restoreSDKV2InputBroker(source+'\n// unrelated change\n',path),/complete numeric touch SDK v2 input broker/);
}
restoreNativeTouchFrames(await readSource('stream-app/streamd/TouchInjector.mm'),'injector');
for(const [path,symbol] of [['pccontrol/Touch.xm','performTouchFrame'],['stream-app/streamd/TouchInjector.mm','POCPerformTouchFrame']]){
    const source=await readSource(path),start=source.indexOf('bool '+symbol+'('),end=source.indexOf('\n}',start);
    const body=source.slice(start,end);assert.ok(start>=0&&end>start);
    const guard=body.indexOf('InputBroker::Frame input('),create=body.indexOf('IOHIDEventCreateDigitizerEvent');
    assert.ok(guard>=0&&guard<create&&body.indexOf('if (!input) return false;')<create,'Gate before HID allocation: '+path);
    assert.match(body,/InputBroker::Frame input\(TLinkJSSDK::Touch::processInputBroker\(\), points, touchCount\)/);
    assert.ok(body.indexOf('input.dispatching();')<body.indexOf('Event(parent);'));
    assert.ok(body.lastIndexOf('input.commit();')>body.indexOf('Event(parent);'));
    assert.match(body,/retireDispatch\(\[parent\]\{CFRelease\(parent\);\}\)/);
    assert.ok(body.indexOf('parentRetirement.disarm();')>body.indexOf('Event(parent);'));
}
const diagnostic=await readSource('stream-app/streamd/HIDInjectCore.mm');
for(const symbol of ['HIDInjectDispatchTouch','HIDInjectDispatchTap']){
    const start=diagnostic.indexOf('HIDInjectResult '+symbol+'('),end=diagnostic.indexOf('\n}',start),body=diagnostic.slice(start,end);
    assert.match(body,/InputBroker::Auxiliary input\(TLinkJSSDK::Touch::processInputBroker\(\)\)/);
    assert.ok(body.indexOf('if (!input)')<body.indexOf('IOHIDEventCreateDigitizerEvent'));
    assert.match(body,/input\.dispatching\(/);assert.match(body,/if \(r[12]?\.dispatched\) input\.committed\(/);
}
const keyboard=diagnostic.slice(diagnostic.indexOf('HIDInjectResult HIDInjectDispatchKeyboardKey('),diagnostic.indexOf('HIDInjectResult HIDInjectDispatchTouch('));
assert.doesNotMatch(keyboard,/InputBroker|processInputBroker/,'Touch leases do not gate hardware/keyboard events');
const bootstrap=await readSource('shared/jsruntime/TLinkJSSDKBootstrap.mm');
assert.match(bootstrap,/return TLinkJSSDKRunWithTouch\(context,bundle,platform,execution,runId,stopCode,log,mayLog,\{\}\)/,
    'No physical provider is installed merely because a source broker exists');
console.log('SDK v2 input admission source wiring and exact historical inverses PASS; native contention/device evidence not claimed.');
