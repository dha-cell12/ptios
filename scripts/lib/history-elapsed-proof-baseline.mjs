import {restoreUnicodeLogTail} from './unicode-log-tail-baseline.mjs';
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
const hash=s=>createHash('sha256').update(s).digest('hex');
export const historyElapsedProofSpec=JSON.parse(readFileSync(new URL('./history-elapsed-proof-specs.json',import.meta.url),'utf8'));
export function restoreHistoryElapsedProof(source){
    source=restoreUnicodeLogTail(source);
    if(!source.includes('#include "TLinkHistoryElapsedPOSIX.h"'))return source;
    const spec=historyElapsedProofSpec;assert.equal(hash(source),spec.currentHash,'complete C03bf history elapsed supplement');
    for(const part of [...spec.parts].reverse()){
        assert.equal(source.split(part.current).length,2,'one elapsed supplement region');source=source.replace(part.current,part.before);
    }
    assert.equal(hash(source),spec.beforeHash,'complete user-passed history before C03bf');return source;
}
export function checkHistoryElapsedLookup(source){
    const spec=historyElapsedProofSpec;assert.equal(hash(source),spec.coreHash,'complete elapsed lookup core');
    assert.equal(source.split(spec.lookup).length,2);
    assert.equal(hash(source.replace(spec.lookup,'')),spec.coreBeforeHash,'complete preceding elapsed core');
}
