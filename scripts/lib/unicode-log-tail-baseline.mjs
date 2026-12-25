import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
export const unicodeLogTailSpec=JSON.parse(readFileSync(new URL('./unicode-log-tail-specs.json',import.meta.url),'utf8'));
const hash=source=>createHash('sha256').update(source).digest('hex');
// Historical source guards only. New Apple tests compile the current fallback;
// the frozen C03x fixture also executes the exact preceding fallback separately.
export function restoreUnicodeLogTail(source){
    source=source.replaceAll('\r\n','\n');
    if(!source.includes('TLinkUTF8TailWindow.h'))return source;
    assert.equal(hash(source),unicodeLogTailSpec.currentHash,'complete C03bf history L1 unicode tail');
    for(const edit of [...unicodeLogTailSpec.edits].reverse())source=source.slice(0,edit.offset)+edit.before+source.slice(edit.offset+edit.length);
    assert.equal(hash(source),unicodeLogTailSpec.beforeHash,'complete preceding L1 history');return source;
}
