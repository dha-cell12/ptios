import assert from 'node:assert/strict';
import vm from 'node:vm';
import {readSource} from '../scripts/lib/js-sdk-v2-contract.mjs';

const [args,bootstrap,loader,wait]=await Promise.all([
    'shared/jsruntime/TLinkJSArguments.js','shared/jsruntime/TLinkJSSDKBootstrap.js',
    'shared/jsruntime/TLinkJSModuleLoader.js','shared/jsruntime/TLinkJSWait.js'].map(readSource));
const nativeBootstrap=await readSource('shared/jsruntime/TLinkJSSDKBootstrap.mm');
// Windows cannot compile this Objective-C++ host. Verify the shared stop
// closure is in lexical scope before every use, including future host blocks.
function nativeStopOrder(source){
    const declarations=[...source.matchAll(/NSString\s*\*\s*\(\^pollStop\)\(void\)\s*=\s*\^NSString\s*\*\s*\{/g)];
    assert.equal(declarations.length,1,'exactly one native stop closure');
    const declaration=declarations[0],index=declaration.index;
    const references=[...source.matchAll(/\bpollStop\b/g)];
    assert.equal(references[0].index,index+declaration[0].indexOf('pollStop'),'native stop closure must be declared before every use');
    const end=source.indexOf('\n    };',index);
    const active=source.indexOf('} activeScope{'),zoom=source.indexOf('host[@"touchZoom"]=');
    assert(active>=0&&active<index&&end>index&&end<zoom,'shared stop closure must follow active owner and precede zoom');
    const body=source.slice(index,end);
    assert.match(body,/active->load\(std::memory_order_acquire\)/);
    assert.match(body,/NSString \*code=stop\(\)/);
    assert.match(body,/TLinkCurrentNativeBudget\(\)/);
    for(const [native,typed] of [['Cancelled','cancelled'],['Deadline','timeout'],['OutputLimit','output_limit']])
        assert(body.includes('case TLinkNativeStop::'+native+':return @"'+typed+'"'),'preserve native stop/budget reason');
    const zoomEnd=source.indexOf('\n    };',zoom);
    assert(zoomEnd>zoom);
    assert.match(source.slice(zoom,zoomEnd),/if\(NSString \*code=pollStop\(\)\)return TLinkJSSDK::Zoom::failure\(TLinkJSSDK::Zoom::stopped\(code\)\)/);
    return source.slice(index,end+'\n    };'.length);
}
const stopBody=nativeStopOrder(nativeBootstrap);
// Reproduce the actual old Apple compiler failure as a portable mutation.
const badOrder=nativeBootstrap.replace(stopBody,'').replace('host[@"stopCode"]=pollStop;',stopBody+'\n    host[@"stopCode"]=pollStop;');
assert.throws(()=>nativeStopOrder(badOrder),/native stop closure must be declared before every use/);
const caps=['touch.zoom','storage.stat','storage.open','file.stat'];
const zoomResult={ok:true,code:'ok',value:{completedCommands:1,injectedFrames:27,effect:'injected',cleanupComplete:true,physicalCompletionVerified:false}};
const statResult={ok:true,code:'ok',value:{schema:'storage_stat_v2',kind:'file',sizeBytes:'11',atomic:false,deviceQualified:false}};
const token='opaque-fixture-token-not-visible';
const point=(x,y,space='touch-pixels')=>({x,y,space});
const pixel=()=>({from:[point(50,150),point(150,150)],to:[point(25,150),point(175,150)],durationMs:400});
const normalized=()=>({from:[point(.25,.5,'normalized'),point(.75,.5,'normalized')],
    to:[point(.125,.5,'normalized'),point(.875,.5,'normalized')],durationMs:400});
function boot({runtime='rootfull',execution='native',pair=execution==='native',required=[],optional=caps,denied=[],forceAuthorized=false}={}){
    const context=vm.createContext({});
    const prepare=vm.runInContext('(function(){var module={exports:{}};'+args+';return module.exports;})()',context);
    let stopped=null,reply=zoomResult;
    const calls=[],reads=[];
    const host={info:{manifest:{entry:'main.js',requiredCapabilities:required,optionalCapabilities:optional},runtime,execution},
        capabilities:{features:Object.fromEntries(caps.map(cap=>[cap,{apiAvailable:true,
            backendAvailable:cap!=='touch.zoom'||pair,
            authorized:(cap!=='touch.zoom'||pair)&&!denied.includes(cap)&&(forceAuthorized||[...required,...optional].includes(cap)),
            authorizationCode:denied.includes(cap)?'license_required':'permission_denied'}]))},
        stopCode:()=>stopped,readModule:()=>{throw Error('Unexpected module read');},
        touchZoom:plan=>{calls.push(['zoom',JSON.parse(JSON.stringify(plan))]);return reply;},
        storageRead:(id,path)=>{reads.push([id,path]);return statResult;},
        storageOpen:(path,mode)=>{calls.push(['open',path,mode]);return {ok:true,code:'ok',value:{token}};},
        storageFileCall:(actualToken,method,values)=>{assert.equal(actualToken,token);calls.push(['file',method,JSON.parse(JSON.stringify(values))]);
            return method==='stat'?statResult:{ok:true,code:'ok',value:true};}};
    return {context,install:()=>vm.runInContext(bootstrap,context)(context,host,prepare,vm.runInContext(loader,context),{},vm.runInContext(wait,context)),
        stop:code=>{stopped=code;},reply:r=>{reply=r;},calls,reads};
}
function fail(result,code){
    assert.equal(result.ok,false);assert.equal(result.code,code);assert.equal(result.retryable,false);
    assert.equal(Object.prototype.hasOwnProperty.call(result,'value'),false);
}
for(const runtime of ['rootfull','trollstore']){
    const b=boot({runtime});b.install();const d=b.context.device;
    assert(Object.isFrozen(d.touch));assert.equal(typeof d.touch.zoom,'function');
    for(const plan of [pixel(),normalized()]){
        const n=b.calls.length;assert.strictEqual(d.touch.zoom(plan),zoomResult);
        assert.equal(b.calls.length,n+1);assert.deepEqual(b.calls.at(-1),['zoom',plan]);
    }
    const defaultDuration=pixel();delete defaultDuration.durationMs;
    assert.strictEqual(d.touch.zoom(defaultDuration),zoomResult);assert.deepEqual(b.calls.at(-1),['zoom',pixel()]);
    for(const n of [50,5000]){
        const plan={...pixel(),durationMs:n};assert.strictEqual(d.touch.zoom(plan),zoomResult);assert.deepEqual(b.calls.at(-1),['zoom',plan]);
    }
    let getters=0,coerces=0;
    const hostile={valueOf(){++coerces;return 50;},toString(){++coerces;return '50';}};
    const changed=f=>{const value=pixel();f(value);return value;};
    const invalid=[undefined,null,[],{},'zoom',{from:pixel().from},{to:pixel().to},Object.create(pixel()),
        {...pixel(),finger:1},{...pixel(),durationMs:49},{...pixel(),durationMs:5001},{...pixel(),durationMs:400.5},
        {...pixel(),durationMs:NaN},{...pixel(),durationMs:Infinity},{...pixel(),durationMs:true},{...pixel(),durationMs:'400'},
        {...pixel(),durationMs:hostile},{...pixel(),durationMs:undefined},
        {...pixel(),get durationMs(){++getters;return 400;}},
        {...pixel(),get from(){++getters;return pixel().from;}},
        changed(v=>v.from=[v.from[0]]),changed(v=>v.from.push(v.from[1])),changed(v=>delete v.from[0]),
        changed(v=>Object.defineProperty(v.from,'0',{get(){++getters;return point(50,150);}})),
        changed(v=>Object.defineProperty(v.from[0],'x',{get(){++getters;return 50;}})),
        changed(v=>Object.defineProperty(v.from[0],'x',{enumerable:false})),
        changed(v=>v.from.extra=true),changed(v=>v.from[Symbol('bad')]=true),changed(v=>v.from[0].extra=true),
        changed(v=>v.from[0]=Object.create(point(50,150))),changed(v=>delete v.to[0].space),
        changed(v=>v.to[0].space='native-pixels'),changed(v=>v.to[0].space='normalized'),
        changed(v=>v.from[0].x=-1),changed(v=>v.from[0].x=10000),changed(v=>v.from[0].x=1.5),
        changed(v=>v.from[0].x=NaN),changed(v=>v.from[0].x=hostile),
        {...normalized(),from:[point(1,.5,'normalized'),point(.75,.5,'normalized')]},
        {...normalized(),to:[point(-.01,.5,'normalized'),point(.875,.5,'normalized')]},
        {[Symbol('bad')]:true,...pixel()},new Proxy(pixel(),{ownKeys(){throw Error('trap');}})];
    const before=b.calls.length;
    for(const input of invalid)fail(d.touch.zoom(input),'invalid_argument');
    fail(d.touch.zoom(),'invalid_argument');fail(d.touch.zoom(pixel(),false),'invalid_argument');
    assert.equal(getters,0);assert.equal(coerces,0);assert.equal(b.calls.length,before);
    const uncertain={ok:false,code:'outcome_uncertain',error:'Uncertain',retryable:false,
        progress:{completedCommands:0,injectedFrames:1,effect:'partial_or_uncertain',cleanupComplete:false,physicalCompletionVerified:false}};
    b.reply(uncertain);assert.strictEqual(d.touch.zoom(pixel()),uncertain);assert.equal(b.calls.length,before+1);
    b.stop('cancelled');fail(d.touch.zoom(pixel()),'cancelled');assert.equal(b.calls.length,before+1);
}
for(const [options,code] of [[{execution:'helper'},'unsupported'],[{pair:false},'unsupported'],
    [{denied:['touch.zoom']},'license_required'],[{optional:[],forceAuthorized:true},'permission_denied']]){
    const b=boot(options);b.install();fail(b.context.device.touch.zoom(pixel()),code);assert.equal(b.calls.length,0);
}
for(const options of [{execution:'helper'},{pair:false},{denied:['touch.zoom']}]){
    const b=boot({...options,required:['touch.zoom']});
    assert.throws(()=>b.install(),/unsupported|license_required/);assert.equal(b.calls.length,0);
}
for(const [runtime,execution] of [['rootfull','native'],['rootfull','helper'],['trollstore','native']]){
    const b=boot({runtime,execution});b.install();const d=b.context.device;
    assert(Object.isFrozen(d.storage));assert.equal(typeof d.storage.stat,'function');
    assert.strictEqual(d.storage.stat('storage.txt'),statResult);assert.deepEqual(b.reads,[[88,'storage.txt']]);
    const opened=d.storage.open('storage.txt','rb');assert(opened.ok);const file=opened.value;
    assert(Object.isFrozen(file));assert.equal(file.mode,'rb');assert.equal(typeof file.stat,'function');
    assert.equal(file.token,undefined);assert(!JSON.stringify(file).includes(token));
    assert.strictEqual(file.stat(),statResult);assert.deepEqual(b.calls.at(-1),['file','stat',[]]);
    assert.strictEqual(file.stat.call({token:'foreign'}),statResult);assert.deepEqual(b.calls.at(-1),['file','stat',[]]);
    const c=b.calls.length,r=b.reads.length;
    let coerces=0;const hostile={toString(){++coerces;return 'storage.txt';},valueOf(){++coerces;return 'storage.txt';}};
    for(const path of [undefined,null,'','/tmp/x','../a','a/../b','a//b','a\\b','a:b','a\u0000b',hostile,{path:'storage.txt'},new String('storage.txt')])
        fail(d.storage.stat(path),'invalid_argument');
    fail(d.storage.stat(),'invalid_argument');fail(d.storage.stat('x','y'),'invalid_argument');
    fail(file.stat({path:'x'}),'invalid_argument');fail(file.stat('different.txt'),'invalid_argument');
    assert.equal(coerces,0);assert.equal(b.reads.length,r);assert.equal(b.calls.length,c);
    b.stop('cancelled');fail(d.storage.stat('storage.txt'),'cancelled');fail(file.stat(),'cancelled');
    assert.equal(b.reads.length,r);assert.equal(b.calls.length,c);
    // Read-only close remains an exact owned cleanup even after run stop.
    assert(file.close().ok);assert.deepEqual(b.calls.at(-1),['file','close',[]]);
}
for(const [options,code] of [[{denied:['storage.stat','file.stat']},'license_required'],
    [{optional:['storage.open'],forceAuthorized:true},'permission_denied']]){
    const b=boot(options);b.install();const d=b.context.device;
    fail(d.storage.stat('storage.txt'),code);assert.equal(b.reads.length,0);
    const file=d.storage.open('storage.txt').value;const n=b.calls.length;
    fail(file.stat(),code);assert.equal(b.calls.length,n);
}
console.log('SDK v2 zoom/stat JS: homogeneous own-data pair and explicit intent, no fallback/retry, storage.stat operation 88 and lexical owned file metadata PASS.');
