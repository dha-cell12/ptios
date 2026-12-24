import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
const hash=text=>createHash('sha256').update(text).digest('hex');
export const h264CommonSpecs=JSON.parse(readFileSync(new URL('./h264-common-specs.json',import.meta.url),'utf8'));
export const h264CommonParts=Object.freeze(Object.fromEntries(Object.keys(h264CommonSpecs.parts).map(name=>[
    name,readFileSync(new URL('../../shared/'+name,import.meta.url),'utf8').replaceAll('\r\n','\n')
])));
// Expand the production includes before existing source checks/extraction. The
// entire expanded translation unit must still equal the pre-consolidation one.
export function restoreH264Common(source,path,parts=h264CommonParts){
    const spec=h264CommonSpecs.files[path];if(!spec)return source;
    source=source.replaceAll('\r\n','\n');
    if(!source.includes('TLinkH264Profiles.inc'))return source;
    assert.equal(hash(source),spec.currentHash,'complete H264 adapter '+path);
    const prefix=path.startsWith('pccontrol/')?'../shared/':'../../shared/';
    for(const [name,expectedHash] of Object.entries(h264CommonSpecs.parts)){
        const body=parts[name];assert.equal(typeof body,'string',name);
        assert.equal(hash(body),expectedHash,'complete shared H264 '+name);
        const include='#include "'+prefix+name+'"\n';
        assert.equal(source.split(include).length,2,'exactly one common H264 include '+name);
        source=source.replace(include,body);
    }
    assert.equal(hash(source),spec.beforeHash,'complete preceding H264 translation unit '+path);
    return source;
}
