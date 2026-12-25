import {restoreScreenDescribe} from './screen-describe-baseline.mjs';
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
export const screenGeometrySpecs=JSON.parse(readFileSync(new URL('./screen-geometry-specs.json',import.meta.url),'utf8'));
const hash=source=>createHash('sha256').update(source).digest('hex');
// Exact G1 reverse diff ONLY for frozen historical guards. Production fixtures
// continue compiling the current source and the new adapters, never this copy.
export function restoreScreenGeometry(source,path){
    source=restoreScreenDescribe(source,path);
    const spec=screenGeometrySpecs.files[path];if(!spec)return source;
    source=source.replaceAll('\r\n','\n');if(!source.includes(spec.marker))return source;
    const label=path.includes('POCSocketServer')?'TrollStore frame lifecycle':path==='pccontrol/Image.xm'?'shared image store operations':path==='pccontrol/Task.xm'?'shared zoom':'touch profile';
    assert.equal(hash(source),spec.currentHash,'complete '+label+' G1 screen geometry adapter '+path);
    for(const edit of [...spec.edits].reverse())source=source.slice(0,edit.offset)+edit.before+source.slice(edit.offset+edit.length);
    assert.equal(hash(source),spec.beforeHash,'complete preceding G1 source '+path);return source;
}
