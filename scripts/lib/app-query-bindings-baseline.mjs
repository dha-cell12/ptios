import assert from 'node:assert/strict';
import {restoreClipboardBindings} from './clipboard-bindings-baseline.mjs';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
export const appQueryBindingsSpecs=JSON.parse(readFileSync(new URL('./app-query-bindings-specs.json',import.meta.url),'utf8'));
const hash=s=>createHash('sha256').update(s).digest('hex');
// Exact A2b2 reverse layer for historical guards only. Current adapter/JS
// fixtures always compile current source, never a restored predecessor.
export function restoreAppQueryBindings(source,path){
 try{source=restoreClipboardBindings(source,path);}catch(error){assert.fail('complete A2b2 app-query bindings: '+error.message);}
 const spec=appQueryBindingsSpecs.files[path];if(!spec)return source;
 source=source.replaceAll('\r\n','\n');if(!source.includes(spec.marker))return source;
 assert.equal(hash(source),spec.currentHash,'complete A2b2 app-query bindings '+path);
 for(const edit of [...spec.edits].reverse())source=source.slice(0,edit.offset)+edit.before+source.slice(edit.offset+edit.length);
 assert.equal(hash(source),spec.beforeHash,'complete preceding A2b2 source '+path);return source;
}
