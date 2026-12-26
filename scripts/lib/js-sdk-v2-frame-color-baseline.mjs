import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
import {restoreSDKV2FrameScan} from './js-sdk-v2-frame-scan-baseline.mjs';
export const colorSpecs=JSON.parse(readFileSync(new URL('./js-sdk-v2-frame-color-specs.json',import.meta.url),'utf8'));
const hash=source=>createHash('sha256').update(source).digest('hex');
// Exact S3f inverse. Only historical comparisons receive restored text.
export function restoreSDKV2FrameColor(source,path){
    try{source=restoreSDKV2FrameScan(source,path);}catch(error){assert.fail('complete S3f owned frame pixel adapter: '+error.message);}
    const spec=colorSpecs.files[path];if(!spec)return source;
    source=source.replaceAll('\r\n','\n');if(!source.includes(spec.marker))return source;
    assert.equal(hash(source),spec.currentHash,'complete S3f owned frame pixel adapter '+path);
    for(const edit of [...spec.edits].reverse()){
        assert.equal(source.slice(edit.offset,edit.offset+edit.current.length),edit.current,'exact S3f frame pixel delta '+path);
        source=source.slice(0,edit.offset)+edit.before+source.slice(edit.offset+edit.current.length);
    }
    assert.equal(hash(source),spec.beforeHash,'complete preceding S3f frame source '+path);return source;
}
