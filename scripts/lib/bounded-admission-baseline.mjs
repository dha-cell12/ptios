import {restoreSaturatedTime} from './saturated-time-baseline.mjs';
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
const hash=text=>createHash('sha256').update(text).digest('hex');
export const boundedAdmissionSpecs=JSON.parse(readFileSync(new URL('./bounded-admission-specs.json',import.meta.url),'utf8'));
export function restoreBoundedAdmission(source,file){
    if(file==='TLinkImageStorage.h')source=restoreSaturatedTime(source,file);
    if(!source.includes('#include "TLinkBoundedAdmission.h"'))return source;
    const spec=boundedAdmissionSpecs.files[file];assert.ok(spec,file);
    assert.equal(hash(source),spec.currentHash,'complete shared bounded admission '+file);
    assert.equal(source,spec.current,'complete bounded admission source '+file);
    assert.equal(hash(spec.before),spec.beforeHash,'complete preceding admission source '+file);
    return spec.before;
}
export function checkBoundedAdmissionFixture(source){assert.equal(hash(source),boundedAdmissionSpecs.fixtureHash,'complete preceding four admission owners');}
