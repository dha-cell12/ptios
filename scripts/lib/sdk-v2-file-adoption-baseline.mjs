import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
const specs=JSON.parse(readFileSync(new URL('./sdk-v2-file-adoption-specs.json',import.meta.url),'utf8'));
const hash=s=>createHash('sha256').update(s).digest('hex');
const readAtAdditions=Object.freeze({
    header:Object.freeze({hash:'7d08a35e99b3d3763da81116fbce01692289ae53095aad1063bdb5dca24837b7'}),
    implementation:Object.freeze({hash:'5d50f23ef2b274371bb1f3b2b001108aaedee3af8017e2eea4a806fc00d8d1cd',
        include:'#include "jsruntime/TLinkJSFileReadAtCore.h"\n#include "jsruntime/TLinkJSStorageStatDarwin.h"\n'})
});
// Remove only the exact audited owned positional-read seam. The P5d stat,
// S3c adoption and all earlier frozen implementation checks still apply.
export function restoreSDKV2FileReadAt(source,kind){
    const marker='// BEGIN SDK v2 positional read.\n',endMarker='// END SDK v2 positional read.\n\n';
    if(!source.includes(marker)&&!source.includes('sdkReadOnlyDescriptorReadAt:'))return source;
    const spec=readAtAdditions[kind],message='complete SDK v2 descriptor positional read '+kind;
    const start=source.indexOf(marker),end=source.indexOf(endMarker,start+1);
    assert.ok(start>=0&&end>start&&source.indexOf(marker,start+1)<0,message);
    const block=source.slice(start,end+endMarker.length);
    assert.equal(hash(block),spec.hash,message);
    assert.equal(source.split(block).length,2,message);
    source=source.replace(block,'');
    if(spec.include){
        assert.equal(source.split(spec.include).length,2,message+' include');
        source=source.replace(spec.include,'');
    }
    return source;
}
const statAdditions=Object.freeze({
    header:Object.freeze({begin:'// Exact current owned descriptor metadata; never reopens by path or seeks.',
        hash:'b855e5430878add777df8ecd5530c05e16dba19e4676b07ee344f43a0f0207ae',include:'#include <sys/stat.h>\n'}),
    implementation:Object.freeze({begin:'- (BOOL)sdkReadOnlyDescriptorStat:',hash:'104035e28b3097ae5897c28a52121f6457c25fba90110ed3d3c88fb4745d797c'})
});
// P5d only extends the adopted descriptor with fixed read-only metadata.
// Remove its exact audited insertion and header include, then assert the
// original complete S3c adoption and prior implementation hashes unchanged.
export function restoreSDKV2FileStat(source,kind){
    const spec=statAdditions[kind];
    if(!source.includes('sdkReadOnlyDescriptorStat:'))return source; // historical S3c input
    const message='complete P5d SDK v2 descriptor stat '+kind;
    const start=source.indexOf(spec.begin),end=source.indexOf('// END SDK v2 adopted read-only descriptor.',start+1);
    assert.ok(start>=0&&end>start&&source.indexOf(spec.begin,start+1)<0,message);
    const block=source.slice(start,end);
    assert.equal(hash(block),spec.hash,message);
    assert.equal(source.split(block).length,2,message);
    source=source.replace(block,'');
    if(spec.include){
        assert.equal(source.split(spec.include).length,2,message+' include');
        source=source.replace(spec.include,'');
    }
    return source;
}
export function restoreSDKV2FileAdoption(source,kind){
    const spec=specs[kind];
    if(!source.includes('// BEGIN SDK v2 adopted read-only descriptor.'))return source;
    source=restoreSDKV2FileReadAt(source,kind);
    source=restoreSDKV2FileStat(source,kind);
    assert.equal(hash(source),spec.currentHash,'complete SDK v2 descriptor adoption '+kind);
    assert.equal(source.split(spec.insertion).length,2);
    source=source.replace(spec.insertion,'');
    assert.equal(hash(source),spec.beforeHash,'complete previous FileHandle '+kind);
    return source;
}
