import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
import {restoreSDKV2FrameColor} from './js-sdk-v2-frame-color-baseline.mjs';
export const frameSpecs=JSON.parse(readFileSync(new URL('./js-sdk-v2-frame-specs.json',import.meta.url),'utf8'));
const hash=source=>createHash('sha256').update(source).digest('hex');
// S3e inverse for exact historical comparisons; runtime fixtures compile current adapters.
export function restoreSDKV2Frame(source,path){
    try{source=restoreSDKV2FrameColor(source,path);}catch(error){assert.fail('complete frame SDK v2 adoption: '+error.message);}
    const spec=frameSpecs.files[path];if(!spec)return source;
    source=source.replaceAll('\r\n','\n');if(!source.includes(spec.marker))return source;
    assert.equal(hash(source),spec.currentHash,'complete frame SDK v2 adoption '+path);
    for(const edit of [...spec.edits].reverse()){
        assert.equal(source.slice(edit.offset,edit.offset+edit.current.length),edit.current,'exact S3e frame SDK v2 delta '+path);
        source=source.slice(0,edit.offset)+edit.before+source.slice(edit.offset+edit.current.length);
    }
    assert.equal(hash(source),spec.beforeHash,'complete preceding SDK v2 frame source '+path);return source;
}
