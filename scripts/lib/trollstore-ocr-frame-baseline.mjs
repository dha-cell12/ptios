import {restoreScreenGeometry} from './screen-geometry-baseline.mjs';
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
const spec=JSON.parse(readFileSync(new URL('./trollstore-ocr-frame-specs.json',import.meta.url),'utf8'));
const hash=s=>createHash('sha256').update(s).digest('hex');
// Exact A1 reverse diff for unchanged historical guards only. A1 fixtures
// compile current production source; they never execute this reconstruction.
export function restoreTrollOCRFrame(source){
    source=restoreScreenGeometry(source,'stream-app/streamd/POCSocketServer.mm');
    if(!source.includes('#include "TLinkFrameOCR.inc"'))return source;
    assert.equal(hash(source),spec.currentHash,'complete TrollStore frame lifecycle A1 OCR frame production adapter');
    for(const edit of [...spec.edits].reverse())source=source.slice(0,edit.offset)+edit.before+source.slice(edit.offset+edit.length);
    assert.equal(hash(source),spec.beforeHash,'complete preceding A0 production source');return source;
}
