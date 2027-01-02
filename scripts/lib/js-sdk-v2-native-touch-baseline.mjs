import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
export const nativeTouchSpecs=JSON.parse(readFileSync(new URL('./js-sdk-v2-native-touch-specs.json',import.meta.url),'utf8'));
const hash=s=>createHash('sha256').update(s).digest('hex');
// Exact S2c inverse for historical comparisons only. Current C++/Apple fixtures
// compile current SDK-aware numeric injectors and the actual native provider.
export function restoreSDKV2NativeTouch(source,path){
    const spec=nativeTouchSpecs.files[path];if(!spec)return source;
    source=source.replaceAll('\r\n','\n');if(!source.includes(spec.marker))return source;
    // Invert only the exact later read-only raster provenance argument
    // before checking the pinned S2c bytes. No historical dispatch logic
    // or hash is changed, and unrelated edits still fail the exact check.
    const frame=path==='pccontrol/Touch.xm'?'performTouchFrame':
        path==='stream-app/streamd/TouchInjector.mm'?'POCPerformTouchFrame':null;
    if(frame){
        const current='},'+frame+',RasterBasis::FixedUIKitRenderPixels));';
        if(source.includes(current)){
            assert.equal(source.split(current).length,2,'single exact raster provenance delta '+path);
            source=source.replace(current,'},'+frame+'));');
        }
    }
    assert.equal(hash(source),spec.currentHash,'complete numeric touch SDK v2 input broker native provider '+path);
    for(const edit of [...spec.edits].reverse()){
        assert.equal(source.slice(edit.offset,edit.offset+edit.current.length),edit.current,'exact native dispatch delta '+path);
        source=source.slice(0,edit.offset)+edit.before+source.slice(edit.offset+edit.current.length);
    }
    assert.equal(hash(source),spec.beforeHash,'complete preceding S2b native source '+path);return source;
}
