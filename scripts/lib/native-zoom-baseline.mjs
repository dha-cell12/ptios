import {restoreScreenGeometry} from './screen-geometry-baseline.mjs';
import assert from 'node:assert/strict';
import {restoreImageRegionAdapter} from './image-region-consolidation-baseline.mjs';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
const hash=source=>createHash('sha256').update(source).digest('hex');
export const nativeZoomSpecs=JSON.parse(readFileSync(new URL('./native-zoom-specs.json',import.meta.url),'utf8'));
export function restoreNativeZoom(source,kind){
    if(kind==='task')source=restoreScreenGeometry(source,'pccontrol/Task.xm');
    if(kind==='server')source=restoreImageRegionAdapter(source);
    const spec=nativeZoomSpecs[kind];assert.ok(spec,kind);
    if(hash(source)===spec.beforeHash)return source;
    if(!source.includes('TLinkNativeZoom.h'))return source;
    assert.equal(hash(source),spec.currentHash,'complete shared zoom '+kind);
    for(const part of [...spec.parts].reverse()){
        assert.equal(source.split(part.current).length,2,'one shared zoom region '+kind);
        source=source.replace(part.current,part.before);
    }
    assert.equal(hash(source),spec.beforeHash,'complete preceding zoom/timing/authority '+kind);
    return source;
}
export function checkNativeZoomFixtures(){
    for(const [name,expected] of Object.entries(nativeZoomSpecs.fixtures))
        assert.equal(hash(readFileSync(new URL('../../'+name,import.meta.url),'utf8').replaceAll('\r\n','\n')),expected,name);
}
