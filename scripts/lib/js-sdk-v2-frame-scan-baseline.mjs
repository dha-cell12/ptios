import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
import {restoreSDKV2FrameMulti} from './js-sdk-v2-frame-multi-baseline.mjs';
export const scanSpecs=JSON.parse(readFileSync(new URL('./js-sdk-v2-frame-scan-specs.json',import.meta.url),'utf8'));
const hash=source=>createHash('sha256').update(source).digest('hex');
// Exact S3g inverse for historical validators; compile current source in fixtures.
export function restoreSDKV2FrameScan(source,path){
    try{source=restoreSDKV2FrameMulti(source,path);}catch(error){assert.fail('complete S3g owned frame scan adapter: '+error.message);}
    const spec=scanSpecs.files[path];if(!spec)return source;
    source=source.replaceAll('\r\n','\n');if(!source.includes(spec.marker))return source;
    assert.equal(hash(source),spec.currentHash,'complete S3g owned frame scan adapter '+path);
    for(const edit of [...spec.edits].reverse()){
        assert.equal(source.slice(edit.offset,edit.offset+edit.current.length),edit.current,'exact S3g frame scan delta '+path);
        source=source.slice(0,edit.offset)+edit.before+source.slice(edit.offset+edit.current.length);
    }
    assert.equal(hash(source),spec.beforeHash,'complete preceding S3g frame source '+path);return source;
}
