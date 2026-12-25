import assert from 'node:assert/strict';
import {restoreAppQueryBindings} from './app-query-bindings-baseline.mjs';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
export const settingMutationMakefileSpecs=JSON.parse(readFileSync(new URL('./setting-mutation-makefile-specs.json',import.meta.url),'utf8'));
const hash=s=>createHash('sha256').update(s).digest('hex');
// Only the two source-list additions are reversed for historical guards.
export function restoreSettingMutationMakefile(source,path){
 const spec=settingMutationMakefileSpecs.files[path];if(!spec)return source;
 try{source=restoreAppQueryBindings(source,path);}catch(error){assert.fail('complete '+(path==='pccontrol/Makefile'?'rootless pccontrol/Makefile':'TrollStore frame ARC exception flags')+' D1 adapter S2b1: '+error.message);}
 source=source.replaceAll('\r\n','\n');if(!source.includes(spec.line))return source;
 const label=path==='pccontrol/Makefile'?'rootless pccontrol/Makefile':'TrollStore frame ARC exception flags';
 assert.equal(hash(source),spec.currentHash,'complete '+label+' D1 adapter S2b1 native candidate '+path);
 source=source.replace(spec.line,'');assert.equal(hash(source),spec.beforeHash,'complete preceding S2b1 Makefile '+path);return source;
}
