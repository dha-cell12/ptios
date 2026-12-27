import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
import {restoreSDKV2FrameMatch} from './js-sdk-v2-frame-match-baseline.mjs';
export const imageSpecs=JSON.parse(readFileSync(new URL('./js-sdk-v2-image-specs.json',import.meta.url),'utf8'));
const hash=source=>createHash('sha256').update(source).digest('hex');
export function restoreSDKV2Image(source,path){
    try{source=restoreSDKV2FrameMatch(source,path);}catch(error){assert.fail('complete S3j owned image adapter: '+error.message);}
    const spec=imageSpecs.files[path];if(!spec)return source;
    source=source.replaceAll('\r\n','\n');if(!source.includes(spec.marker))return source;
    assert.equal(hash(source),spec.currentHash,'complete S3j owned image adapter '+path);
    for(const edit of [...spec.edits].reverse()){
        assert.equal(source.slice(edit.offset,edit.offset+edit.current.length),edit.current,'exact S3j delta '+path);
        source=source.slice(0,edit.offset)+edit.before+source.slice(edit.offset+edit.current.length);
    }
    assert.equal(hash(source),spec.beforeHash,'complete preceding S3j source '+path);return source;
}
