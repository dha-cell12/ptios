import {restoreProductionLogBackend} from './production-log-batch-baseline.mjs';
import assert from 'node:assert/strict';
import {restoreTouchProfileFile} from './touch-profile-baseline.mjs';
import {restoreNativeTouchFrames} from './native-touch-frames-baseline.mjs';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
const hash=s=>createHash('sha256').update(s).digest('hex');
export const productionLogSpecs=JSON.parse(readFileSync(new URL('./production-log-specs.json',import.meta.url),'utf8'));
export function restoreProductionLog(source,kind='server'){
    if(kind==='injector'||kind==='header')source=restoreNativeTouchFrames(source,kind);
    if(kind==='server')source=restoreTouchProfileFile(source,'troll');
    const spec=productionLogSpecs.files[kind];
    const marker=kind==='server'?'#include "TLinkScriptLogBuffer.inc"':kind==='injector'?'#include "TLinkProductionLog.inc"':'// BEGIN bounded production log API.';
    if(!source.includes(marker))return source;
    assert.equal(hash(source),spec.currentHash,'complete bounded production log '+kind);
    for(const part of [...spec.parts].reverse()){
        assert.equal(source.split(part.current).length,2,part.name);source=source.replace(part.current,part.before);
    }
    assert.equal(hash(source),spec.beforeHash,'complete preceding production '+kind);return source;
}
export function checkProductionLogHelpers(){
    for(const [path,expected] of Object.entries(productionLogSpecs.helpers)){
        let source=readFileSync(new URL('../../'+path,import.meta.url),'utf8').replaceAll('\r\n','\n');
        if(path.endsWith('TLinkProductionLog.inc'))source=restoreProductionLogBackend(source);
        assert.equal(hash(source),expected,path);
    }
}
