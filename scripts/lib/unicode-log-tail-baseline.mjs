import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
export const unicodeLogTailSpec=JSON.parse(readFileSync(new URL('./unicode-log-tail-specs.json',import.meta.url),'utf8'));
const hash=source=>createHash('sha256').update(source).digest('hex');
// Historical source guards only. New Apple tests compile the current fallback;
// the frozen C03x fixture also executes the exact preceding fallback separately.
// Follow-up strict byte validation. Reverse its single guarded production line
// before applying the original, unchanged full-source L1 specification.
export const unicodeStrictSuffixSpec={
 currentHash:'bf27a51fea65f38da0dee258e99ef19d725383c383cfd73858c006fb976b2bd9',
 line:"        if (!TLinkUTF8TailWindow::validUTF8((const uint8_t *)data.bytes + window.offset, window.length)) return @[];\n"
};
export function restoreStrictUnicodeSuffix(source){
    source=source.replaceAll('\r\n','\n');
    if(!source.includes('TLinkUTF8TailWindow::validUTF8('))return source;
    assert.equal(hash(source),unicodeStrictSuffixSpec.currentHash,'complete L1 unicode strict suffix');
    assert.equal(source.split(unicodeStrictSuffixSpec.line).length,2,'one strict suffix admission');
    const previous=source.replace(unicodeStrictSuffixSpec.line,'');
    assert.equal(hash(previous),unicodeLogTailSpec.currentHash,'complete preceding L1 unicode source');
    return previous;
}
export function restoreUnicodeLogTail(source){
    source=restoreStrictUnicodeSuffix(source);
    if(!source.includes('TLinkUTF8TailWindow.h'))return source;
    assert.equal(hash(source),unicodeLogTailSpec.currentHash,'complete C03bf history L1 unicode tail');
    for(const edit of [...unicodeLogTailSpec.edits].reverse())source=source.slice(0,edit.offset)+edit.before+source.slice(edit.offset+edit.length);
    assert.equal(hash(source),unicodeLogTailSpec.beforeHash,'complete preceding L1 history');return source;
}
