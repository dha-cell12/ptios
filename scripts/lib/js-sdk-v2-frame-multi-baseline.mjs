import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
import {restoreSDKV2Image} from './js-sdk-v2-image-baseline.mjs';
export const multiSpecs=JSON.parse(readFileSync(new URL('./js-sdk-v2-frame-multi-specs.json',import.meta.url),'utf8'));
const hash=source=>createHash('sha256').update(source).digest('hex');
// Reverse only reviewed S3i insertions before the unchanged historical checks.
export function restoreSDKV2FrameMulti(source,path){
    try{source=restoreSDKV2Image(source,path);}catch(error){assert.fail('complete S3i owned multi-color adapter: '+error.message);}
    const spec=multiSpecs.files[path];if(!spec)return source;
    source=source.replaceAll('\r\n','\n');if(!source.includes(spec.marker))return source;
    assert.equal(hash(source),spec.currentHash,'complete S3i owned multi-color adapter '+path);
    for(const edit of [...spec.edits].reverse()){
        assert.equal(source.slice(edit.offset,edit.offset+edit.current.length),edit.current,'exact S3i multi-color delta '+path);
        source=source.slice(0,edit.offset)+edit.before+source.slice(edit.offset+edit.current.length);
    }
    assert.equal(hash(source),spec.beforeHash,'complete preceding S3i frame source '+path);return source;
}
