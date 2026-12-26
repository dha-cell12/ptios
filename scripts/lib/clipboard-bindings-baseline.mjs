import assert from 'node:assert/strict';
import {restoreSDKV2Adoption} from './js-sdk-v2-adoption-baseline.mjs';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
export const clipboardBindingsSpecs=JSON.parse(readFileSync(new URL('./clipboard-bindings-specs.json',import.meta.url),'utf8'));
const hash=source=>createHash('sha256').update(source).digest('hex');
// Exact additive C1b predecessor layer for historical guards only. Current
// C1 fixtures compile current entry/JS source, never this restored source.
export function restoreClipboardBindings(source,path){
 try{source=restoreSDKV2Adoption(source,path);}catch(error){assert.fail('complete C1b clipboard bindings: '+error.message);}
 const spec=clipboardBindingsSpecs.files[path];if(!spec)return source;
 source=source.replaceAll('\r\n','\n');if(!source.includes(spec.marker))return source;
 assert.equal(hash(source),spec.currentHash,'complete C1b clipboard bindings '+path);
 for(const edit of [...spec.edits].reverse())source=source.slice(0,edit.offset)+edit.before+source.slice(edit.offset+edit.length);
 assert.equal(hash(source),spec.beforeHash,'complete preceding C1b source '+path);return source;
}
