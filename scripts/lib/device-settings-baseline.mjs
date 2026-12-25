import assert from 'node:assert/strict';
import {restoreAppQueryBindings} from './app-query-bindings-baseline.mjs';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
export const deviceSettingsSpecs=JSON.parse(readFileSync(new URL('./device-settings-specs.json',import.meta.url),'utf8'));
const hash=s=>createHash('sha256').update(s).digest('hex');
// S2a exact reverse layer for historical guards only. Production fixtures
// compile the current task/owner/settings branches, never this restored copy.
export function restoreDeviceSettings(source,path){
 const label=path.includes('POCSocketServer')?'TrollStore frame lifecycle':path==='pccontrol/Task.xm'?'shared zoom':'touch profile';
 try{source=restoreAppQueryBindings(source,path);}catch(error){assert.fail('complete '+label+' G1 screen geometry D1 adapter S1 status S2a settings: '+error.message);}
 const spec=deviceSettingsSpecs.files[path];if(!spec)return source;
 source=source.replaceAll('\r\n','\n');if(!source.includes(spec.marker))return source;
 assert.equal(hash(source),spec.currentHash,'complete '+label+' G1 screen geometry D1 adapter S1 status S2a settings '+path);
 for(const edit of [...spec.edits].reverse())source=source.slice(0,edit.offset)+edit.before+source.slice(edit.offset+edit.length);
 assert.equal(hash(source),spec.beforeHash,'complete preceding S2a settings source '+path);return source;
}
