import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
export const sdkV2RecordingSpec=JSON.parse(readFileSync(new URL('./js-sdk-v2-recording-specs.json',import.meta.url),'utf8'));
const hash=source=>createHash('sha256').update(source).digest('hex');
// Exact S5c inverse for frozen S0/legacy source comparisons only. Current
// native recorded replay and producer fixtures always test actual source.
export function restoreSDKV2Recording(source,path){
    const spec=sdkV2RecordingSpec;
    if(path!==spec.path||!source.includes(spec.marker))return source;
    source=source.replaceAll('\r\n','\n');
    assert.equal(hash(source),spec.currentHash,'complete S5c TrollStore native recording source');
    for(const edit of [...spec.edits].reverse()){
        assert.equal(source.slice(edit.offset,edit.offset+edit.current.length),edit.current,'exact S5c recording delta');
        source=source.slice(0,edit.offset)+edit.before+source.slice(edit.offset+edit.current.length);
    }
    assert.equal(hash(source),spec.beforeHash,'complete preceding S5c TrollStore source');
    return source;
}
