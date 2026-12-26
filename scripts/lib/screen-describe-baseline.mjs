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
    const spec=screenDescribeSpecs.files[path];if(!spec)return source;
    source=source.replaceAll('\r\n','\n');if(!source.includes(spec.marker))return source;
    const label=path==='pccontrol/Makefile'?'rootless pccontrol/Makefile':path==='shared/TLinkNativeBudget.h'?'shared scoped slot':path.includes('POCSocketServer')?'TrollStore frame lifecycle':path==='pccontrol/Image.xm'?'shared image store operations':'touch profile';
    assert.equal(hash(source),spec.currentHash,'complete '+label+' G1 screen geometry D1 adapter '+path);
    for(const edit of [...spec.edits].reverse())source=source.slice(0,edit.offset)+edit.before+source.slice(edit.offset+edit.length);
    assert.equal(hash(source),spec.beforeHash,'complete preceding D1 source '+path);return source;
}
