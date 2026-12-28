import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
export const sdkV2RecordingSpec=JSON.parse(readFileSync(new URL('./js-sdk-v2-recording-specs.json',import.meta.url),'utf8'));
const hash=source=>createHash('sha256').update(source).digest('hex');
const managedOCRSpec=JSON.parse(readFileSync(new URL('./js-sdk-v2-managed-troll-ocr-specs.json',import.meta.url),'utf8'));
export function restoreManagedTrollOCR(source,path){
    const spec=managedOCRSpec;if(path!==spec.path||!source.includes(spec.marker))return source;
    source=source.replaceAll('\r\n','\n');
    assert.equal(hash(source),spec.currentHash,'complete managed SDK OCR production source');
    for(const edit of [...spec.edits].reverse()){
        assert.equal(source.slice(edit.offset,edit.offset+edit.current.length),edit.current,'exact managed SDK OCR delta');
        source=source.slice(0,edit.offset)+edit.before+source.slice(edit.offset+edit.current.length);
    }
    assert.equal(hash(source),spec.beforeHash,'exact preceding managed SDK OCR source');
    return source;
}
// Exact S5c inverse for frozen S0/legacy source comparisons only. Current
// native recorded replay and producer fixtures always test actual source.
export function restoreSDKV2Recording(source,path){
    source=restoreManagedTrollOCR(source,path);
    const spec=sdkV2RecordingSpec;
    if(path!==spec.path||!source.includes(spec.marker))return source;
    source=source.replaceAll('\r\n','\n');
    // Exact compiler-compatibility delta after S5c: SDK Point must not resolve
    // to the global macOS SDK Point. Normalize only this complete source hash;
    // all historical snapshots and every other source byte remain pinned.
    if(hash(source)==='748f1354818ed615e7a8d799a9324ca6d6d43c3c287a72b993cd8bad8b33bca6'){
        const current='const std::vector<TLinkJSSDK::Frame::Point> &points,';
        assert.equal(source.split(current).length,2,'exact Apple SDK Point compatibility delta');
        source=source.replace(current,'const std::vector<Point> &points,');
    }
    assert.equal(hash(source),spec.currentHash,'complete S5c TrollStore native recording source');
    for(const edit of [...spec.edits].reverse()){
        assert.equal(source.slice(edit.offset,edit.offset+edit.current.length),edit.current,'exact S5c recording delta');
        source=source.slice(0,edit.offset)+edit.before+source.slice(edit.offset+edit.current.length);
    }
    assert.equal(hash(source),spec.beforeHash,'complete preceding S5c TrollStore source');
    return source;
}
