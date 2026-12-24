import assert from 'node:assert/strict';
import {restoreColorPixelsAdapter} from './color-pixels-consolidation-baseline.mjs';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
const hash=source=>createHash('sha256').update(source).digest('hex');
export const imageRegionSpecs=JSON.parse(readFileSync(new URL('./image-region-consolidation-specs.json',import.meta.url),'utf8'));
export function restoreImageRegionAdapter(source){
    source=restoreColorPixelsAdapter(source);
    if(!source.includes('#include "../../shared/TLinkImageRegion.h"'))return source;
    assert.equal(hash(source),imageRegionSpecs.currentHash,'complete shared image region server');
    for(const part of [...imageRegionSpecs.parts].reverse()){
        assert.equal(source.split(part.current).length,2,'one image region adapter region');
        source=source.replace(part.current,part.before);
    }
    assert.equal(hash(source),imageRegionSpecs.beforeHash,'complete preceding server/authority/capture');
    return source;
}
export function checkImageRegionFixture(source){assert.equal(hash(source),imageRegionSpecs.fixtureHash,'frozen image region/scan oracle');}
