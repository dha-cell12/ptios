import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
const hash=text=>createHash('sha256').update(text).digest('hex');
export const boundedSizeSpecs=JSON.parse(readFileSync(new URL('./bounded-size-specs.json',import.meta.url),'utf8'));
export function restoreBoundedSize(source,file){
    if(!source.includes('#include "TLinkBoundedSize.h"'))return source;
    const spec=boundedSizeSpecs.files[file];assert.ok(spec,file);
    assert.equal(hash(source),spec.currentHash,'complete shared bounded-size adapter '+file);
    assert.equal(source,spec.current,'complete bounded-size source '+file);
    assert.equal(hash(spec.before),spec.beforeHash,'complete preceding bounded-size source '+file);
    return spec.before;
}
export function checkBoundedSizeFixture(source){assert.equal(hash(source),boundedSizeSpecs.fixtureHash,'complete preceding six bounded-size headers');}
