import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {readFile} from 'node:fs/promises';
import {join} from 'node:path';
import {root} from './js-sdk-v2-contract.mjs';

export const retiredInventoryHeader=join(root,'shared/jsruntime/TLinkJSRetiredExamplesInventory.h');
export async function renderRetiredInventory(){
  const archive=JSON.parse(await readFile(join(root,'test/fixtures/legacy-js-v1/inventory.json'),'utf8'));
  const prefix='layout/var/mobile/Library/TLinkauto/scripts/examples/';
  const rows=[];
  for(const entry of archive.entries.filter(e=>e.previousPath.startsWith(prefix))){
    const path=entry.previousPath.slice(prefix.length),parts=path.split('/');
    assert.equal(parts.length,2);assert.ok(parts[0].endsWith('.tl'));
    const bytes=await readFile(join(root,entry.path));
    assert.equal(bytes.length,entry.bytes);assert.equal(createHash('sha256').update(bytes).digest('hex'),entry.sha256);
    rows.push({...entry,bundle:parts[0],file:parts[1]});
  }
  rows.sort((a,b)=>{const x=a.bundle+'/'+a.file,y=b.bundle+'/'+b.file;return x<y?-1:x>y?1:0;});
  assert.equal(rows.length,63);assert.equal(new Set(rows.map(r=>r.bundle)).size,21);
  return '// Generated from the pinned historical Root JS v1 blobs; hashes only, no executable scripts.\n'+
    '#pragma once\n#include <cstddef>\nnamespace TLinkJSSDK { namespace ExamplesMigration {\n'+
    'struct RetiredFile {const char *bundle; const char *file; size_t bytes; const char *sha256;};\n'+
    'inline const RetiredFile *retiredFiles(size_t &count){\n    static constexpr RetiredFile files[]={\n'+
    rows.map(r=>'        {'+JSON.stringify(r.bundle)+', '+JSON.stringify(r.file)+', '+r.bytes+', "'+r.sha256+'"},').join('\n')+
    '\n    };count=sizeof(files)/sizeof(files[0]);return files;\n}\n}}\n';
}
export async function verifyRetiredInventory(){
  assert.equal((await readFile(retiredInventoryHeader,'utf8')).replaceAll('\r\n','\n'),await renderRetiredInventory(),
    'Retired example fingerprints stale: run generate-js-sdk-v2-example-inventory.mjs');
}
