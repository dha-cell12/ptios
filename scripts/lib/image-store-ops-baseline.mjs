import {restoreScreenGeometry} from './screen-geometry-baseline.mjs';
import assert from 'node:assert/strict';
import {restoreScopedSlot} from './scoped-slot-baseline.mjs';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
const hash=text=>createHash('sha256').update(text).digest('hex');
export const imageStoreOpsSpecs=JSON.parse(readFileSync(new URL('./image-store-ops-specs.json',import.meta.url),'utf8'));
export function restoreImageStoreOps(source,kind){
    if(kind==='image')source=restoreScreenGeometry(source,'pccontrol/Image.xm');
    if(kind==='policy')source=restoreScopedSlot(source,'TLinkTemplatePolicy.h');
    if(!source.includes('TLinkImageStoreOps.h'))return source;
    const spec=imageStoreOpsSpecs[kind];assert.ok(spec,kind);
    assert.equal(hash(source),spec.currentHash,'complete shared image store operations '+kind);
    for(const part of [...spec.parts].reverse()){
        assert.equal(source.split(part.current).length,2,'one image store operations region '+kind);
        source=source.replace(part.current,part.before);
    }
    assert.equal(hash(source),spec.beforeHash,'complete preceding image store operations '+kind);
    return source;
}
export function checkImageStoreOpsFixture(source){assert.equal(hash(source),imageStoreOpsSpecs.fixtureHash,'complete preceding release/expiry/eviction/LRU oracle');}
