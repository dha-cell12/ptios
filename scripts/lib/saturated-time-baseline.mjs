import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
const hash=text=>createHash('sha256').update(text).digest('hex');
export const saturatedTimeSpecs=JSON.parse(readFileSync(new URL('./saturated-time-specs.json',import.meta.url),'utf8'));
export function restoreSaturatedTime(source,file){
    if(!source.includes('#include "TLinkSaturatedTime.h"'))return source;
    const spec=saturatedTimeSpecs.files[file];assert.ok(spec,file);
    assert.equal(hash(source),spec.currentHash,'complete shared saturated time '+file);
    assert.equal(source,spec.current,'complete saturated-time source '+file);
    assert.equal(hash(spec.before),spec.beforeHash,'complete preceding saturated-time source '+file);
    return spec.before;
}
export function checkSaturatedTimeFixture(source){assert.equal(hash(source),saturatedTimeSpecs.fixtureHash,'complete preceding five time adapters');}
