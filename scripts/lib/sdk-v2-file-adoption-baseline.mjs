import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
const specs=JSON.parse(readFileSync(new URL('./sdk-v2-file-adoption-specs.json',import.meta.url),'utf8'));
const hash=s=>createHash('sha256').update(s).digest('hex');
export function restoreSDKV2FileAdoption(source,kind){
    const spec=specs[kind];
    if(!source.includes('// BEGIN SDK v2 adopted read-only descriptor.'))return source;
    assert.equal(hash(source),spec.currentHash,'complete SDK v2 descriptor adoption '+kind);
    assert.equal(source.split(spec.insertion).length,2);
    source=source.replace(spec.insertion,'');
    assert.equal(hash(source),spec.beforeHash,'complete previous FileHandle '+kind);
    return source;
}
