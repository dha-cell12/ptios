import assert from 'node:assert/strict';
import {restoreSDKV2InputBroker} from './js-sdk-v2-input-broker-baseline.mjs';
import {restoreNativeZoom} from './native-zoom-baseline.mjs';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
const hash=source=>createHash('sha256').update(source).digest('hex');
export const nativeTouchFrameSpecs=JSON.parse(readFileSync(new URL('./native-touch-frames-specs.json',import.meta.url),'utf8'));
export function restoreNativeTouchFrames(source,kind){
    source=restoreSDKV2InputBroker(source,nativeTouchFrameSpecs[kind]?.file);
    if(kind==='task'||kind==='server')source=restoreNativeZoom(source,kind);
    const spec=nativeTouchFrameSpecs[kind];assert.ok(spec,kind);
    if(hash(source)===spec.beforeHash)return source;
    const marker=kind==='injector'||kind==='header'?'bool POCPerformTouchFrame(':'TLinkNativeTouchFrames.h';
    if(!source.includes(marker))return source;
    assert.equal(hash(source),spec.currentHash,'complete numeric touch '+kind);
    for(const part of [...spec.parts].reverse()){
        assert.equal(source.split(part.current).length,2,'one numeric touch region '+kind);
        source=source.replace(part.current,part.before);
    }
    assert.equal(hash(source),spec.beforeHash,'complete preceding touch/authority '+kind);
    return source;
}
