import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
import {restoreSDKV2TrollOCR} from './js-sdk-v2-troll-ocr-baseline.mjs';
export const cropSpecs=JSON.parse(readFileSync(new URL('./js-sdk-v2-frame-crop-specs.json',import.meta.url),'utf8'));
const hash=source=>createHash('sha256').update(source).digest('hex');
export function restoreSDKV2FrameCrop(source,path){
    source=restoreSDKV2TrollOCR(source,path);
    const spec=cropSpecs.files[path];if(!spec)return source;
    source=source.replaceAll('\r\n','\n');if(!source.includes(spec.marker))return source;
    assert.equal(hash(source),spec.currentHash,'complete S3l owned frame crop adapter '+path);
    for(const edit of [...spec.edits].reverse()){
        assert.equal(source.slice(edit.offset,edit.offset+edit.current.length),edit.current,'exact S3l delta '+path);
        source=source.slice(0,edit.offset)+edit.before+source.slice(edit.offset+edit.current.length);
    }
    assert.equal(hash(source),spec.beforeHash,'complete preceding S3l source '+path);return source;
}
