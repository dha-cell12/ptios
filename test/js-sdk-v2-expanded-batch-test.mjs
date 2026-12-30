import assert from 'node:assert/strict';
import vm from 'node:vm';
import {readSource} from '../scripts/lib/js-sdk-v2-contract.mjs';

const [args,bootstrap,loader,wait,nativeSource]=await Promise.all([
  'shared/jsruntime/TLinkJSArguments.js','shared/jsruntime/TLinkJSSDKBootstrap.js',
  'shared/jsruntime/TLinkJSModuleLoader.js','shared/jsruntime/TLinkJSWait.js',
  'shared/jsruntime/TLinkJSSDKBootstrap.mm'].map(readSource));
const caps=['app.canHandleURL','storage.list','storage.open','file.readAtBase64','file.close'];
const ok=value=>({ok:true,code:'ok',value});
const refused=code=>({ok:false,code,retryable:false});
const observation=positive=>ok({schema:'app_url_support_v2',source:'uiapplication_can_open_url',status:positive?'observed':'unknown',canHandle:positive?true:null,launchability:'unknown',effect:'none',deviceQualified:false});
const listing=(entries,totalCount)=>ok({schema:'storage_list_v2',entries,totalCount,truncated:entries.length<totalCount,atomic:false,deviceQualified:false});
const alpha={name:'alpha.txt',kind:'file',sizeBytes:'2'},beta={name:'beta.txt',kind:'file',sizeBytes:'2'};
const readAt=(offset,nextOffset,bytes,base64,eof)=>ok({schema:'file_read_at_base64_v2',offset,nextOffset,bytes,base64,eof});
const readOne=readAt('1','4',3,'YmNk',false),readLast=readAt('4','6',2,'ZWY=',true),readBeyond=readAt('7','7',0,'',true);
const token='private-fixture-file-token';
function fail(value,code){assert.equal(value.ok,false);assert.equal(value.code,code);assert.equal(value.retryable,false);assert(!Object.hasOwn(value,'value'));}
function boot({runtime='rootfull',execution='native',declared=caps,forceAuth=false}={}){
  const context=vm.createContext({});
  const prepare=vm.runInContext('(function(){var module={exports:{}};'+args+';return module.exports;})()',context);
  const supported=cap=>cap!=='app.canHandleURL'||(runtime==='rootfull'&&execution==='native');
  const features=Object.fromEntries(caps.map(cap=>[cap,{apiAvailable:true,backendAvailable:supported(cap),authorized:supported(cap)&&(forceAuth||declared.includes(cap)),authorizationCode:'permission_denied'}]));
  let positive=true,stopped=null,closed=false,cursor='0';const calls=[];
  const snapshot=arg=>JSON.parse(JSON.stringify(arg));
  const host={info:{manifest:{entry:'main.js',requiredCapabilities:[],optionalCapabilities:declared},runtime,execution},capabilities:{features},
    stopCode:()=>stopped,readModule:()=>{throw Error('Unexpected module read');},
    appCanHandleURL:input=>{calls.push(['url',snapshot(input)]);return observation(positive);},
    storageList:input=>{calls.push(['list',snapshot(input)]);return input.path===''?listing(input.limit===1?[alpha]:[alpha,beta],2):listing([beta],1);},
    storageOpen:(path,mode)=>{calls.push(['open',path,mode]);return ok({token});},
    storageFileCall:(owned,method,values)=>{assert.equal(owned,token);calls.push(['file',method,snapshot(values)]);if(closed)return refused('expired');
      if(method==='close'){closed=true;return ok({closed:true});}
      if(method==='seek'){cursor=String(values[1]);return ok({offset:cursor});}
      if(method==='tell')return ok({offset:cursor});
      assert.equal(method,'readAtBase64');
      if(values[0]===1&&values[1]===3)return readOne;
      if(values[0]===4&&values[1]===4)return readLast;
      if(values[0]===7&&values[1]===2)return readBeyond;
      return readAt(String(values[0]),String(values[0]),0,'',false);}};
  vm.runInContext(bootstrap,context)(context,host,prepare,vm.runInContext(loader,context),{},vm.runInContext(wait,context));
  return {device:context.device,calls,stop:v=>{stopped=v;},positive:v=>{positive=v;}};
}
let b=boot(),d=b.device;
for(const scheme of ['http:','https:','mailto:','tel:','sms:']){
  const reply=d.app.canHandleURL(scheme);assert.equal(reply.value.canHandle,true);assert.equal(reply.value.launchability,'unknown');
  assert.deepEqual(b.calls.at(-1),['url',{reference:scheme}]);
}
b.positive(false);const unknown=d.app.canHandleURL('https:');assert.equal(unknown.value.canHandle,null);assert.equal(unknown.value.status,'unknown');
let before=b.calls.length,coercions=0,getters=0;
const hostile={toString(){++coercions;return 'https:';},valueOf(){++coercions;return 1;}};
for(const invalid of [undefined,null,[],{},hostile,new String('https:'),'','https://example.test','http:foo','tel:123','https:\n','x'.repeat(33)+':','1abc:','é:','https:\0'])fail(d.app.canHandleURL(invalid),'invalid_argument');
for(const unavailable of ['HTTPS:','foo:','x+z:','ftp:','javascript:','file:'])fail(d.app.canHandleURL(unavailable),'unsupported');
fail(d.app.canHandleURL('https:',false),'invalid_argument');assert.equal(b.calls.length,before);assert.equal(coercions,0);
assert.equal(d.storage.list({path:'',limit:1}).value.truncated,true);assert.deepEqual(b.calls.at(-1),['list',{path:'',limit:1}]);
assert.equal(d.storage.list({path:'nested',limit:128}).value.entries[0],beta);
before=b.calls.length;
for(const invalid of [undefined,null,[],{}, {path:''},{limit:1},{path:'',limit:0},{path:'',limit:129},{path:'',limit:1.5},
    {path:'',limit:true},{path:'',limit:'1'},{path:'',limit:hostile},{path:'',limit:Infinity},{path:'',limit:NaN},
    {path:'',limit:1,extra:true},{path:'',limit:1,[Symbol('hidden')]:1},Object.create({path:'',limit:1}),
    {get path(){++getters;return '';},limit:1},{path:'',get limit(){++getters;return 1;}},
    new Proxy({path:'',limit:1},{ownKeys(){throw Error('trap');}}),...['/private','..','a/../b','a//b','a\\b','a\0'].map(path=>({path,limit:1}))])fail(d.storage.list(invalid),'invalid_argument');
fail(d.storage.list({path:'',limit:1},false),'invalid_argument');assert.equal(coercions,0);assert.equal(getters,0);assert.equal(b.calls.length,before);
const file=d.storage.open('data.txt','rb').value;assert(Object.isFrozen(file));assert.equal(file.token,undefined);assert(!JSON.stringify(file).includes(token));
assert.equal(file.seek('set',2).value.offset,'2');assert.equal(file.readAtBase64.call({token:'forged'},1,3),readOne);assert.equal(file.readAtBase64(4,4),readLast);assert.equal(file.readAtBase64(7,2),readBeyond);assert.equal(file.tell().value.offset,'2');
before=b.calls.length;
for(const invalid of [[-1,1],[1,-1],[1.25,1],[1,1.25],[NaN,1],[1,Infinity],[true,1],[1,false],['1',1],[1,'1'],[hostile,1],[1,hostile],[Number.MAX_SAFE_INTEGER,1],[2**53,0],[1,524289],[1],[1,2,3],[]])fail(file.readAtBase64(...invalid),'invalid_argument');
assert.equal(b.calls.length,before);assert.equal(coercions,0);assert.equal(file.readAtBase64(Number.MAX_SAFE_INTEGER,0).ok,true);assert.equal(file.close().ok,true);fail(file.readAtBase64(1,3),'expired');
b.stop('cancelled');before=b.calls.length;fail(d.app.canHandleURL('https:'),'cancelled');fail(d.storage.list({path:'',limit:1}),'cancelled');fail(file.readAtBase64(1,3),'cancelled');assert.equal(b.calls.length,before);
for(const profile of [{runtime:'rootfull',execution:'helper'},{runtime:'trollstore',execution:'native'}]){
  b=boot(profile);d=b.device;fail(d.app.canHandleURL('https:'),'unsupported');assert.equal(b.calls.length,0);assert.ok(d.storage.list({path:'',limit:1}).ok);
  assert.equal(d.storage.open('data.txt','rb').value.readAtBase64(1,3),readOne);
}
b=boot({declared:['storage.open'],forceAuth:true});d=b.device;
fail(d.app.canHandleURL('https:'),'permission_denied');fail(d.storage.list({path:'',limit:1}),'permission_denied');
const missing=d.storage.open('data.txt','rb').value;fail(missing.readAtBase64(1,3),'permission_denied');assert.deepEqual(b.calls,[['open','data.txt','rb']]);
assert.match(nativeSource,/host\[@"appCanHandleURL"\][\s\S]*?appURLDeclared[\s\S]*?URL::invoke/);
assert.match(nativeSource,/host\[@"storageList"\][\s\S]*?@"storage.list"[\s\S]*?Storage::invokeList/);
assert.match(nativeSource,/readAtBase64[\s\S]*?@"file.readAtBase64"/);

// Actual example bodies execute with controlled provider results in each lane.
for(const positive of [true,false]){
  const code=await readSource('Examples-JavaScript-v2/AppURLSupport.tl/main.js'),module={exports:null};let queries=0;
  vm.runInNewContext(code,{module,console:{log(){}},device:{runtime:{require:()=>ok(true)},app:{canHandleURL:scheme=>{assert.equal(scheme,'https:');++queries;return observation(positive);}}}});
  assert.equal(queries,1);assert.equal(module.exports.value.canHandle,positive?true:null);
}
{
  const code=await readSource('Examples-JavaScript-v2/AppURLSupport.tl/main.js'),module={exports:null};
  vm.runInNewContext(code,{module,console:{log(){}},device:{runtime:{require:()=>refused('unsupported')},app:{canHandleURL(){throw Error('unexpected probing');}}}});
  fail(module.exports,'unsupported');
}
for(const profile of [{},{execution:'helper'},{runtime:'trollstore'}])for(const name of ['StorageList','FileReadAt']){
  b=boot(profile);const module={exports:null};
  vm.runInNewContext(await readSource('Examples-JavaScript-v2/'+name+'.tl/main.js'),{device:b.device,module,console:{log(){}}});
  assert(module.exports);assert.deepEqual(b.calls,name==='StorageList'?[['list',{path:'',limit:1}],['list',{path:'',limit:128}]]:
    [['open','data.txt','rb'],['file','seek',['set',2]],['file','readAtBase64',[1,3]],['file','readAtBase64',[4,4]],['file','readAtBase64',[7,2]],['file','tell',[]],['file','close',[]]]);
}
console.log('SDK v2 AppURL/managed list/owned positional read JS: strict scheme and options, no fallback, independent manifest, owner token, cursor invariant, canonical examples across supported profiles PASS (controlled Node).');
