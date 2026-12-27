import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
export const sdkV2LegacyExamplesSpec=JSON.parse(readFileSync(new URL('./js-sdk-v2-legacy-examples-specs.json',import.meta.url),'utf8'));
const hash=source=>createHash('sha256').update(source).digest('hex');
// S5d exact inverse for historical v1 UI/comparison guards only. Current
// production examples/import and package tests always read actual source.
export function restoreSDKV2LegacyExamples(source,path){
    const spec=sdkV2LegacyExamplesSpec;
    if(path!==spec.path||!source.includes(spec.marker))return source;
    source=source.replaceAll('\r\n','\n');
    assert.equal(hash(source),spec.currentHash,'complete S5d legacy example retirement SDK v2 adoption '+path);
    for(const edit of [...spec.edits].reverse()){
        assert.equal(source.slice(edit.offset,edit.offset+edit.current.length),edit.current,'exact S5d UI retirement delta '+path);
        source=source.slice(0,edit.offset)+edit.before+source.slice(edit.offset+edit.current.length);
    }
    assert.equal(hash(source),spec.beforeHash,'complete preceding S5d UI '+path);
    return source;
}
