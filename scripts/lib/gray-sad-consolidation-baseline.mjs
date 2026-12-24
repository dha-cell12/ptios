import assert from 'node:assert/strict';
import {restoreImageStoreOps} from './image-store-ops-baseline.mjs';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
const hash=text=>createHash('sha256').update(text).digest('hex');
export const graySADSpecs=JSON.parse(readFileSync(new URL('./gray-sad-consolidation-specs.json',import.meta.url),'utf8'));
export function restoreGraySAD(source,kind){
    if(kind==='image')source=restoreImageStoreOps(source,'image');
    if(!source.includes('return TLinkGraySAD('))return source;
    const spec=graySADSpecs[kind];assert.ok(spec,kind);
    assert.equal(hash(source),spec.currentHash,'complete shared grayscale SAD '+kind);
    assert.equal(source.split(spec.current).length,2,'one complete grayscale SAD adapter '+kind);
    source=source.replace(spec.current,spec.before);
    assert.equal(hash(source),spec.beforeHash,'complete preceding grayscale SAD '+kind);
    return source;
}
export function checkGraySADFixture(source){assert.equal(hash(source),graySADSpecs.fixtureHash,'complete preceding grayscale SAD adapters');}
