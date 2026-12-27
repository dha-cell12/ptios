import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
import {restoreSDKV2LegacyExamples} from './js-sdk-v2-legacy-examples-baseline.mjs';

export const sdkV2ExamplesImportSpecs=JSON.parse(readFileSync(new URL('./js-sdk-v2-examples-import-specs.json',import.meta.url),'utf8'));
const hash=source=>createHash('sha256').update(source).digest('hex');

// Exact inverse exclusively for historical frozen S1/M1b UI comparisons.
// Actual import source and production builds are never replaced by this.
export function restoreSDKV2ExamplesImport(source,path){
    source=restoreSDKV2LegacyExamples(source,path);
    const spec=sdkV2ExamplesImportSpecs.files[path];if(!spec)return source;
    source=source.replaceAll('\r\n','\n');
    if(!source.includes(spec.marker))return source;
    assert.equal(hash(source),spec.currentHash,'complete S5b example import SDK v2 adoption '+path);
    for(const edit of [...spec.edits].reverse()){
        assert.equal(source.slice(edit.offset,edit.offset+edit.current.length),edit.current,'exact S5b example import UI delta '+path);
        source=source.slice(0,edit.offset)+edit.before+source.slice(edit.offset+edit.current.length);
    }
    assert.equal(hash(source),spec.beforeHash,'complete preceding S5b UI '+path);
    return source;
}
