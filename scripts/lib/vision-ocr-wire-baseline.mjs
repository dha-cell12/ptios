import assert from 'node:assert/strict';
import {restoreFinalConsolidation} from './final-consolidation-baseline.mjs';
import {restoreNativeTouchFrames} from './native-touch-frames-baseline.mjs';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
const hash=text=>createHash('sha256').update(text).digest('hex');
export const visionOCRWireSpecs=JSON.parse(readFileSync(new URL('./vision-ocr-wire-specs.json',import.meta.url),'utf8'));
export function restoreVisionOCRWire(source,kind='server'){
    if(kind==='service')source=restoreFinalConsolidation(source,'stream-app/uiservice/VisionOCRService.mm');
    if(kind==='server')source=restoreNativeTouchFrames(source,'server');
    if(!source.includes('#include "../../shared/TLinkVisionOCRWire.h"'))return source;
    const spec=visionOCRWireSpecs[kind];assert.ok(spec,kind);
    assert.equal(hash(source),spec.currentHash,'complete consolidated Vision OCR '+kind);
    for(const part of [...spec.parts].reverse()){
        assert.equal(source.split(part.current).length,2,'one Vision wire region '+kind);
        source=source.replace(part.current,part.before);
    }
    assert.equal(hash(source),spec.beforeHash,'complete pre-consolidation Vision source '+kind);
    return source;
}
