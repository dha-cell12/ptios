import assert from 'node:assert/strict';
import {restoreSDKV2NativeTouch} from './js-sdk-v2-native-touch-baseline.mjs';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
export const inputBrokerSpecs=JSON.parse(readFileSync(new URL('./js-sdk-v2-input-broker-specs.json',import.meta.url),'utf8'));
const hash=source=>createHash('sha256').update(source).digest('hex');
// Exact inverse for historical source comparison only. Current native fixtures
// always compile the broker-guarded injectors, never this predecessor source.
export function restoreSDKV2InputBroker(source,path){
    source=restoreSDKV2NativeTouch(source,path);
    const spec=inputBrokerSpecs.files[path];if(!spec)return source;
    source=source.replaceAll('\r\n','\n');
    if(!source.includes(spec.marker))return source;
    assert.equal(hash(source),spec.currentHash,'complete numeric touch SDK v2 input broker '+path);
    // Offsets refer to the predecessor. Remove additions from left to right so
    // each next offset is correct after earlier insertions have been removed.
    for(const edit of spec.edits){
        assert.equal(source.slice(edit.offset,edit.offset+edit.current.length),edit.current,'exact input admission delta '+path);
        source=source.slice(0,edit.offset)+edit.before+source.slice(edit.offset+edit.current.length);
    }
    assert.equal(hash(source),spec.beforeHash,'complete preceding input admission '+path);return source;
}
