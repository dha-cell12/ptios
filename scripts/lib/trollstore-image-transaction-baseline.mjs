import assert from 'node:assert/strict';
import {restoreTrollOCRFrame} from './trollstore-ocr-frame-baseline.mjs';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
const spec=JSON.parse(readFileSync(new URL('./trollstore-image-transaction-specs.json',import.meta.url),'utf8'));
const hash=s=>createHash('sha256').update(s).digest('hex');
// A0 is tested from current production source. This exact reverse diff only
// feeds unchanged historical guards; their expected manifests stay untouched.
export function restoreTrollImageTransaction(source){
    source=restoreTrollOCRFrame(source);
    if(!source.includes('static NSData *TLinkImageObjectResponse('))return source;
    assert.equal(hash(source),spec.currentHash,'complete TrollStore frame lifecycle image transaction');
    for(const edit of [...spec.edits].reverse())source=source.slice(0,edit.offset)+edit.before+source.slice(edit.offset+edit.length);
    assert.equal(hash(source),spec.beforeHash,'complete preceding task-48/frame production correctness');
    return source;
}
