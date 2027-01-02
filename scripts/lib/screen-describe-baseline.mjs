import {restoreSystemStatus} from './system-status-baseline.mjs';
import {restoreSettingMutationMakefile} from './setting-mutation-makefile-baseline.mjs';
import {restoreSDKV2FrameColor} from './js-sdk-v2-frame-color-baseline.mjs';
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
export const screenDescribeSpecs=JSON.parse(readFileSync(new URL('./screen-describe-specs.json',import.meta.url),'utf8'));
const hash=source=>createHash('sha256').update(source).digest('hex');
// Exact reverse layer for historical guards only. Current D1/native fixtures
// compile and execute current source, including the adoption and parent budget.
export function restoreScreenDescribe(source,path){
    // Root Image.xm's S3f include is additive; restore the exact predecessor for D1/G1 comparisons.
    if(path==='pccontrol/Image.xm'){
        try{source=restoreSDKV2FrameColor(source,path);}catch(error){assert.fail('complete shared image store operations G1 screen geometry D1 adapter: '+error.message);}
    }
    source=restoreSettingMutationMakefile(source,path);
    source=restoreSystemStatus(source,path);
    // Reverse the exact AX V1 internal scratch addition for historical D1/scoped-slot
    // hash checks only. The actual native fixtures still compile current source.
    if(path==='shared/TLinkNativeBudget.h'&&source.includes('struct AXSnapshotScratch {}')){
        source=source.replaceAll('\r\n','\n');
        assert.equal(hash(source),'dbb0f2de7a33e0338842e3e54d23cc92295109b363adf3f35ce5dcc219913613','complete shared scoped slot AX snapshot scratch '+path);
        const start=source.indexOf('    // AX V1 snapshot estimates its legacy wire size before selecting a row.');
        const end=source.indexOf('    bool isolatedOutput()const{',start);
        assert.ok(start>=0&&end>start,'complete shared scoped slot scratch bounds');
        source=source.slice(0,start)+source.slice(end);
        assert.equal(hash(source),'78e196560fd84a9953b38888a36b007b2452808336d46887164d15fee458f897','complete shared scoped slot preceding AX snapshot scratch '+path);
    }
    const spec=screenDescribeSpecs.files[path];if(!spec)return source;
    source=source.replaceAll('\r\n','\n');if(!source.includes(spec.marker))return source;
    const label=path==='pccontrol/Makefile'?'rootless pccontrol/Makefile':path==='shared/TLinkNativeBudget.h'?'shared scoped slot':path.includes('POCSocketServer')?'TrollStore frame lifecycle':path==='pccontrol/Image.xm'?'shared image store operations':'touch profile';
    assert.equal(hash(source),spec.currentHash,'complete '+label+' G1 screen geometry D1 adapter '+path);
    for(const edit of [...spec.edits].reverse())source=source.slice(0,edit.offset)+edit.before+source.slice(edit.offset+edit.length);
    assert.equal(hash(source),spec.beforeHash,'complete preceding D1 source '+path);return source;
}
