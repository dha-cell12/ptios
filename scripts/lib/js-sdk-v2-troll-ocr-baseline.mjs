import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
import {restoreSDKV2TrollScreenshot} from './js-sdk-v2-troll-screenshot-baseline.mjs';
const spec=JSON.parse(readFileSync(new URL('./js-sdk-v2-troll-ocr-specs.json',import.meta.url),'utf8'));
const hash=source=>createHash('sha256').update(source).digest('hex');
export function restoreSDKV2TrollOCR(source,path){
    source=restoreSDKV2TrollScreenshot(source,path);
    if(path!==spec.path||!source.includes('// BEGIN SDK v2 S3n stored-frame OCR declaration.'))return source;
    source=source.replaceAll('\r\n','\n');
    assert.equal(hash(source),spec.currentHash,'complete S3n TrollStore stored-frame OCR source');
    for(const edit of spec.edits){
        assert.equal(source.split(edit.current).length,2,'exact S3n TrollStore OCR delta');
        source=source.replace(edit.current,edit.before);
    }
    assert.equal(hash(source),spec.beforeHash,'complete preceding TrollStore frame source');
    return source;
}
