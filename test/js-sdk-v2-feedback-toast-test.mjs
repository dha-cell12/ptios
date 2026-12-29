import assert from 'node:assert/strict';
import vm from 'node:vm';
import {readSource} from '../scripts/lib/js-sdk-v2-contract.mjs';
const [args,bootstrap,loader,wait]=await Promise.all(['shared/jsruntime/TLinkJSArguments.js','shared/jsruntime/TLinkJSSDKBootstrap.js','shared/jsruntime/TLinkJSModuleLoader.js','shared/jsruntime/TLinkJSWait.js'].map(readSource));
const cap='feedback.toast';
const queued=durationMs=>({ok:true,code:'ok',value:{schema:'feedback_toast_v2',status:'queued',effect:'queued',renderedVerified:false,deviceQualified:false,durationMs}});
function boot({platform='rootfull',execution='native',available=true,authorized=true,hasHost=true,required=[],declared=[cap],denial='permission_denied'}={}){
    const ctx=vm.createContext({}),prepare=vm.runInContext('(function(){var module={exports:{}};'+args+';return module.exports;})()',ctx);
    let calls=0,reads=0,last=null,stopped=null,returned=null,reply=null;
    const host={info:{manifest:{entry:'main.js',requiredCapabilities:required,optionalCapabilities:declared},runtime:platform,execution},
        capabilities:{features:{[cap]:{apiAvailable:available,backendAvailable:available,authorized:available&&authorized&&declared.includes(cap),authorizationCode:denial}}},
        stopCode:()=>stopped,readModule:()=>{reads++;throw Error('Unexpected module read');}};
    if(hasHost)host.feedbackToast=plan=>{calls++;last=JSON.parse(JSON.stringify(plan));returned=reply||queued(plan.durationMs);return returned;};
    return {ctx,install:()=>vm.runInContext(bootstrap,ctx)(ctx,host,prepare,vm.runInContext(loader,ctx),{},vm.runInContext(wait,ctx)),
        stop:code=>{stopped=code;},setReply:r=>{reply=r;},stats:()=>({calls,reads,last,returned})};
}
function effectNone(r,code){
    assert.equal(r.ok,false);assert.equal(r.code,code);assert.equal(r.retryable,false);assert.equal(r.effect,'none');
    assert.equal(Object.prototype.hasOwnProperty.call(r,'value'),false);
}
function plan(b,options,expected){
    const result=b.ctx.device.feedback.toast(options);
    assert.strictEqual(result,b.stats().returned);assert.deepEqual(result,queued(expected.durationMs));assert.deepEqual(b.stats().last,expected);
}
const defaults=text=>({text,style:'message',placement:'top',durationMs:2000,fontSize:0});
for(const platform of ['rootfull','trollstore']){
    const b=boot({platform});b.install();const d=b.ctx.device;
    assert(Object.isFrozen(d.feedback));assert.equal(typeof d.feedback.toast,'function');
    for(const key of ['alert','dialog','vibrate'])assert.equal(d.feedback[key],undefined);
    assert.equal(d.toast,undefined);
    plan(b,{text:'PTIOS Toast Test'},defaults('PTIOS Toast Test'));
    for(const style of ['message','success','warning','error'])for(const placement of ['top','bottom'])
        plan(b,{text:'Tiếng Việt Ａ 👩‍💻',style,placement,durationMs:250,fontSize:12},{text:'Tiếng Việt Ａ 👩‍💻',style,placement,durationMs:250,fontSize:12});
    plan(b,{text:'😀'.repeat(128),durationMs:5000,fontSize:32},{...defaults('😀'.repeat(128)),durationMs:5000,fontSize:32});
    for(const text of ['a'.repeat(128),'\u0800'.repeat(128),' ','\u00a0','\u2028','\udbff\udfff','a;;b','e\u0301'])
        plan(b,{text},defaults(text));
    const nullPrototype=Object.create(null);nullPrototype.text='ok';plan(b,nullPrototype,defaults('ok'));
    const inherited=Object.create({style:'error'});inherited.text='ok';plan(b,inherited,defaults('ok'));
    let getters=0,coerces=0;
    const hostile={toString(){coerces++;return 'bad';},valueOf(){coerces++;return 'bad';}};
    const hidden=Object.defineProperty({text:'ok'},'style',{value:'message',enumerable:false});
    const prior=b.stats().calls;
    const bad=[undefined,null,[],{},'',{text:undefined},{text:null},{text:1},{text:true},{text:new String('ok')},{text:hostile},
        {text:''},{text:'a'.repeat(129)},{text:'😀'.repeat(129)},{text:'\u0800'.repeat(129)},
        {text:'\ud800'},{text:'\udc00'},{text:'x\ud800x'},{text:'\ud800\ud800'},{text:'\udc00\ud800'},{text:'x\udfff'},
        {text:'ok',style:'hide'},{text:'ok',style:undefined},{text:'ok',style:hostile},
        {text:'ok',placement:'center'},{text:'ok',placement:null},{text:'ok',placement:undefined},{text:'ok',placement:hostile},
        {text:'ok',durationMs:249},{text:'ok',durationMs:5001},{text:'ok',durationMs:'250'},{text:'ok',durationMs:250.1},
        {text:'ok',durationMs:undefined},{text:'ok',durationMs:null},{text:'ok',durationMs:NaN},{text:'ok',durationMs:Infinity},{text:'ok',durationMs:hostile},
        {text:'ok',fontSize:1},{text:'ok',fontSize:11},{text:'ok',fontSize:33},{text:'ok',fontSize:'0'},{text:'ok',fontSize:12.5},
        {text:'ok',fontSize:undefined},{text:'ok',fontSize:null},{text:'ok',fontSize:NaN},{text:'ok',fontSize:hostile},
        {text:'ok',duration:2},{text:'ok',type:4},{text:'ok',allowScreenshot:true},{text:'ok',retry:true},
        {get text(){getters++;return 'ok';}},{text:'ok',get style(){getters++;return 'message';}},hidden,
        Object.defineProperty({},'text',{value:'hidden',enumerable:false}),{text:'ok',[Symbol('x')]:1},Object.create({text:'inherited'}),
        new Proxy({text:'ok'},{ownKeys(){throw Error('trap');}})];
    for(const value of bad)effectNone(d.feedback.toast(value),'invalid_argument');
    for(let c=0;c<=0x9f;c++)if(c<0x20||c>=0x7f)effectNone(d.feedback.toast({text:'a'+String.fromCharCode(c)+'b'}),'invalid_argument');
    effectNone(d.feedback.toast(),'invalid_argument');effectNone(d.feedback.toast({text:'ok'},true),'invalid_argument');
    assert.equal(getters,0);assert.equal(coerces,0);assert.equal(b.stats().calls,prior);
    const unknown={ok:false,code:'outcome_uncertain',error:'Unknown effect',retryable:false,effect:'maybe_queued'};
    b.setReply(unknown);assert.strictEqual(d.feedback.toast({text:'maybe'}),unknown);assert.equal(b.stats().calls,prior+1);
    const refused={ok:false,code:'permission_denied',error:'refused',retryable:false,effect:'none'};
    b.setReply(refused);assert.strictEqual(d.feedback.toast({text:'denied'}),refused);assert.equal(b.stats().calls,prior+2);
    b.stop('cancelled');effectNone(d.feedback.toast({text:'stop'}),'cancelled');assert.equal(b.stats().calls,prior+2);
}
for(const [options,code] of [[{execution:'helper',available:false},'unsupported'],[{available:false},'unsupported'],
    [{authorized:false},'permission_denied'],[{declared:[]},'permission_denied'],[{authorized:false,denial:'license_required'},'license_required']]){
    const b=boot(options);b.install();effectNone(b.ctx.device.feedback.toast({text:'forbidden'}),code);assert.equal(b.stats().calls,0);
}
const absent=boot({hasHost:false,available:false});absent.install();assert.equal(absent.ctx.device.feedback,undefined);
assert.equal(absent.ctx.device.runtime.require([cap]).code,'unsupported');
for(const options of [{available:false},{authorized:false},{execution:'helper',available:false}]){
    const b=boot({...options,required:[cap]});assert.throws(()=>b.install(),/unsupported|permission_denied/);
    assert.equal(b.stats().calls,0);assert.equal(b.stats().reads,0);
}
console.log('SDK v2 toast bounded Unicode/options, exact queued/uncertain forwarding, capability refusal and no retry PASS.');

