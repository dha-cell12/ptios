import assert from 'node:assert/strict';
import {writeFile,rename,rm} from 'node:fs/promises';
import {inventoryHeader, renderInventory, verifyCompiledInventory} from './lib/js-sdk-v2-example-inventory.mjs';
import {retiredInventoryHeader,renderRetiredInventory,verifyRetiredInventory} from './lib/js-sdk-v2-retired-example-inventory.mjs';
const args=process.argv.slice(2);assert.ok(args.length===0||(args.length===1&&args[0]==='--check'),'Usage: generate-js-sdk-v2-example-inventory.mjs [--check]');
if(args.length){await verifyCompiledInventory();await verifyRetiredInventory();}
else {
 for(const [path,render] of [[inventoryHeader,renderInventory],[retiredInventoryHeader,renderRetiredInventory]]){
  const staged=path+'.'+process.pid+'.'+Date.now()+'.tmp';
  try{
    await writeFile(staged,await render(),{encoding:'utf8',flag:'wx'});
    await rename(staged,path);
  }finally{await rm(staged,{force:true});}
 }
}
console.log('SDK v2 canonical example inventory '+(args.length?'current':'generated')+'.');
