import assert from 'node:assert/strict';
import vm from 'node:vm';
import {readSource} from '../scripts/lib/js-sdk-v2-contract.mjs';

const [args,bootstrap,loader,wait]=await Promise.all([
    'shared/jsruntime/TLinkJSArguments.js','shared/jsruntime/TLinkJSSDKBootstrap.js',
    'shared/jsruntime/TLinkJSModuleLoader.js','shared/jsruntime/TLinkJSWait.js'].map(readSource));
const capability='app.open', bundleId='com.apple.calculator';
const accepted={ok:true,code:'ok',value:{schema:'app_open_v2',effect:'accepted',foregroundVerified:false,deviceQualified:false}};
function boot({platform='rootfull',execution='native',available=platform==='rootfull'&&execution==='native',
    authorized=true,required=[],optional=[capability],denial='permission_denied',expose=true}={}){
    const context=vm.createContext({});
    const prepare=vm.runInContext('(function(){var module={exports:{}};'+args+';return module.exports;})()',context);
    const declared=[...required,...optional].includes(capability);
    const calls=[];let reads=0,stopped=null,response=accepted;
    const host={info:{manifest:{entry:'main.js',requiredCapabilities:required,optionalCapabilities:optional},runtime:platform,execution},
        capabilities:{features:{[capability]:{apiAvailable:true,backendAvailable:available,authorized:available&&authorized&&declared,authorizationCode:denial}}},
        stopCode:()=>stopped,readModule:()=>{++reads;throw Error('Unexpected module read');}};
    if(expose)host.appOpen=plan=>{calls.push(JSON.parse(JSON.stringify(plan)));return response;};
    return {context,install:()=>vm.runInContext(bootstrap,context)(context,host,prepare,vm.runInContext(loader,context),{},vm.runInContext(wait,context)),
        stop:code=>{stopped=code;},reply:value=>{response=value;},stats:()=>({calls,reads})};
}
function fail(result,code,effect='none'){
    assert.equal(result.ok,false);assert.equal(result.code,code);
    assert.equal(result.retryable,false);assert.equal(result.effect,effect);
    assert.equal(Object.prototype.hasOwnProperty.call(result,'value'),false);
}
const b=boot();b.install();const device=b.context.device;
assert(Object.isFrozen(device.app));assert.equal(typeof device.app.open,'function');
assert.equal(device.openApp,undefined);assert.equal(device.app.launch,undefined);
function valid(input,expected){
    const before=b.stats().calls.length;
    assert.strictEqual(device.app.open(input),accepted);
    assert.equal(b.stats().calls.length,before+1);
    assert.deepEqual(b.stats().calls.at(-1),{bundleId:expected});
}
for(const value of [bundleId,'A','a_B-0','x.y-z_1','0'.repeat(255)])valid({bundleId:value},value);
const own=Object.create({ignored:true});own.bundleId=bundleId;valid(own,bundleId);
const nullProto=Object.assign(Object.create(null),{bundleId});valid(nullProto,bundleId);
let getters=0,coercions=0;
const hostile={toString(){++coercions;return bundleId;},valueOf(){++coercions;return bundleId;}};
const invalid=[undefined,null,[],bundleId,{},true,{bundleId:undefined},{bundleId:null},{bundleId:true},
    {bundleId:12},{bundleId:new String(bundleId)},{bundleId:hostile},{bundleId:''},{bundleId:'x'.repeat(256)},
    {bundleId:'.a'},{bundleId:'a.'},{bundleId:'a..b'},{bundleId:'x y'},{bundleId:' x'},{bundleId:'x '},
    {bundleId:'x/y'},{bundleId:'x\\y'},{bundleId:'x:y'},{bundleId:'x?y'},{bundleId:'x;y'},{bundleId:'x%20y'},
    {bundleId:'\u00e9'},{bundleId:'x\u{1f4a1}'},{bundleId:'x\n'},{bundleId:'x\r'},{bundleId:'x\u2028'},{bundleId:'x\u2029'},
    {bundleId:'x\u0000'},{bundleId:'x\u007f'},{bundleId:'x\ud800'},{bundleId:'x\u200f'},
    {bundleId,url:'https://example.invalid'},{bundleId,timeoutMs:1000},{bundleId,wait:true},
    Object.create({bundleId}),{get bundleId(){++getters;return bundleId;}},
    Object.defineProperty({},'bundleId',{value:bundleId,enumerable:false}),
    {[Symbol('extra')]:true,bundleId},
    new Proxy({bundleId},{ownKeys(){throw Error('trap');}})];
const before=b.stats().calls.length;
for(const input of invalid)fail(device.app.open(input),'invalid_argument');
fail(device.app.open(),'invalid_argument');fail(device.app.open({bundleId},true),'invalid_argument');
assert.equal(getters,0);assert.equal(coercions,0);assert.equal(b.stats().calls.length,before);
for(const reply of [
    {ok:false,code:'busy',error:'Busy',retryable:false,effect:'none'},
    {ok:false,code:'permission_denied',error:'Denied',retryable:false,effect:'none'},
    {ok:false,code:'outcome_uncertain',error:'Uncertain',retryable:false,effect:'maybe_launched'},
    accepted
]){
    b.reply(reply);const n=b.stats().calls.length;
    assert.strictEqual(device.app.open({bundleId}),reply);
    assert.equal(b.stats().calls.length,n+1,'each admitted invocation reaches native once, no retry');
}
b.stop('cancelled');const stopped=b.stats().calls.length;
fail(device.app.open({bundleId}),'cancelled');assert.equal(b.stats().calls.length,stopped);
for(const [options,code] of [
    [{platform:'trollstore'},'unsupported'],[{execution:'helper'},'unsupported'],[{available:false},'unsupported'],
    [{authorized:false},'permission_denied'],[{authorized:false,denial:'license_required'},'license_required'],
    [{optional:[]},'permission_denied']
]){
    const gate=boot(options);gate.install();
    assert.equal(typeof gate.context.device.app.open,'function');fail(gate.context.device.app.open({bundleId}),code);
    assert.equal(gate.stats().calls.length,0);
    if(code!=='permission_denied'||options.authorized===false){
        const required=boot({...options,required:[capability],optional:[]});
        assert.throws(()=>required.install(),new RegExp(code));
        assert.equal(required.stats().calls.length,0);assert.equal(required.stats().reads,0);
    }
}
const required=boot({required:[capability],optional:[]});required.install();
assert.strictEqual(required.context.device.app.open({bundleId}),accepted);
assert.equal(required.stats().calls.length,1);
const absent=boot({expose:false});absent.install();assert.equal(absent.context.device.app?.open,undefined);
console.log('SDK v2 app.open JS: exact data-record and ASCII bundle ID, declared/native-only authority, definite versus uncertain response, one dispatch and no replay PASS.');
