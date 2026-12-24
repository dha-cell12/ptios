import assert from 'node:assert/strict';
import {restoreTrollImageTransaction} from './trollstore-image-transaction-baseline.mjs';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
const spec=JSON.parse(readFileSync(new URL('./trollstore-frame-correctness-specs.json',import.meta.url),'utf8'));
const hash=s=>createHash('sha256').update(s).digest('hex');
// Historical guards still require their unchanged complete preceding source.
// The frame runner extracts and executes current source, never this restoration.
export function restoreTrollFrameCorrectness(source){
    source=restoreTrollImageTransaction(source);
    if(!source.includes('TLinkFrameCleanupTask'))return source;
    assert.equal(hash(source),spec.currentHash,'complete TrollStore frame lifecycle production correctness');
    for(const edit of [...spec.edits].reverse())source=source.slice(0,edit.offset)+edit.before+source.slice(edit.offset+edit.length);
    assert.equal(hash(source),spec.beforeHash,'complete preceding TrollStore lifecycle implementation');
    return source;
}
