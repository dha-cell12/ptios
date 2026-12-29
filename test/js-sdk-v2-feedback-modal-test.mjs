import assert from 'node:assert/strict';
import vm from 'node:vm';
import {readSource} from '../scripts/lib/js-sdk-v2-contract.mjs';
const [args,bootstrap,loader,wait]=await Promise.all(['shared/jsruntime/TLinkJSArguments.js','shared/jsruntime/TLinkJSSDKBootstrap.js','shared/jsruntime/TLinkJSModuleLoader.js','shared/jsruntime/TLinkJSWait.js'].map(readSource));
const caps=['feedback.alert','feedback.dialog'];
function boot({platform='rootfull',execution='native',available=platform==='rootfull'&&execution==='native',
    authorized=true,required=[],declared=caps,hosts=['alert','dialog'],denial='permission_denied'}={}){
    const ctx=vm.createContext({}),prepare=vm.runInContext('(function(){var module={exports:{}};'+args+';return module.exports;})()',ctx);
    let calls=[],reads=0,stopped=null,returned=null,reply=null;
    const host={info:{manifest:{entry:'main.js',requiredCapabilities:required,optionalCapabilities:declared},runtime:platform,execution},
        capabilities:{features:Object.fromEntries(caps.map(cap=>[cap,{apiAvailable:true,backendAvailable:available,authorized:available&&authorized&&declared.includes(cap),authorizationCode:denial}]))},
        stopCode:()=>stopped,readModule:()=>{reads++;throw Error('Unexpected module read');}};
    for(const kind of hosts)host[kind==='alert'?'feedbackAlert':'feedbackDialog']=plan=>{
        calls.push({kind,plan:JSON.parse(JSON.stringify(plan))});
        returned=reply||{ok:true,code:'ok',value:{schema:kind==='alert'?'feedback_alert_v2':'feedback_dialog_v2',
            response:kind==='alert'?'acknowledged':'choice',choiceIndex:kind==='alert'?null:0}};
        return returned;
    };
    return {ctx,install:()=>vm.runInContext(bootstrap,ctx)(ctx,host,prepare,vm.runInContext(loader,ctx),{},vm.runInContext(wait,ctx)),
        stop:code=>{stopped=code;},setReply:r=>{reply=r;},stats:()=>({calls,reads,returned})};
}
function denied(result,code){
    assert.equal(result.ok,false);assert.equal(result.code,code);assert.equal(result.retryable,false);assert.equal(result.effect,'none');
    assert.equal(Object.prototype.hasOwnProperty.call(result,'value'),false);
}
const b=boot();b.install();const d=b.ctx.device;
assert(Object.isFrozen(d.feedback));assert.equal(typeof d.feedback.alert,'function');assert.equal(typeof d.feedback.dialog,'function');
for(const key of ['toast','vibrate'])assert.equal(d.feedback[key],undefined);
function accept(kind,input,expected){
    const result=d.feedback[kind](input);
    assert.strictEqual(result,b.stats().returned);
    assert.deepEqual(b.stats().calls.at(-1),{kind,plan:expected});
}
accept('alert',{text:'Ready'},{text:'Ready',timeoutMs:10000});
accept('dialog',{text:'Choose',choices:['Yes','No']},{text:'Choose',choices:['Yes','No'],timeoutMs:10000});
for(const text of ['a'.repeat(128),'\u{1f600}'.repeat(128),'\u0800'.repeat(128),' ','\u00a0','\u2028','e\u0301','\udbff\udfff','a;;b']){
    accept('alert',{text,timeoutMs:1000},{text,timeoutMs:1000});
    accept('dialog',{text,choices:['a'],timeoutMs:30000},{text,choices:['a'],timeoutMs:30000});
}
for(const choices of [['a'],['a','A'],['\u00e9','e\u0301'],['\u{1f600}'.repeat(32),'\u0800'.repeat(32)],[' ']])
    accept('dialog',{text:'Ready',choices},{text:'Ready',choices,timeoutMs:10000});
const proto=Object.create({timeoutMs:1000});proto.text='Own';accept('alert',proto,{text:'Own',timeoutMs:10000});
const nullProto=Object.create(null);nullProto.text='Own';nullProto.choices=['a'];
accept('dialog',nullProto,{text:'Own',choices:['a'],timeoutMs:10000});
let getters=0,coerces=0;
const hostile={toString(){coerces++;return 'bad';},valueOf(){coerces++;return 10000;}};
const invalidOptions=[undefined,null,[],{},'',{text:undefined},{text:null},{text:123},{text:new String('ok')},{text:hostile},
    {text:''},{text:'a'.repeat(129)},{text:'\u{1f600}'.repeat(129)},{text:'\ud800'},{text:'\udc00'},{text:'\ud800x'},
    {text:'ok',title:'Arbitrary title'},{text:'ok',input:'password'},{text:'ok',password:true},{text:'ok',cancel:'No'},
    {text:'ok',timeout:1},{text:'ok',timeoutMs:'1000'},{text:'ok',timeoutMs:999},{text:'ok',timeoutMs:30001},
    {text:'ok',timeoutMs:1000.5},{text:'ok',timeoutMs:NaN},{text:'ok',timeoutMs:Infinity},{text:'ok',timeoutMs:null},
    {text:'ok',timeoutMs:undefined},{text:'ok',timeoutMs:hostile},Object.create({text:'inherited'}),
    {get text(){getters++;return 'ok';}}, {text:'ok',get timeoutMs(){getters++;return 10000;}},
    {text:'ok',[Symbol('bad')]:true},Object.defineProperty({},'text',{value:'x',enumerable:false}),
    Object.defineProperty({text:'ok'},'timeoutMs',{value:10000}),new Proxy({text:'ok'},{ownKeys(){throw Error('trap');}})];
const prior=b.stats().calls.length;
for(const value of invalidOptions)denied(d.feedback.alert(value),'invalid_argument');
for(const value of invalidOptions)denied(d.feedback.dialog(value),'invalid_argument');
denied(d.feedback.alert({text:'ok',choices:['a']}),'invalid_argument');
const inheritedArray=Array(1);Object.setPrototypeOf(inheritedArray,{0:'inherited'});
const badChoices=[undefined,null,{},'yes',[],['a','b','c'],['a','b','c','d'],['a','a'],[''],['a'.repeat(33)],['\u{1f600}'.repeat(33)],
    ['\ud800'],['\udfff'],['x\u0000'],['a',null],['a',true],[123],[hostile],[new String('a')],Array(1),['a',,'b'],inheritedArray,
    Object.defineProperty([],'0',{value:'a',enumerable:false}),Object.assign(['a'],{extra:'b'}),Object.assign(['a'],{[Symbol('x')]:'b'}),
    Object.defineProperty(['a'],'0',{get(){getters++;return 'a';}}),new Proxy(['a'],{ownKeys(){throw Error('trap');}})];
for(const choices of badChoices)denied(d.feedback.dialog({text:'ok',choices}),'invalid_argument');
for(const code of [...Array.from({length:32},(_,i)=>i),...Array.from({length:33},(_,i)=>127+i),0x061c,0x200e,0x200f,
    0x202a,0x202b,0x202c,0x202d,0x202e,0x2066,0x2067,0x2068,0x2069]){
    const control=String.fromCharCode(code);
    denied(d.feedback.alert({text:'x'+control+'y'}),'invalid_argument');
    denied(d.feedback.dialog({text:'x'+control+'y',choices:['a']}),'invalid_argument');
    denied(d.feedback.dialog({text:'ok',choices:['x'+control+'y']}),'invalid_argument');
}
denied(d.feedback.alert(),'invalid_argument');denied(d.feedback.alert({text:'ok'},true),'invalid_argument');
denied(d.feedback.dialog(),'invalid_argument');denied(d.feedback.dialog({text:'ok',choices:['a']},true),'invalid_argument');
assert.equal(getters,0);assert.equal(coerces,0);assert.equal(b.stats().calls.length,prior);
for(const value of [
    {ok:true,code:'ok',value:{schema:'feedback_dialog_v2',response:'choice',choiceIndex:1}},
    {ok:true,code:'ok',value:{schema:'feedback_dialog_v2',response:'cancel',choiceIndex:null}},
    {ok:false,code:'timeout',error:'Timed out',retryable:false,effect:'maybe_shown',
        transport:{schema:'feedback_modal_transport_v1',retirement:'receipt',closed:true,responseFlagClass:3,serviceTTLSeconds:9}},
    {ok:false,code:'outcome_uncertain',error:'Uncertain',retryable:false,effect:'maybe_shown',
        transport:{schema:'feedback_modal_transport_v1',retirement:'pending',closed:false,responseFlagClass:-1}},
    {ok:false,code:'outcome_uncertain',error:'Uncertain',retryable:false,effect:'maybe_shown'},
    {ok:false,code:'permission_denied',error:'Denied',retryable:false,effect:'none'}
]){
    const n=b.stats().calls.length;b.setReply(value);
    assert.strictEqual(d.feedback.dialog({text:'ok',choices:['a','b']}),value);assert.equal(b.stats().calls.length,n+1);
    assert.strictEqual(d.feedback.alert({text:'ok'}),value);assert.equal(b.stats().calls.length,n+2);
}
b.stop('cancelled');const n=b.stats().calls.length;
denied(d.feedback.alert({text:'ok'}),'cancelled');denied(d.feedback.dialog({text:'ok',choices:['a']}),'cancelled');
assert.equal(b.stats().calls.length,n);
for(const [options,code] of [[{platform:'trollstore'},'unsupported'],[{execution:'helper'},'unsupported'],
    [{available:false},'unsupported'],[{authorized:false},'permission_denied'],[{declared:[]},'permission_denied'],
    [{authorized:false,denial:'license_required'},'license_required']]){
    const gate=boot(options);gate.install();
    denied(gate.ctx.device.feedback.alert({text:'ok'}),code);
    denied(gate.ctx.device.feedback.dialog({text:'ok',choices:['a']}),code);
    assert.equal(gate.stats().calls.length,0);
    const required=boot({...options,required:caps});assert.throws(()=>required.install(),new RegExp(code));
    assert.equal(required.stats().calls.length,0);assert.equal(required.stats().reads,0);
}
for(const hosts of [[],['alert'],['dialog']]){
    const one=boot({hosts});one.install();const device=one.ctx.device;
    for(const key of ['alert','dialog'])assert.equal(typeof device.feedback?.[key],hosts.includes(key)?'function':'undefined');
}
console.log('SDK v2 modal: bounded Unicode/data-only options, dense unique choices, exact result forwarding, refusal/no retry PASS.');
