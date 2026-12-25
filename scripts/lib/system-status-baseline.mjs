import {restoreDeviceSettings} from './device-settings-baseline.mjs';
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
export const systemStatusSpecs=JSON.parse(readFileSync(new URL('./system-status-specs.json',import.meta.url),'utf8'));
const hash=source=>createHash('sha256').update(source).digest('hex');
// Exact S1 reverse layer for frozen historical source guards only.
// Current native fixtures compile the current status branches and owner scope.
export function restoreSystemStatus(source,path){
    source=restoreDeviceSettings(source,path);
    const spec=systemStatusSpecs.files[path];if(!spec)return source;
    source=source.replaceAll('\r\n','\n');if(!source.includes(spec.marker))return source;
    const label=path.includes('POCSocketServer')?'TrollStore frame lifecycle':path==='pccontrol/Task.xm'?'shared zoom':'touch profile';
    assert.equal(hash(source),spec.currentHash,'complete '+label+' G1 screen geometry D1 adapter S1 status '+path);
    for(const edit of [...spec.edits].reverse())source=source.slice(0,edit.offset)+edit.before+source.slice(edit.offset+edit.length);
    assert.equal(hash(source),spec.beforeHash,'complete preceding S1 source '+path);return source;
}
