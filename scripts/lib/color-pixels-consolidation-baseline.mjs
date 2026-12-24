import assert from 'node:assert/strict';
import {restoreTrollFrameLifecycle} from './trollstore-frame-lifecycle-baseline.mjs';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
const hash=source=>createHash('sha256').update(source).digest('hex');
export const colorPixelsSpecs=JSON.parse(readFileSync(new URL('./color-pixels-consolidation-specs.json',import.meta.url),'utf8'));
export function restoreColorPixelsAdapter(source){
    source=restoreTrollFrameLifecycle(source);
    if(!source.includes('#include "../../shared/TLinkColorPixels.h"'))return source;
    assert.equal(hash(source),colorPixelsSpecs.currentHash,'complete shared color pixels server');
    for(const part of [...colorPixelsSpecs.parts].reverse()){
        assert.equal(source.split(part.current).length,2,'one color pixels adapter region');
        source=source.replace(part.current,part.before);
    }
    assert.equal(hash(source),colorPixelsSpecs.beforeHash,'complete preceding color/touch/authority server');
    return source;
}
export function checkColorPixelsFixture(source){assert.equal(hash(source),colorPixelsSpecs.fixtureHash,'frozen complete color pixels oracle');}
