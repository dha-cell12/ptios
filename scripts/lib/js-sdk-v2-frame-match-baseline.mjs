import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
import {restoreSDKV2FrameCrop} from './js-sdk-v2-frame-crop-baseline.mjs';
export const matchSpecs=JSON.parse(readFileSync(new URL('./js-sdk-v2-frame-match-specs.json',import.meta.url),'utf8'));
const hash=source=>createHash('sha256').update(source).digest('hex');
export function restoreSDKV2FrameMatch(source,path){
    try{source=restoreSDKV2FrameCrop(source,path);}catch(error){assert.fail('complete S3k owned image match adapter: '+error.message);}
    const spec=matchSpecs.files[path];if(!spec)return source;
    source=source.replaceAll('\r\n','\n');if(!source.includes(spec.marker))return source;
    assert.equal(hash(source),spec.currentHash,'complete S3k owned image match adapter '+path);
    for(const edit of [...spec.edits].reverse()){
        assert.equal(source.slice(edit.offset,edit.offset+edit.current.length),edit.current,'exact S3k delta '+path);
        source=source.slice(0,edit.offset)+edit.before+source.slice(edit.offset+edit.current.length);
    }
    assert.equal(hash(source),spec.beforeHash,'complete preceding S3k source '+path);return source;
}
