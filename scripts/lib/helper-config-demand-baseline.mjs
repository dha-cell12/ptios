import assert from 'node:assert/strict';
import {restoreTouchProfileFile} from './touch-profile-baseline.mjs';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
const hash=s=>createHash('sha256').update(s).digest('hex');
export const helperConfigDemandSpecs=JSON.parse(readFileSync(new URL('./helper-config-demand-specs.json',import.meta.url),'utf8'));
export function restoreHelperConfigDemand(source,kind='runtime'){
    const marker=kind==='runtime'?'NSDictionary *(^configProvider)(void)':'TLinkHelperConfigRead.h';
    if(!source.includes(marker))return source;
    if(kind==='runtime')source=restoreTouchProfileFile(source,'runtime');
    const spec=helperConfigDemandSpecs[kind];assert.ok(spec,kind);
    assert.equal(hash(source),spec.currentHash,'complete C02c5 '+kind);
    for(const part of [...spec.parts].reverse()){
        assert.equal(source.split(part.current).length,2,'one demand config region');source=source.replace(part.current,part.before);
    }
    assert.equal(hash(source),spec.beforeHash,'complete preceding helper/config/authority '+kind);return source;
}
