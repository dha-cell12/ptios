import assert from 'node:assert/strict';
import {restoreSettingMutationMakefile} from './setting-mutation-makefile-baseline.mjs';
import {restoreTrollFrameCorrectness} from './trollstore-frame-correctness-baseline.mjs';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
const spec=JSON.parse(readFileSync(new URL('./trollstore-frame-lifecycle-specs.json',import.meta.url),'utf8'));
const hash=source=>createHash('sha256').update(source).digest('hex');
export function restoreTrollFrameLifecycle(source){
    source=restoreTrollFrameCorrectness(source);
    if(!source.includes('#include "../../shared/TLinkFrameLifecycle.h"'))return source;
    assert.equal(hash(source),spec.currentHash,'complete TrollStore frame lifecycle adapter');
    for(const edit of [...spec.edits].reverse())source=source.slice(0,edit.offset)+edit.before+source.slice(edit.offset+edit.length);
    assert.equal(hash(source),spec.beforeHash,'complete preceding TrollStore frame/store/JS/authority source');
    return source;
}
export function restoreTrollFrameMakefile(source,file){
    source=restoreSettingMutationMakefile(source,file);
    if(file!=='stream-app/streamd/Makefile'||!source.includes(' -fobjc-arc-exceptions '))return source;
    assert.equal(hash(source),spec.makefile.currentHash,'complete TrollStore frame ARC exception flags');
    source=source.replace(' -fobjc-arc-exceptions ',' ');
    assert.equal(hash(source),spec.makefile.beforeHash,'complete preceding streamd compiler configuration');return source;
}
