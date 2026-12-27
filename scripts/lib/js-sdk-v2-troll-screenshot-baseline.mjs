import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
import {restoreSDKV2TrollDescribe} from './js-sdk-v2-troll-describe-baseline.mjs';
const spec=JSON.parse(readFileSync(new URL('./js-sdk-v2-troll-screenshot-specs.json',import.meta.url),'utf8'));
const hash=source=>createHash('sha256').update(source).digest('hex');
export function restoreSDKV2TrollScreenshot(source,path){
    source=restoreSDKV2TrollDescribe(source,path);
    if(path!==spec.path||!source.includes('// BEGIN SDK v2 S3p screenshot encoder include.'))return source;
    source=source.replaceAll('\r\n','\n');
    assert.equal(hash(source),spec.currentHash,'complete S3p TrollStore owned-frame screenshot source');
    for(const edit of spec.edits){
        assert.equal(source.split(edit.current).length,2,'exact S3p TrollStore screenshot delta');
        source=source.replace(edit.current,edit.before);
    }
    assert.equal(hash(source),spec.beforeHash,'complete preceding TrollStore OCR/frame source');
    return source;
}
