import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
export const touchRPCSpecs=JSON.parse(readFileSync(new URL('./js-sdk-v2-touch-rpc-specs.json',import.meta.url),'utf8'));
const hash=s=>createHash('sha256').update(s).digest('hex');
// Exact S2d inverse: only historical comparisons use the restored predecessor.
// Production and current native fixtures compile the current source.
export function restoreSDKV2TouchRPC(source,path){
    const spec=touchRPCSpecs.files[path];if(!spec)return source;
    source=source.replaceAll('\r\n','\n');if(!source.includes(spec.marker))return source;
    assert.equal(hash(source),spec.currentHash,'complete C1b clipboard bindings SDK v2 adoption helper touch RPC '+path);
    // Offsets are in the predecessor. Undo in ascending order.
    for(const edit of spec.edits){
        assert.equal(source.slice(edit.offset,edit.offset+edit.current.length),edit.current,'exact helper touch RPC delta '+path);
        source=source.slice(0,edit.offset)+edit.before+source.slice(edit.offset+edit.current.length);
    }
    assert.equal(hash(source),spec.beforeHash,'complete preceding helper RPC '+path);return source;
}
