import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
import {restoreSDKV2Recording} from './js-sdk-v2-recording-baseline.mjs';
const spec=JSON.parse(readFileSync(new URL('./js-sdk-v2-troll-describe-specs.json',import.meta.url),'utf8'));
const hash=source=>createHash('sha256').update(source).digest('hex');
export function restoreSDKV2TrollDescribe(source,path){
    source=restoreSDKV2Recording(source,path);
    if(path!==spec.path||!source.includes('// BEGIN SDK v2 S3q stored-frame geometry description.'))return source;
    source=source.replaceAll('\r\n','\n');
    assert.equal(hash(source),spec.currentHash,'complete S3q TrollStore stored geometry source');
    for(const edit of spec.edits){
        assert.equal(source.split(edit.current).length,2,'exact S3q TrollStore describe delta');
        source=source.replace(edit.current,edit.before);
    }
    assert.equal(hash(source),spec.beforeHash,'complete preceding TrollStore screenshot source');
    return source;
}
