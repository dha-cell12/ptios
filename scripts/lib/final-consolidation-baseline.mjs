import assert from 'node:assert/strict';
import {restoreAppQueryBindings} from './app-query-bindings-baseline.mjs';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
const hash=text=>createHash('sha256').update(text).digest('hex');
export const finalConsolidationSpecs=JSON.parse(readFileSync(new URL('./final-consolidation-specs.json',import.meta.url),'utf8'));
export const finalConsolidationParts=Object.freeze(Object.fromEntries(Object.keys(finalConsolidationSpecs.parts).map(name=>[
    name,readFileSync(new URL('../../shared/'+name,import.meta.url),'utf8').replaceAll('\r\n','\n')
])));
function tokens(source,edit={}){
    if(edit.formatLiteral)source=source.replace(edit.formatLiteral,'lineFormat');
    if(edit.implicitCGFloat)source=source.replaceAll('(CGFloat)','');
    return (source.match(/"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*'|\/\/[^\n]*|\/\*[\s\S]*?\*\/|\s+|[^\s]/g)||[])
        .filter(token=>!/^\s+$/.test(token)&&!token.startsWith('//')&&!token.startsWith('/*')).join('');
}
export function restoreFinalConsolidation(source,path,parts=finalConsolidationParts){
    try{source=restoreAppQueryBindings(source,path);}catch(error){assert.fail('complete final consolidation adapter: '+error.message);}
    const spec=finalConsolidationSpecs.files[path];if(!spec)return source;
    source=source.replaceAll('\r\n','\n');
    if(!spec.edits.some(edit=>source.includes(edit.common)))return source;
    assert.equal(hash(source),spec.currentHash,'complete final consolidation adapter '+path);
    for(const edit of spec.edits){
        const body=parts[edit.common];assert.equal(typeof body,'string',edit.common);
        assert.equal(hash(body),finalConsolidationSpecs.parts[edit.common],'complete final shared body '+edit.common);
        assert.equal(tokens(edit.before,edit),tokens(body,edit),'complete preceding body tokens '+path);
        assert.equal(source.split(edit.after).length,2,'one final shared body adapter '+path);
        source=source.replace(edit.after,edit.before);
    }
    assert.equal(hash(source),spec.beforeHash,'complete preceding final consolidation source '+path);
    return source;
}
