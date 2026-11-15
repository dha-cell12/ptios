import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
const hash=source=>createHash('sha256').update(source).digest('hex');
export const licenseRetrySpecs=JSON.parse(readFileSync(new URL('./license-retry-specs.json',import.meta.url),'utf8'));
export function restoreLicenseRetry(source){
    if(!source.includes('// BEGIN continuous license retry window.'))return source;
    assert.equal(hash(source),licenseRetrySpecs.currentHash,'complete continuous license retry coordinator');
    for(const part of [...licenseRetrySpecs.parts].reverse()){
        assert.equal(source.split(part.current).length,2,'one complete retry region');
        source=source.replace(part.current,part.before);
    }
    assert.equal(hash(source),licenseRetrySpecs.beforeHash,'complete preceding diagnostics/authority/refresh/UI/reload source');
    return source;
}
