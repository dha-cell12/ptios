import {restoreScreenGeometry} from './screen-geometry-baseline.mjs';
import assert from 'node:assert/strict';
import {restoreVisionOCRWire} from './vision-ocr-wire-baseline.mjs';
import {restoreNativeTouchFrames} from './native-touch-frames-baseline.mjs';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
const hash=s=>createHash('sha256').update(s).digest('hex');
export const touchProfileSpecs=JSON.parse(readFileSync(new URL('./touch-profile-specs.json',import.meta.url),'utf8'));
export function restoreTouchProfileFile(source,kind){
    if(touchProfileSpecs[kind])source=restoreScreenGeometry(source,touchProfileSpecs[kind].file);
    if(kind==='task')source=restoreNativeTouchFrames(source,'task');
    if(kind==='troll')source=restoreVisionOCRWire(source);
    const spec=touchProfileSpecs[kind];if(!spec)return source;
    if(hash(source)===spec.beforeHash)return source;
    if(!source.includes('TLinkTouchProfile')&&!source.includes('TLinkInstallTouchProfile')&&!source.includes('TLinkExecuteProfiledTouch')&&!source.includes('__touch_profile_v1:')&&!source.includes('Helper batch adds only'))return source;
    assert.equal(hash(source),spec.currentHash,'complete touch profile '+kind);
    for(const part of [...spec.parts].reverse()){
        assert.equal(source.split(part.current).length,2,'one profile region '+kind);source=source.replace(part.current,part.before);
    }
    assert.equal(hash(source),spec.beforeHash,'complete preceding exact/authority '+kind);return source;
}
