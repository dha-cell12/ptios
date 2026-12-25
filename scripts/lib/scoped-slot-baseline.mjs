import {restoreScreenDescribe} from './screen-describe-baseline.mjs';
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
const hash=text=>createHash('sha256').update(text).digest('hex');
export const scopedSlotSpecs=JSON.parse(readFileSync(new URL('./scoped-slot-specs.json',import.meta.url),'utf8'));
export function restoreScopedSlot(source,file){
    source=restoreScreenDescribe(source,'shared/'+file);
    if(!source.includes('#include "TLinkScopedSlot.h"'))return source;
    const spec=scopedSlotSpecs.files[file];assert.ok(spec,file);
    assert.equal(hash(source),spec.currentHash,'complete shared scoped slot '+file);
    assert.equal(source,spec.current,'complete scoped-slot source '+file);
    assert.equal(hash(spec.before),spec.beforeHash,'complete preceding scoped-slot source '+file);
    return spec.before;
}
export function checkScopedSlotFixture(source){assert.equal(hash(source),scopedSlotSpecs.fixtureHash,'complete preceding five scope owners');}
