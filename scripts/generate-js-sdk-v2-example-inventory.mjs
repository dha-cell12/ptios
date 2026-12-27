import assert from 'node:assert/strict';
import {writeFile} from 'node:fs/promises';
import {inventoryHeader, renderInventory, verifyCompiledInventory} from './lib/js-sdk-v2-example-inventory.mjs';
const args=process.argv.slice(2);assert.ok(args.length===0||(args.length===1&&args[0]==='--check'),'Usage: generate-js-sdk-v2-example-inventory.mjs [--check]');
if(args.length)await verifyCompiledInventory();
else await writeFile(inventoryHeader,await renderInventory(),'utf8');
console.log('SDK v2 canonical example inventory '+(args.length?'current':'generated')+'.');
