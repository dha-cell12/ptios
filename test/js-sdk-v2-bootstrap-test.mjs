import assert from 'node:assert/strict';
import vm from 'node:vm';
import {readSource, parseRegistry} from '../scripts/lib/js-sdk-v2-contract.mjs';

const [bootstrapSource, argumentSource, moduleSource, consoleHeader, waitSource] = await Promise.all([
  'shared/jsruntime/TLinkJSSDKBootstrap.js', 'shared/jsruntime/TLinkJSArguments.js',
  'shared/jsruntime/TLinkJSModuleLoader.js', 'shared/TLinkJSConsolePrelude.h', 'shared/jsruntime/TLinkJSWait.js',
].map(readSource));
const consoleBody = consoleHeader.slice(consoleHeader.indexOf('return @'), consoleHeader.lastIndexOf(';\n}'));
const consoleSource = [...consoleBody.matchAll(/@?"(?:\\.|[^"\\])*"/g)].map(m => JSON.parse(m[0].replace(/^@/, ''))).join('');
const available = ['runtime.info', 'runtime.capabilities', 'runtime.require', 'runtime.shouldStop', 'sleep', 'module.require', 'system.info', 'wait.until', 'storage.readText', 'storage.readJSON', 'storage.exists', 'storage.open', 'file.close', 'storage.writeText', 'storage.writeJSON'];
const touchOperations = parseRegistry(await readSource('shared/jsruntime/TLinkJSContract.def'))
  .filter(op => ['touch.tap','touch.swipe','touch.longPress','touch.gesture','touch.batch'].includes(op.name))
  .map(op => ({id:op.id,name:op.name.slice(6),capability:op.capability}));
const validManifest = {name: 'Fixture', runtime: 'javascriptcore', apiVersion: 2, entry: 'main.js',
  coordinateSpace: 'native-pixels', execution: 'auto', profile: 'core',
  requiredCapabilities: ['runtime.info', 'module.require'], optionalCapabilities: ['screen.capture']};
function create({platform = 'rootfull', execution = 'native', required, files, denied = [], manifest: selectedManifest, touch, app, battery, screen, capture, status, settings, geometry} = {}) {
  const context = vm.createContext({});
  const features = Object.fromEntries(available.map(name => [name, {apiAvailable: true, backendAvailable: true,
    authorized: !denied.includes(name), qualification: 'not_run', reason: 'shared_runtime_component'}]));
  for(const name of ['storage.writeText','storage.writeJSON'])features[name]={...features[name],mode:'createExclusive',overwrite:false,remove:false,requiresManifestDeclaration:true,requiresManagedStorageDirectory:true};
  features['storage.open']={...features['storage.open'],supportedModes:['r','rb'],writable:false,handleMethods:['readText','readBase64','readLine','seek','tell','close']};
  features['screen.capture'] = {apiAvailable: !!capture&&execution==='native', backendAvailable: !!capture&&execution==='native', authorized: !!capture&&capture.authorized!==false,
    qualification: 'not_run', reason: 'owned_native_frame', authorizationCode:'license_required'};
  features['frame.close'] = {...features['screen.capture'],authorized:true};
  for(const name of ['frame.pickColor','frame.pickColors','frame.findColor','frame.isColors','frame.findMultiColor'])features[name]={...features['screen.capture'],
    apiAvailable:!!capture?.pick&&execution==='native',backendAvailable:!!capture?.pick&&execution==='native',authorized:capture?.pickAuthorized!==false};
  features['wait.color']={...features['frame.findColor'],apiAvailable:true,
    authorized:capture?.authorized!==false&&capture?.pickAuthorized!==false};
  const manifest = {...(selectedManifest ?? validManifest), requiredCapabilities: required ?? selectedManifest?.requiredCapabilities ?? validManifest.requiredCapabilities};
  for(const name of ['storage.writeText','storage.writeJSON','screen.capture','frame.pickColor','frame.pickColors','frame.findColor','frame.isColors','frame.findMultiColor']){
    const declared=(manifest.requiredCapabilities.includes(name)||manifest.optionalCapabilities.includes(name))&&
      (!name.startsWith('frame.')||manifest.requiredCapabilities.includes('screen.capture')||manifest.optionalCapabilities.includes('screen.capture'));
    if(!declared)features[name]={...features[name],authorized:false,authorizationCode:'permission_denied',reason:'manifest_declaration_required'};
    features[name]={...features[name],maxFileBytes:524288,maxCreateAttemptsPerRun:32};
  }
  if(!['wait.color','screen.capture','frame.findColor'].every(name=>manifest.requiredCapabilities.includes(name)||manifest.optionalCapabilities.includes(name)))
    features['wait.color']={...features['wait.color'],authorized:false,authorizationCode:'permission_denied',reason:'manifest_declaration_required'};
  const calls = {reads: [], sleep: [], logs: [], touch: [], systemInfo: [], appRunning: [], appInfo: [], appState: [], waitAppProbe: [], appList: [], battery: [], screen: [], storage: [], file: [], create: [], capture: [], frameClose: [], framePick: [], frameScan: [], status: [], settings: [], geometry: []}, state = {stopCode: null, nowMs: 100};
  features['screen.geometry']={apiAvailable:true,backendAvailable:!!geometry&&execution==='native'&&geometry.available!==false,
    authorized:!!geometry&&geometry.authorized!==false,qualification:'not_run',reason:'partial_live_display_geometry',authorizationCode:'license_required',
    supportedQueries:['liveDisplay'],frameQueries:false,conversion:false,requiresCapture:false};
  features['settings.read']={apiAvailable:true,backendAvailable:!!settings&&execution==='native'&&settings.available!==false,
    authorized:!!settings&&settings.authorized!==false,qualification:'not_run',reason:'partial_read_only_settings_observer',authorizationCode:'license_required'};
  features['system.status']={apiAvailable:true,backendAvailable:!!status&&execution==='native'&&status.available!==false,
    authorized:!!status&&status.authorized!==false,qualification:'not_run',reason:'partial_s1_status_observer',authorizationCode:'license_required'};
  features['wait.app']={apiAvailable:true,backendAvailable:!!app&&execution==='native'&&app.available!==false,
    authorized:!!app&&app.stateAuthorized!==false&&app.authorized!==false,qualification:'not_run',reason:'bounded_running_observation_wait',authorizationCode:'license_required'};
  features['screen.size']={apiAvailable:true,backendAvailable:!!screen&&execution==='native'&&screen.available!==false,
    authorized:!!screen&&screen.authorized!==false,qualification:'not_run',reason:'native_display_size_observer',authorizationCode:'license_required'};
  features['system.battery']={apiAvailable:true,backendAvailable:!!battery&&execution==='native'&&battery.available!==false,
    authorized:!!battery&&battery.authorized!==false,qualification:'not_run',reason:'read_only_battery_observer',authorizationCode:'license_required'};
  const fileTokens=new Map(),frames=new Map();let lastFileToken=0,lastFrameToken=0;
  const host = {info: {apiVersion: 2, engine: 'JavaScriptCore', runtime: platform, execution, runId: 'fixture', manifest},
    capabilities: {contractVersion: 2, runtime: platform, execution, features},
    stopCode: () => state.stopCode,
    waitClock:()=>({ok:true,code:'ok',value:state.nowMs}),
    screenGeometry:args=>{calls.geometry.push(args);return {ok:true,code:'ok',value:{schema:'screen_geometry_v2',version:2,status:'partial',mode:'liveDisplay',
      uiPoints:{width:414,height:736},referencePoints:{width:414,height:736},nativeDisplayPixels:{width:1080,height:1920},scale:3,nativeScale:2.608695652,
      renderPixels:{width:1242,height:2208},renderPixelsSource:'UIScreen.bounds*UIScreen.scale',renderPixelsVerified:false,
      touchPixels:{width:1242,height:2208},touchPixelsSource:'numeric_touch_endpoint',touchMapping:'unverified',
      touchGeometryGeneration:7,geometryGeneration:3,
      origin:'top_left',coordinates:'continuous_edges',capturePixels:null,capturePoints:null,orientation:'unknown',uiMapping:'unsupported',
      verified:false,deviceQualified:false,rotationTracked:false,pixelsVerified:false,contextStable:false,atomic:false,cache:'none',consistency:'endpoint_samples_equal'}};},
    settingsRead:args=>{calls.settings.push(args);return {ok:true,code:'ok',value:{schema:'device_settings_v2',version:2,status:'partial',readOnly:true,deviceQualified:false,
      brightness:{status:'available',value:0.5,unit:'normalized_0_1',writeSupported:false},absoluteVolume:{status:'unsupported',value:null,writeSupported:false}}};},
    systemStatus:args=>{calls.status.push(args);return {ok:true,code:'ok',value:{schema:'system_status_v2',version:2,status:'partial',atomic:false,cache:'none',deviceQualified:false,
      memory:{physicalBytes:{status:'available',value:'18446744073709551615'}},services:[{name:'streamd',status:'unknown',verified:false}]}};},
    storageRead:(id,path)=>{calls.storage.push({id,path});
      const source=files?.['storage/'+path];
      if(id===85)return {ok:true,code:'ok',value:source!==undefined};
      if(source===undefined)return {ok:false,code:'not_found',error:'Missing fixture file',retryable:false};
      return {ok:true,code:'ok',value:id===82?JSON.parse(source):source};},
    storageCreate:(id,path,text)=>{
      if(calls.create.length>=32)return {ok:false,code:'output_limit',retryable:false};
      calls.create.push({id,path,text});
      const key='storage/'+path;
      if(state.createOutcome)return state.createOutcome;
      if(Object.hasOwn(files??{},key))return {ok:false,code:'context_changed',reason:'destination_exists',cleanupComplete:true,retryable:false};
      if(files)files[key]=text;
      return {ok:true,code:'ok',value:{bytesWritten:Buffer.byteLength(text),created:true,mode:'createExclusive',atomic:true,crashDurable:false}};
    },
    storageOpen:(path,mode)=>{
      calls.file.push({method:'open',path,mode});const source=files?.['storage/'+path];
      if(source===undefined)return {ok:false,code:'not_found',retryable:false};
      if(fileTokens.size>=32)return {ok:false,code:'busy',retryable:false};
      const token=++lastFileToken;fileTokens.set(token,{data:Buffer.from(source),offset:0});return {ok:true,code:'ok',value:{token}};
    },
    storageFileCall:(token,method,args)=>{
      calls.file.push({method,token,args});const file=fileTokens.get(token);
      if(method==='close'){fileTokens.delete(token);return {ok:true,code:'ok',value:{closed:true,alreadyClosed:!file}};}
      if(state.stopCode)return {ok:false,code:state.stopCode,retryable:false};
      if(!file)return {ok:false,code:'expired',retryable:false};
      if(method==='seek'){const n=(args[0]==='set'?0:args[0]==='cur'?file.offset:file.data.length)+args[1];if(n<0)return {ok:false,code:'backend_unavailable'};file.offset=n;}
      if(method==='seek'||method==='tell')return {ok:true,code:'ok',value:{offset:String(file.offset)}};
      const start=file.offset;let end=start+(args[0]??524288);
      if(method==='readLine'){const newline=file.data.indexOf(10,start);if(newline>=0)end=Math.min(end,newline);}
      const part=file.data.subarray(start,end);file.offset=start+part.length;
      if(method==='readLine'&&file.data[file.offset]===10)++file.offset;
      return {ok:true,code:'ok',value:{[method==='readBase64'?'base64':'text']:part.toString(method==='readBase64'?'base64':'utf8'),bytes:part.length,eof:file.offset>=file.data.length,truncated:false}};
    },
    screenCapture:input=>{calls.capture.push(input);if(frames.size>=3)return {ok:false,code:'busy',retryable:false};
      const token=++lastFrameToken;frames.set(token,state.nowMs+input.ttlMs);return {ok:true,code:'ok',value:{token,width:1080,height:1920,pixelFormat:platform==='rootfull'?'BGRA':'RGBA',coordinateSpace:'frame-pixels',ttlMs:input.ttlMs,deviceQualified:false}};},
    framePick:(token,op,points)=>{calls.framePick.push({token,op,points});if(!frames.has(token)||state.nowMs>=frames.get(token))return {ok:false,code:'expired'};
      if(points.some(p=>p.x<0||p.x>=1080||p.y<0||p.y>=1920))return {ok:false,code:'invalid_argument'};
      const colors=Array.from(points,({x,y})=>({x,y,red:(x+y)%256,green:y%256,blue:x%256}));return {ok:true,code:'ok',value:op===31?colors[0]:colors};},
    frameScan:(token,op,plan)=>{calls.frameScan.push({token,op,plan});if(!frames.has(token)||state.nowMs>=frames.get(token))return {ok:false,code:'expired'};
      const color=(x,y)=>({x,y,red:(x+y)%256,green:y%256,blue:x%256}),match=(pixel,want)=>Math.abs(pixel.red-want.red)<=plan.tolerance&&Math.abs(pixel.green-want.green)<=plan.tolerance&&Math.abs(pixel.blue-want.blue)<=plan.tolerance;
      if(op===33){const r=plan.region;if(r.x+r.width>1080||r.y+r.height>1920)return {ok:false,code:'invalid_argument'};
        for(let y=r.y;y<r.y+r.height;y+=plan.step)for(let x=r.x;x<r.x+r.width;x+=plan.step){const p=color(x,y);if(match(p,plan.color))return {ok:true,code:'ok',value:{matched:true,point:p}};}
        return {ok:true,code:'ok',value:{matched:false,point:null}};}
      if(op===35){const r=plan.region,lastX=r.x+Math.floor((r.width-1)/plan.step)*plan.step,lastY=r.y+Math.floor((r.height-1)/plan.step)*plan.step;
        if(r.x+r.width>1080||r.y+r.height>1920||plan.points.some(p=>r.x+p.dx<0||r.y+p.dy<0||lastX+p.dx>=1080||lastY+p.dy>=1920))return {ok:false,code:'invalid_argument'};
        for(let y=r.y;y<r.y+r.height;y+=plan.step)for(let x=r.x;x<r.x+r.width;x+=plan.step)
          if(plan.points.every(p=>match(color(x+p.dx,y+p.dy),p)))return {ok:true,code:'ok',value:{matched:true,point:{x,y,space:'frame-pixels'}}};
        return {ok:true,code:'ok',value:{matched:false,point:null}};}
      if(plan.points.some(p=>p.x<0||p.x>=1080||p.y<0||p.y>=1920))return {ok:false,code:'invalid_argument'};
      return {ok:true,code:'ok',value:plan.points.every(p=>match(color(p.x,p.y),p))};},
    frameClose:token=>{calls.frameClose.push(token);return {ok:true,code:'ok',value:{closed:true,alreadyClosed:!frames.delete(token)}};},
    screenSize:args=>{calls.screen.push(args);return {ok:true,code:'ok',value:{schema:'screen_size_v2',width:1080,height:1920,
      coordinateSpace:'native-pixels',reference:'native-display',orientation:'unknown',capturePixels:null,uiMapping:'unsupported',deviceQualified:false}};},
    systemBattery: args=>{calls.battery.push(args);return {ok:true,code:'ok',value:{schema:'battery_v2',status:'partial',
      monitoringEnabled:!!battery?.monitoring,levelPercent:battery?.monitoring?50:null,charging:battery?.monitoring?false:null,
      levelStatus:battery?.monitoring?'available':'unknown',chargingStatus:battery?.monitoring?'available':'unknown',deviceQualified:false}};},
    systemInfo: args => {calls.systemInfo.push(args);return state.systemInfoOutcome??{ok:true,code:'ok',value:{schema:'system_info_v2',
      source:'NSProcessInfo',atomic:false,startedMonoMs:1,completedMonoMs:2,osVersion:{major:26,minor:1,patch:0},
      cpu:{logicalCount:8,activeCount:6},physicalMemoryBytes:'18446744073709551615'}};},
    sleep: ms => {calls.sleep.push(ms);if(!state.sleepNoProgress)state.nowMs+=ms;return {ok: true, code: 'ok', value: {requestedMs: ms, elapsedMs: ms}};},
    readModule: path => {
      calls.reads.push(path);
      return Object.hasOwn(files ?? {}, path) ? {ok: true, id: path, source: files[path]} : {ok: false, code: 'not_found'};
    }};
  if(touch){
    for(const op of touchOperations)features[op.capability]={apiAvailable:true,backendAvailable:touch.available!==false,
      authorized:touch.authorized!==false,qualification:'not_run',reason:touch.available===false?'exclusive_input_owner_unavailable':'owned_touch_driver',
      authorizationCode:touch.authorizationCode||'permission_denied'};
    host.touchOperations=touchOperations;
    host.touch=(id,value)=>{calls.touch.push({id,value});return {ok:true,code:'ok',value:{physicalCompletionVerified:false}};};
  }
  if(app){
    features['app.running']={apiAvailable:true,backendAvailable:execution==='native'&&app.available!==false,
      authorized:app.authorized!==false,qualification:'not_run',reason:'dynamic_partial_app_observation',authorizationCode:'license_required'};
    host.appRunning=options=>{calls.appRunning.push(options);return {ok:true,code:'ok',value:{schema:'app_running_v2',
      status:'partial',complete:false,verified:false,deviceQualified:false,items:[]}};};
    features['app.info']={...features['app.running'],authorized:app.infoAuthorized!==false&&app.authorized!==false};
    host.appInfo=bundleId=>{calls.appInfo.push(bundleId);return {ok:true,code:'ok',value:{schema:'app_info_v2',bundleId,
      name:'Fixture',shortVersion:'1.2',bundleVersion:null,complete:false,verified:false,deviceQualified:false}};};
    features['app.state']={...features['app.running'],authorized:app.stateAuthorized!==false&&app.authorized!==false};
    host.appState=bundleId=>{calls.appState.push(bundleId);return {ok:true,code:'ok',value:{schema:'app_state_v2',bundleId,
      running:app.observed===false?null:true,pid:app.observed===false?null:12,state:app.observed===false?'unknown':'running_observed',
      status:'partial',complete:false,verified:false,deviceQualified:false}};};
    host.waitAppProbe=(bundleId,mode,deadline)=>{calls.waitAppProbe.push({bundleId,mode,deadline});
      assert.equal(mode,'running');assert(Number.isSafeInteger(deadline)&&deadline>=0);
      return {ok:true,code:'ok',value:app.observed!==false};};
    features['app.list']={...features['app.running'],authorized:app.listAuthorized!==false&&app.authorized!==false};
    host.appList=options=>{calls.appList.push(options);return {ok:true,code:'ok',value:{schema:'app_list_v2',items:[],
      status:'partial',complete:false,verified:false,deviceQualified:false,truncated:false}};};
  }
  const prepare = vm.runInContext(`(function(){var module={exports:{}};${argumentSource};return module.exports;})()`, context);
  const consoleFactory = vm.runInContext(`(function(_tlinkautoLog,_tlinkautoLogCanAccept){${consoleSource};return this.console;})`, context);
  const consoleObject = consoleFactory((level, message) => calls.logs.push({level, message}), () => true);
  const bootstrap = vm.runInContext(bootstrapSource, context);
  const moduleFactory = vm.runInContext(moduleSource, context);
  const waitFactory = vm.runInContext(waitSource, context);
  return {context, calls, state, install: () => bootstrap(vm.runInContext('this', context), host, prepare, moduleFactory, consoleObject, waitFactory)};
}
for (const [platform, execution] of [['rootfull', 'native'], ['rootfull', 'helper'], ['trollstore', 'native']]) {
  const fixture = create({platform, execution, files: {
    'main.js': "var config=require('./lib/config.json'); console.log('Unicode', config.message, {count:2}); module.exports=device.runtime.info().value;",
    'lib/config.json': '{"message":"Tiếng Việt 👩🏽‍💻"}',
  }});
  const loader = fixture.install();
  const info = loader.run();
  assert.equal(info.runtime, platform); assert.equal(info.execution, execution);
  assert.equal(fixture.calls.logs[0].message, 'Unicode Tiếng Việt 👩🏽‍💻 {"count":2}');
  const device = fixture.context.device;
  assert.equal(device.system.info().value.physicalMemoryBytes,'18446744073709551615');
  assert.equal(fixture.calls.systemInfo.length,1,'One local typed query per call, including helper identity');
  for(const args of [[undefined],[null],[{}],[1],['raw'],[true],[1,2]])
    assert.equal(device.system.info(...args).code,'invalid_argument');
  assert.equal(fixture.calls.systemInfo.length,1,'Unexpected arguments never reach the native reader');
  assert.equal(Object.isFrozen(device.system),true);
  assert.equal(device.system.battery().code,'unsupported','Battery API presence never grants an unavailable provider');
  assert.deepEqual(fixture.calls.battery,[]);
  assert.equal(device.screen.size().code,'unsupported');assert.deepEqual(fixture.calls.screen,[]);
  assert.equal(device.runtime.apiVersion, 2);
  for (const duration of [0, 1, 10, 20, 21, 100, 300, 1000]) assert.equal(device.sleep(duration).value.requestedMs, duration);
  const before = fixture.calls.sleep.length;
  for (const duration of [NaN, Infinity, -1, '20', true, null, undefined, 300001, 1.5])
    assert.equal(device.sleep(duration).code, 'invalid_argument');
  assert.equal(fixture.calls.sleep.length, before, 'Invalid timings never call native sleep');
  assert.equal(device.runtime.require(['screen.capture']).code, 'unsupported');
  assert.equal(device.screen.capture().code,'unsupported');assert.equal(fixture.calls.capture.length,0);
  for (const names of [['runtime.info', 'runtime.info'], [''], ['../raw'], [2], Array(129).fill('runtime.info')])
    assert.equal(device.runtime.require(names).code, 'invalid_argument');
  assert.equal(device.runtime.capabilities().value.features['screen.capture'].qualification, 'not_run');
  assert.equal(Object.isFrozen(info.manifest.requiredCapabilities), true);
  assert.equal(Object.isFrozen(device.runtime.capabilities().value.features), true);
  assert.throws(() => vm.runInContext("'use strict'; device.runtime.apiVersion=1", fixture.context));
  assert.throws(() => vm.runInContext("'use strict'; device={task:function(){}}", fixture.context));
  for (const name of ['manifest', 'sleep', 'include', 'TLinkauto', 'vpnconf', '__TLinkJSArguments',
    '_tlinkautoLog', '_tlinkautoLoadBundleText', 'host']) assert.equal(fixture.context[name], undefined, `No privileged/legacy global ${name}`);
  for (const name of ['task', 'runTask', 'tap', 'releaseAllFrames', 'releaseOwnedFrames']) assert.equal(device[name], undefined);
  fixture.state.stopCode = 'cancelled';
  assert.equal(device.runtime.shouldStop(), true);
  assert.equal(device.runtime.require(['runtime.info']).code, 'cancelled');
  assert.equal(device.system.info().code,'cancelled');
  assert.equal(fixture.calls.systemInfo.length,1,'Terminal callbacks never read process information');
}
const systemDenied=create({required:['system.info'],denied:['system.info'],files:{'main.js':'throw new Error("must not run")'}});
assert.throws(()=>systemDenied.install(),/permission_denied/);assert.deepEqual(systemDenied.calls.reads,[]);
assert.deepEqual(systemDenied.calls.systemInfo,[],'Required capability denial has no native query');
const optionalSystemDenied=create({denied:['system.info'],files:{'main.js':''}});optionalSystemDenied.install();
assert.equal(optionalSystemDenied.context.device.system.info().code,'permission_denied');
assert.deepEqual(optionalSystemDenied.calls.systemInfo,[]);
const timedOut=create({files:{'main.js':''}});timedOut.install();timedOut.state.stopCode='timeout';
assert.equal(timedOut.context.device.system.info().code,'timeout');assert.deepEqual(timedOut.calls.systemInfo,[]);
function assertQualified(fixture,name,platform,execution){
  const marks=fixture.calls.logs.filter(x=>x.message.includes('[SDK_V2_TEST_PASS]'));
  assert.deepEqual(marks,[{level:'log',message:'[SDK_V2_TEST_PASS] '+name+' api=2 runtime='+platform+' execution='+execution+' run=fixture'}]);
  if(execution==='helper')assert.ok(fixture.calls.logs.every(x=>!/[\r\n]/.test(x.message)),'All canonical helper log messages form one record');
}
function noQualification(fixture){assert.ok(!fixture.calls.logs.some(x=>x.message.includes('[SDK_V2_TEST_PASS]')));}
const systemExample='Examples-JavaScript-v2/SystemInfo.tl/';
const systemManifest=JSON.parse(await readSource(systemExample+'manifest.json'));
const systemFiles={'main.js':await readSource(systemExample+'main.js')};
for(const [platform,execution] of [['rootfull','native'],['rootfull','helper'],['trollstore','native']]){
  const f=create({platform,execution,manifest:systemManifest,files:systemFiles});
  assert.equal(f.install().run().schema,'system_info_v2');assert.equal(f.calls.systemInfo.length,1);assertQualified(f,'SystemInfo',platform,execution);
  assert.deepEqual(f.calls.touch,[]);assert.deepEqual(f.calls.sleep,[]);
}
const wrongSystem=create({execution:'helper',manifest:systemManifest,files:systemFiles});wrongSystem.state.systemInfoOutcome={ok:true,value:{schema:'system_info_v2'}};
assert.throws(()=>wrongSystem.install().run(),/System info contract mismatch/);noQualification(wrongSystem);
for(const platform of ['rootfull','trollstore']){
  const f=create({platform,files:{'main.js':''},app:{}});f.install();
  assert.equal(f.context.device.app.running().ok,true);assert.equal(f.calls.appRunning[0].limit,64);
  assert.equal(f.context.device.app.running({limit:1}).value.complete,false);assert.equal(f.calls.appRunning[1].limit,1);
  const before=f.calls.appRunning.length;let getters=0;
  for(const options of [null,[],1,'all',true,{unknown:1},{limit:0},{limit:65},{limit:1.5},{limit:'1'},{limit:true},
    {limit:NaN},{limit:Infinity},{get limit(){++getters;return 1;}}])
    assert.equal(f.context.device.app.running(options).code,'invalid_argument');
  assert.equal(f.context.device.app.running({},{}).code,'invalid_argument');
  assert.equal(getters,0);assert.equal(f.calls.appRunning.length,before,'Invalid options never query the native app backend');
  assert.equal(Object.isFrozen(f.context.device.app),true);
  for(const name of ['frontmost','open','canHandleURL'])assert.equal(f.context.device.app[name],undefined);
  f.state.stopCode='cancelled';assert.equal(f.context.device.app.running().code,'cancelled');assert.equal(f.calls.appRunning.length,before);
}
for(const app of [{available:false},{authorized:false}]){
  const f=create({required:['app.running'],files:{'main.js':'throw new Error("must not execute")'},app});
  assert.throws(()=>f.install(),app.available===false?/unsupported/:/license_required/);
  assert.deepEqual(f.calls.reads,[]);assert.deepEqual(f.calls.appRunning,[]);
}
const helperApp=create({execution:'helper',required:['app.running'],files:{'main.js':''},app:{}});
assert.throws(()=>helperApp.install(),/unsupported/);assert.deepEqual(helperApp.calls.reads,[]);assert.deepEqual(helperApp.calls.appRunning,[]);
const optionalHelperApp=create({execution:'helper',files:{'main.js':''},app:{}});optionalHelperApp.install();
assert.equal(optionalHelperApp.context.device.app.running().code,'unsupported');assert.deepEqual(optionalHelperApp.calls.appRunning,[]);
const appExample='Examples-JavaScript-v2/RunningApps.tl/';
const appManifest=JSON.parse(await readSource(appExample+'manifest.json'));
const appFiles={'main.js':await readSource(appExample+'main.js')};
for(const platform of ['rootfull','trollstore']){
  const f=create({platform,manifest:appManifest,files:appFiles,app:{}});
  assert.equal(f.install().run().complete,false);assert.equal(f.calls.appRunning.length,1);assert.deepEqual(f.calls.touch,[]);
}
for(const platform of ['rootfull','trollstore']){
  const f=create({platform,files:{'main.js':''},app:{}});f.install();
  const result=f.context.device.app.info('test.fixture');assert.equal(result.value.bundleId,'test.fixture');
  assert.equal(result.value.bundleVersion,null);assert.deepEqual(f.calls.appInfo,['test.fixture']);assert.deepEqual(f.calls.appRunning,[]);
  let coerced=0;
  for(const value of [undefined,null,true,1,{},[],{toString(){++coerced;return 'test.fixture';}},'',
    '../fixture','test..fixture','.fixture','fixture.','test/fixture','test;task','test\u0000fixture','test.é','x'.repeat(256)])
    assert.equal(f.context.device.app.info(value).code,'invalid_argument');
  assert.equal(f.context.device.app.info().code,'invalid_argument');
  assert.equal(f.context.device.app.info('test.fixture',{}).code,'invalid_argument');
  assert.equal(coerced,0);assert.equal(f.calls.appInfo.length,1);
  f.state.stopCode='timeout';assert.equal(f.context.device.app.info('test.fixture').code,'timeout');assert.equal(f.calls.appInfo.length,1);
}
const infoDenied=create({required:['app.info'],files:{'main.js':''},app:{infoAuthorized:false}});
assert.throws(()=>infoDenied.install(),/license_required/);assert.deepEqual(infoDenied.calls.reads,[]);assert.deepEqual(infoDenied.calls.appInfo,[]);
const helperInfo=create({execution:'helper',required:['app.info'],files:{'main.js':''},app:{}});
assert.throws(()=>helperInfo.install(),/unsupported/);assert.deepEqual(helperInfo.calls.reads,[]);assert.deepEqual(helperInfo.calls.appInfo,[]);
assert.equal(optionalHelperApp.context.device.app.info('test.fixture').code,'unsupported');assert.deepEqual(optionalHelperApp.calls.appInfo,[]);
const infoExample='Examples-JavaScript-v2/AppInfo.tl/';
const infoManifest=JSON.parse(await readSource(infoExample+'manifest.json'));
const infoFiles=Object.fromEntries(await Promise.all(['main.js','bundle.json'].map(async path=>[path,await readSource(infoExample+path)])));
for(const platform of ['rootfull','trollstore']){
  const f=create({platform,manifest:infoManifest,files:infoFiles,app:{}});
  assert.equal(f.install().run().bundleId,JSON.parse(infoFiles['bundle.json']).bundleId);
  assert.equal(f.calls.appInfo.length,1);assert.deepEqual(f.calls.appRunning,[]);assert.deepEqual(f.calls.touch,[]);
  assert.equal(f.context.device.appInfo,undefined);
}
for(const platform of ['rootfull','trollstore']){
  const f=create({platform,files:{'main.js':''},app:{}});f.install();
  const reply=f.context.device.app.state('test.fixture');assert.equal(reply.value.running,true);assert.equal(reply.value.pid,12);
  assert.deepEqual(f.calls.appState,['test.fixture']);assert.deepEqual(f.calls.appInfo,[]);assert.deepEqual(f.calls.appRunning,[]);
  let coerced=0;
  for(const value of [undefined,null,1,true,{},[],{toString(){++coerced;return 'test.fixture';}},'',
    '../fixture','test..fixture','test\u0000fixture','test.é','x'.repeat(256)])
    assert.equal(f.context.device.app.state(value).code,'invalid_argument');
  assert.equal(f.context.device.app.state().code,'invalid_argument');
  assert.equal(f.context.device.app.state('test.fixture',{}).code,'invalid_argument');
  assert.equal(coerced,0);assert.equal(f.calls.appState.length,1);
  f.state.stopCode='cancelled';assert.equal(f.context.device.app.state('test.fixture').code,'cancelled');assert.equal(f.calls.appState.length,1);
  assert.equal(f.context.device.appState,undefined);
  const unknown=create({platform,files:{'main.js':''},app:{observed:false}});unknown.install();
  const value=unknown.context.device.app.state('test.fixture').value;
  assert.equal(value.running,null);assert.equal(value.pid,null);assert.equal(value.state,'unknown');assert.equal(value.complete,false);
}
const stateDenied=create({required:['app.state'],files:{'main.js':''},app:{stateAuthorized:false}});
assert.throws(()=>stateDenied.install(),/license_required/);assert.deepEqual(stateDenied.calls.reads,[]);assert.deepEqual(stateDenied.calls.appState,[]);
const helperState=create({execution:'helper',required:['app.state'],files:{'main.js':''},app:{}});
assert.throws(()=>helperState.install(),/unsupported/);assert.deepEqual(helperState.calls.reads,[]);assert.deepEqual(helperState.calls.appState,[]);
assert.equal(optionalHelperApp.context.device.app.state('test.fixture').code,'unsupported');assert.deepEqual(optionalHelperApp.calls.appState,[]);
const stateExample='Examples-JavaScript-v2/AppState.tl/';
const stateManifest=JSON.parse(await readSource(stateExample+'manifest.json'));
const stateFiles=Object.fromEntries(await Promise.all(['main.js','bundle.json'].map(async path=>[path,await readSource(stateExample+path)])));
for(const platform of ['rootfull','trollstore'])for(const observed of [true,false]){
  const f=create({platform,manifest:stateManifest,files:stateFiles,app:{observed}});
  assert.equal(f.install().run().running,observed?true:null);assert.equal(f.calls.appState.length,1);
  assert.deepEqual(f.calls.appInfo,[]);assert.deepEqual(f.calls.appRunning,[]);assert.deepEqual(f.calls.touch,[]);
  if(!observed)assert.match(f.calls.logs[0].message,/unknown/);
}
for(const platform of ['rootfull','trollstore']){
  const f=create({platform,files:{'main.js':''},app:{}});f.install();
  assert.equal(f.context.device.app.list().value.complete,false);assert.equal(f.calls.appList[0].limit,64);
  assert.equal(f.context.device.app.list({limit:1}).ok,true);assert.equal(f.calls.appList[1].limit,1);
  const before=f.calls.appList.length;let getters=0;
  for(const options of [null,[],true,1,'all',{raw:53},{limit:0},{limit:65},{limit:'1'},{limit:true},{limit:1.5},
    {limit:NaN},{limit:Infinity},{get limit(){++getters;return 1;}}])assert.equal(f.context.device.app.list(options).code,'invalid_argument');
  assert.equal(f.context.device.app.list({},{}).code,'invalid_argument');
  assert.equal(getters,0);assert.equal(f.calls.appList.length,before);assert.deepEqual(f.calls.appRunning,[]);
  assert.deepEqual(f.calls.appInfo,[]);assert.deepEqual(f.calls.appState,[]);assert.equal(f.context.device.listBundles,undefined);
  f.state.stopCode='cancelled';assert.equal(f.context.device.app.list().code,'cancelled');assert.equal(f.calls.appList.length,before);
}
for(const app of [{listAuthorized:false},{available:false}]){
  const f=create({required:['app.list'],files:{'main.js':''},app});
  assert.throws(()=>f.install(),app.available===false?/unsupported/:/license_required/);
  assert.deepEqual(f.calls.reads,[]);assert.deepEqual(f.calls.appList,[]);
}
const helperList=create({execution:'helper',required:['app.list'],files:{'main.js':''},app:{}});
assert.throws(()=>helperList.install(),/unsupported/);assert.deepEqual(helperList.calls.reads,[]);assert.deepEqual(helperList.calls.appList,[]);
assert.equal(optionalHelperApp.context.device.app.list().code,'unsupported');assert.deepEqual(optionalHelperApp.calls.appList,[]);
const listExample='Examples-JavaScript-v2/AppList.tl/';
const listManifest=JSON.parse(await readSource(listExample+'manifest.json'));
const listFiles={'main.js':await readSource(listExample+'main.js')};
for(const platform of ['rootfull','trollstore']){
  const f=create({platform,manifest:listManifest,files:listFiles,app:{}});
  assert.equal(f.install().run().complete,false);assert.equal(f.calls.appList.length,1);assert.equal(f.calls.appList[0].limit,16);
  assert.deepEqual(f.calls.appRunning,[]);assert.deepEqual(f.calls.appState,[]);assert.deepEqual(f.calls.appInfo,[]);assert.deepEqual(f.calls.touch,[]);
}
for(const platform of ['rootfull','trollstore'])for(const monitoring of [false,true]){
  const f=create({platform,files:{'main.js':''},battery:{monitoring}});f.install();
  const reply=f.context.device.system.battery();assert.equal(reply.ok,true);assert.equal(reply.value.levelPercent,monitoring?50:null);
  assert.equal(reply.value.charging,monitoring?false:null);assert.equal(f.calls.battery.length,1);
  for(const args of [[undefined],[null],[{}],[1],[true],['all'],[1,2]])assert.equal(f.context.device.system.battery(...args).code,'invalid_argument');
  assert.equal(f.calls.battery.length,1);assert.equal(f.context.device.battery,undefined);
  f.state.stopCode='cancelled';assert.equal(f.context.device.system.battery().code,'cancelled');assert.equal(f.calls.battery.length,1);
}
for(const battery of [{available:false},{authorized:false}]){
  const f=create({required:['system.battery'],files:{'main.js':''},battery});
  assert.throws(()=>f.install(),battery.available===false?/unsupported/:/license_required/);
  assert.deepEqual(f.calls.reads,[]);assert.deepEqual(f.calls.battery,[]);
}
const helperBattery=create({execution:'helper',required:['system.battery'],files:{'main.js':''},battery:{}});
assert.throws(()=>helperBattery.install(),/unsupported/);assert.deepEqual(helperBattery.calls.reads,[]);assert.deepEqual(helperBattery.calls.battery,[]);
for(const platform of ['rootfull','trollstore']){
  const f=create({platform,files:{'main.js':''},screen:{}});f.install();
  const reply=f.context.device.screen.size();assert.equal(reply.ok,true);assert.equal(reply.value.width,1080);
  assert.equal(reply.value.reference,'native-display');assert.equal(reply.value.orientation,'unknown');assert.equal(reply.value.capturePixels,null);
  assert.equal(f.calls.screen.length,1);assert.equal(Object.isFrozen(f.context.device.screen),true);
  assert.equal(f.context.device.getScreenSize,undefined);
  for(const args of [[undefined],[null],[{}],[1],[true],['native'],[1,2]])assert.equal(f.context.device.screen.size(...args).code,'invalid_argument');
  assert.equal(f.calls.screen.length,1);f.state.stopCode='cancelled';
  assert.equal(f.context.device.screen.size().code,'cancelled');assert.equal(f.calls.screen.length,1);
}
for(const screen of [{available:false},{authorized:false}]){
  const f=create({required:['screen.size'],files:{'main.js':''},screen});
  assert.throws(()=>f.install(),screen.available===false?/unsupported/:/license_required/);
  assert.deepEqual(f.calls.reads,[]);assert.deepEqual(f.calls.screen,[]);
}
const screenExample='Examples-JavaScript-v2/ScreenSize.tl/';
const screenManifest=JSON.parse(await readSource(screenExample+'manifest.json'));
const screenFiles={'main.js':await readSource(screenExample+'main.js')};
for(const platform of ['rootfull','trollstore']){
  const f=create({platform,files:screenFiles,manifest:screenManifest,screen:{}});
  assert.equal(f.install().run().width,1080);assert.equal(f.calls.screen.length,1);
  for(const key of ['touch','appRunning','appInfo','appState','appList','battery'])assert.deepEqual(f.calls[key],[]);
}
const helperScreen=create({execution:'helper',required:['screen.size'],files:screenFiles,screen:{}});
assert.throws(()=>helperScreen.install(),/unsupported/);assert.deepEqual(helperScreen.calls.reads,[]);assert.deepEqual(helperScreen.calls.screen,[]);
const batteryExample='Examples-JavaScript-v2/Battery.tl/';
const batteryManifest=JSON.parse(await readSource(batteryExample+'manifest.json'));
const batteryFiles={'main.js':await readSource(batteryExample+'main.js')};
for(const platform of ['rootfull','trollstore'])for(const monitoring of [false,true]){
  const f=create({platform,files:batteryFiles,manifest:batteryManifest,battery:{monitoring}});
  assert.equal(f.install().run().levelPercent,monitoring?50:null);assert.equal(f.calls.battery.length,1);
  for(const key of ['touch','appRunning','appInfo','appState','appList'])assert.deepEqual(f.calls[key],[]);
  if(!monitoring)assert.match(f.calls.logs[1].message,/unknown/);
}
for (const capability of ['screen.capture', 'unknown.feature', 'runtime.stop.hard']) {
  const fixture = create({required: [capability], files: {'main.js': "throw new Error('must not execute');"}});
  assert.throws(() => fixture.install(), /unsupported/);
  assert.deepEqual(fixture.calls.reads, [], 'Required capability failure occurs before all user-module I/O/evaluation');
  assert.deepEqual(fixture.calls.sleep, []);
}
const denied = create({required: ['runtime.info'], denied: ['runtime.info']});
assert.throws(() => denied.install(), /permission_denied/);
assert.deepEqual(denied.calls.reads, []);
const files = {'main.js': "var counter=require('./counter'); module.exports=counter.count;",
  'counter.js': 'module.exports={count:1};'};
assert.equal(create({files}).install().run(), 1);
assert.equal(create({files}).install().run(), 1, 'Fresh bootstrap/cache per run');
const exampleBase = 'Examples-JavaScript-v2/Runtime.tl/';
const exampleManifest = JSON.parse(await readSource(exampleBase + 'manifest.json'));
const exampleFiles = Object.fromEntries(await Promise.all(['main.js', 'lib/workflow.js', 'lib/unicode.json'].map(async path =>
  [path, await readSource(exampleBase + path)])));
for (const [platform, execution] of [['rootfull', 'native'], ['rootfull', 'helper'], ['trollstore', 'native']]) {
  const fixture = create({platform, execution, files: exampleFiles, manifest: exampleManifest});
  fixture.install().run();
  assert.deepEqual(fixture.calls.sleep, [20], 'The same on-disk example requests milliseconds in every identity');
  assertQualified(fixture,'Runtime',platform,execution);
  assert.match(fixture.calls.logs[0].message, /Tiếng Việt/);
}
const wrongRuntime=create({execution:'helper',manifest:exampleManifest,files:{...exampleFiles,'lib/unicode.json':'{"message":"wrong"}'}});
assert.throws(()=>wrongRuntime.install().run(),/Runtime module fixture mismatch/);noQualification(wrongRuntime);
const templateHeader = await readSource('shared/jsruntime/TLinkJSBundleTemplate.h');
const templateBody = templateHeader.slice(templateHeader.indexOf('return @"if('));
const templateSource = [...templateBody.matchAll(/@?"(?:\\.|[^"\\])*"/g)].map(m => JSON.parse(m[0].replace(/^@/, ''))).join('');
const generated = create({files: {'main.js': templateSource}});
generated.install().run();
assert.deepEqual(generated.calls.sleep, [20], 'The actual shared UI template runs against SDK v2');
for (const path of ['TLinkauto/TLinkauto/ScriptManagement/AdderPopOverViewController.m', 'stream-app/app/ScriptsViewController.mm']) {
  const source = await readSource(path);
  for (const symbol of ['TLinkJSSDKTemplateEntry', 'TLinkJSSDKTemplateManifest', 'TLinkJSSDKTemplateSource'])
    assert.ok(source.includes(symbol), `${path} uses the same bundle generator`);
}
const currentTrollUI=await readSource('stream-app/app/ScriptsViewController.mm');
assert.doesNotMatch(currentTrollUI,/legacyCompatibility|writeCompatibilityScriptAtPath|CompatibilityExamples/,
  'Retired v1 example producer must not be relabeled or accessible from the current UI');
for(const [platform,execution] of [['rootfull','native'],['rootfull','helper'],['trollstore','native']]){
  const f=create({platform,execution,files:{'main.js':''},touch:{}});f.install();
  for(const durationMs of [1,10,20,21,100,300,1000]){
    assert.equal(f.context.device.touch.longPress({x:12,y:34,space:"touch-pixels",durationMs}).ok,true);
    assert.equal(f.calls.touch.at(-1).value.durationMs,durationMs);
  }
  assert.equal(f.context.device.touch.tap({x:12.125,y:34,space:'touch-pixels'}).code,'invalid_argument');
  assert.equal(f.context.device.touch.tap({x:0.125,y:0.75,space:'normalized'}).ok,true);
  assert.equal(f.calls.touch.at(-1).value.x,0.125,'JS preparation retains normalized precision until native conversion');
  assert.equal(f.calls.touch.at(-1).value.space,'normalized');
  for(const space of ['native-pixels','render-pixels','frame-pixels','ui-points']){
    const before=f.calls.touch.length;
    assert.equal(f.context.device.touch.tap({x:12,y:34,space}).ok,true);
    assert.equal(f.calls.touch.at(-1).value.space,space,'JS preserves provenance; native provider alone decides transform support');
    assert.equal(f.calls.touch.length,before+1);
  }
  const invalidBefore=f.calls.touch.length;
  for(const p of [{x:1,y:2},{x:1,y:2,space:'bad'},{x:1,y:0,space:'normalized'},
    {x:0,y:1,space:'normalized'},{x:-0.1,y:0,space:'normalized'},{x:1.5,y:2,space:'native-pixels'}])
    assert.equal(f.context.device.touch.tap(p).code,'invalid_argument');
  assert.equal(f.calls.touch.length,invalidBefore);
  const before=f.calls.touch.length;
  const batch=[{type:'tap',x:1,y:2,space:'touch-pixels'},
    {type:'swipe',from:{x:1,y:2,space:'touch-pixels'},to:{x:0.75,y:0.8,space:'normalized'},durationMs:20},
    {type:'gesture',points:[{x:1,y:2,space:'touch-pixels'},{x:3,y:4,space:'touch-pixels'}],durationMs:21,finger:3}];
  assert.equal(f.context.device.touch.batch(batch).ok,true);
  assert.equal(f.calls.touch.length,before+1,'One typed backend call per batch, never per frame/command');
  assert.equal(f.calls.touch.at(-1).id,touchOperations.find(op=>op.name==='batch').id);
  const dispatched=f.calls.touch.length;
  assert.equal(f.context.device.touch.batch([...batch,{type:'tap',x:NaN,y:0,space:'touch-pixels'}]).code,'invalid_argument');
  assert.equal(f.context.device.touch.batch(['621;;2']).code,'invalid_argument');
  assert.equal(f.context.device.touch.swipe({from:{x:1,y:2,space:'touch-pixels'},to:{x:3,y:4,space:'touch-pixels'},duration:0.3}).code,'invalid_argument');
  const huge={type:'gesture',points:Array(512).fill({x:1,y:2,space:'touch-pixels'}),durationMs:1};
  assert.equal(f.context.device.touch.batch(Array(17).fill(huge)).code,'output_limit');
  assert.equal(f.calls.touch.length,dispatched,'All invalid/oversized input rejected before backend dispatch');
  assert.throws(()=>vm.runInContext("'use strict';device.touch.tap=function(){}",f.context));
  assert.equal(f.context.task,undefined);assert.equal(f.context.device.touch.zoom,undefined);
}
const closedTouch=create({files:{'main.js':''},touch:{available:false,authorized:false}});closedTouch.install();
assert.equal(closedTouch.context.device.touch.tap({x:1,y:2,space:'touch-pixels'}).code,'unsupported');
assert.deepEqual(closedTouch.calls.touch,[]);
const requiredTouch=create({required:['touch.tap'],files:{'main.js':"throw new Error('must not execute');"},touch:{available:false}});
assert.throws(()=>requiredTouch.install(),/unsupported/);assert.deepEqual(requiredTouch.calls.reads,[]);
const revokedTouch=create({files:{'main.js':''},touch:{authorized:false,authorizationCode:'license_required'}});revokedTouch.install();
assert.equal(revokedTouch.context.device.touch.tap({x:1,y:2,space:'touch-pixels'}).code,'license_required');assert.deepEqual(revokedTouch.calls.touch,[]);
const touchExampleBase='Examples-JavaScript-v2/Touch.tl/';
const touchManifest=JSON.parse(await readSource(touchExampleBase+'manifest.json'));
const touchFiles=Object.fromEntries(await Promise.all(['main.js','scenario.json'].map(async path=>[path,await readSource(touchExampleBase+path)])));
for(const platform of ['rootfull','trollstore']){
  const preview=create({platform,execution:'native',files:touchFiles,manifest:touchManifest,touch:{}});
  assert.equal(preview.install().run().preview,true);assert.deepEqual(preview.calls.touch,[]);
  const scenario=JSON.parse(touchFiles['scenario.json']);scenario.enabled=true;
  const enabled=create({platform,execution:'native',files:{...touchFiles,'scenario.json':JSON.stringify(scenario)},manifest:touchManifest,touch:{}});
  assert.equal(enabled.install().run().ok,true);assert.equal(enabled.calls.touch.length,1);
  assert.equal(enabled.calls.touch[0].value.length,3,'The on-disk example uses one batch host call');
  scenario.commands.at(-1).durationMs=0;
  const invalid=create({platform,execution:'native',files:{...touchFiles,'scenario.json':JSON.stringify(scenario)},manifest:touchManifest,touch:{}});
  assert.throws(()=>invalid.install().run(),/invalid_argument/);assert.deepEqual(invalid.calls.touch,[]);
}
const helperTouchExample=create({platform:'rootfull',execution:'helper',files:touchFiles,manifest:touchManifest,touch:{available:false}});
assert.throws(()=>helperTouchExample.install(),/unsupported/);assert.deepEqual(helperTouchExample.calls.reads,[]);
const waitExample='Examples-JavaScript-v2/Wait.tl/';
const waitManifest=JSON.parse(await readSource(waitExample+'manifest.json'));
const waitFiles={'main.js':await readSource(waitExample+'main.js')};
for(const [platform,execution] of [['rootfull','native'],['rootfull','helper'],['trollstore','native']]){
  const f=create({platform,execution,files:waitFiles,manifest:waitManifest});
  assert.equal(f.install().run().attempts,3);assert.deepEqual(f.calls.sleep,[1,1]);assertQualified(f,'Wait',platform,execution);
  assert.equal(Object.isFrozen(f.context.device.wait),true);assert.equal(f.context.waitUntil,undefined);
  for(const key of ['touch','appRunning','appInfo','appState','appList','battery','screen'])assert.deepEqual(f.calls[key],[]);
  f.state.stopCode='cancelled';let probes=0;
  assert.equal(f.context.device.wait.until(()=>{probes++;return true;}).code,'cancelled');assert.equal(probes,0);
}
const wrongWait=create({execution:'helper',manifest:waitManifest,files:waitFiles});wrongWait.state.sleepNoProgress=true;
assert.throws(()=>wrongWait.install().run(),/backend_unavailable/);noQualification(wrongWait);
const waitDenied=create({required:['wait.until'],denied:['wait.until'],files:waitFiles});
assert.throws(()=>waitDenied.install(),/permission_denied/);assert.deepEqual(waitDenied.calls.reads,[]);assert.deepEqual(waitDenied.calls.sleep,[]);
const waitAppExample='Examples-JavaScript-v2/WaitApp.tl/';
const waitAppManifest=JSON.parse(await readSource(waitAppExample+'manifest.json'));
const waitAppFiles={'main.js':await readSource(waitAppExample+'main.js')};
for(const platform of ['rootfull','trollstore'])for(const observed of [true,false]){
  const f=create({platform,files:waitAppFiles,manifest:waitAppManifest,app:{observed}});
  assert.equal(f.install().run().code,observed?'ok':'timeout');assert.deepEqual(f.calls.appState,[]);
  assert.deepEqual(f.calls.waitAppProbe,[{bundleId:'com.apple.Preferences',mode:'running',deadline:0}]);
  assert.deepEqual(f.calls.sleep,[]);assert.deepEqual(f.calls.touch,[]);
}
for(const app of [{available:false},{stateAuthorized:false}]){
  const f=create({required:['wait.app'],files:waitAppFiles,app});
  assert.throws(()=>f.install(),app.available===false?/unsupported/:/license_required/);
  assert.deepEqual(f.calls.reads,[]);assert.deepEqual(f.calls.appState,[]);assert.deepEqual(f.calls.waitAppProbe,[]);
}
const helperWaitApp=create({execution:'helper',required:['wait.app'],files:waitAppFiles,app:{}});
assert.throws(()=>helperWaitApp.install(),/unsupported/);assert.deepEqual(helperWaitApp.calls.reads,[]);assert.deepEqual(helperWaitApp.calls.appState,[]);assert.deepEqual(helperWaitApp.calls.waitAppProbe,[]);
for(const [platform,execution] of [['rootfull','native'],['rootfull','helper'],['trollstore','native']]){
  const f=create({platform,execution,files:{'main.js':'','storage/message.txt':'Tiếng Việt','storage/scalar.json':'null'}});f.install();
  assert.equal(f.context.device.storage.readText('message.txt').value,'Tiếng Việt');
  assert.equal(f.context.device.storage.readJSON('scalar.json').value,null);
  assert.equal(f.context.device.storage.exists('absent').value,false);
  assert.equal(f.context.device.storage.readText('absent').code,'not_found');
  assert.deepEqual(f.calls.storage.map(call=>call.id),[80,82,85,80]);
  for(const name of ['readText','readJSON','exists']){
    for(const args of [[],[null],['../manifest.json'],['x\\y'],['x',{}]])assert.equal(f.context.device.storage[name](...args).code,'invalid_argument');
  }
  assert.equal(f.calls.storage.length,4);assert.equal(Object.isFrozen(f.context.device.storage),true);
  assert.equal(f.context.device.storage.remove,undefined);
  assert.equal(f.context.device.readText,undefined);f.state.stopCode='cancelled';
  assert.equal(f.context.device.storage.readText('message.txt').code,'cancelled');assert.equal(f.calls.storage.length,4);
}
const storageDenied=create({required:['storage.readText'],denied:['storage.readText'],files:{'main.js':'throw new Error("must not run")'}});
assert.throws(()=>storageDenied.install(),/permission_denied/);assert.deepEqual(storageDenied.calls.reads,[]);assert.deepEqual(storageDenied.calls.storage,[]);
const storageExample='Examples-JavaScript-v2/StorageRead.tl/';
const storageManifest=JSON.parse(await readSource(storageExample+'manifest.json'));
const storageFiles=Object.fromEntries(await Promise.all(['main.js','storage/message.txt','storage/config.json'].map(async path=>[path,await readSource(storageExample+path)])));
for(const [platform,execution] of [['rootfull','native'],['rootfull','helper'],['trollstore','native']]){
  const f=create({platform,execution,manifest:storageManifest,files:storageFiles});
  assert.equal(f.install().run().message,storageFiles['storage/message.txt']);assert.equal(f.calls.storage.length,3);assertQualified(f,'StorageRead',platform,execution);
  for(const key of ['touch','appRunning','appInfo','appState','appList','battery','screen','sleep'])assert.deepEqual(f.calls[key],[]);
}
const wrongStorage=create({execution:'helper',manifest:storageManifest,files:{...storageFiles,'storage/message.txt':'wrong'}});
assert.throws(()=>wrongStorage.install().run(),/Storage read fixture mismatch/);noQualification(wrongStorage);
console.log('SDK v2 bootstrap behavior PASS across three simulated host identities; actual runner/device qualification not claimed.');

// Owned read-only FileHandle: no native token or legacy mutable/path surface.
for(const [platform,execution] of [['rootfull','native'],['rootfull','helper'],['trollstore','native']]){
 const f=create({platform,execution,files:{'main.js':'','storage/data':'one\ntwo\n'}});f.install();
 const open=f.context.device.storage.open;const caps=f.context.device.runtime.capabilities().value.features['storage.open'];
 assert.equal(caps.writable,false);assert.equal(caps.supportedModes.join(','),'r,rb');
 assert.equal(open('../main.js').code,'invalid_argument');assert.equal(open('data','w+').code,'unsupported');
 assert.equal(open('data','r',1).code,'invalid_argument');assert.equal(open('data',{}).code,'invalid_argument');assert.equal(f.calls.file.length,0);
 const handle=open('data').value;assert(Object.isFrozen(handle));assert.equal(handle.mode,'r');
 for(const name of ['id','token','path','write','writeText','writeBase64','flush'])assert.equal(handle[name],undefined);
 assert.equal(handle.readText(3).value.text,'one');assert.equal(handle.tell().value.offset,'3');
 assert.equal(handle.seek('set',0).value.offset,'0');assert.equal(handle.readLine().value.text,'one');
 const before=f.calls.file.length;
 for(const count of [null,NaN,-1,1.5,524289,'3',{},true])assert.equal(handle.readText(count).code,'invalid_argument');
 for(const args of [[],['set'],['set',NaN],['bad',1],['end',1.5],['set',9007199254740992]])assert.equal(handle.seek(...args).code,'invalid_argument');
 assert.equal(f.calls.file.length,before);
 assert(handle.close().ok);assert(handle.close().value.alreadyClosed);assert.equal(handle.tell().code,'expired');
 const live=open('data','rb').value;
 const others=[];for(let i=0;i<31;i++)others.push(open('data').value);
 assert.equal(open('data').code,'busy');assert(others[0].close().ok);assert(open('data').ok);
 f.state.stopCode='cancelled';assert.equal(live.readText(1).code,'cancelled');assert(live.close().ok);
}
const fileDenied=create({required:['storage.open'],denied:['storage.open'],files:{'main.js':'throw new Error("must not run")'}});
assert.throws(()=>fileDenied.install(),/permission_denied/);assert.deepEqual(fileDenied.calls.file,[]);
const handleExample='Examples-JavaScript-v2/StorageHandle.tl/';
const handleManifest=JSON.parse(await readSource(handleExample+'manifest.json'));
const handleFiles=Object.fromEntries(await Promise.all(['main.js','storage/data.txt'].map(async name=>[name,await readSource(handleExample+name)])));
for(const [platform,execution] of [['rootfull','native'],['rootfull','helper'],['trollstore','native']]){
 const f=create({platform,execution,manifest:handleManifest,files:handleFiles});
 const result=f.install().run();assert.equal(result.first,'one');assert.equal(result.base64,'b25l');assertQualified(f,'StorageHandle',platform,execution);
 assert.deepEqual(f.calls.file.map(call=>call.method),['open','readLine','seek','readBase64','close']);
}

const wrongHandle=create({execution:'helper',manifest:handleManifest,files:{...handleFiles,'storage/data.txt':'wrong\n'}});
assert.throws(()=>wrongHandle.install().run(),/File line fixture mismatch/);noQualification(wrongHandle);
assert.deepEqual(wrongHandle.calls.file.map(x=>x.method),['open','readLine','close']);
const [fileBindingSource,fileBootstrapSource,fileManifestSource,fileEngineSource]=await Promise.all([
 'shared/jsruntime/TLinkJSStorageFileBindings.h','shared/jsruntime/TLinkJSSDKBootstrap.mm',
 'shared/jsruntime/TLinkJSManifest.mm','shared/TLinkJSFileHandle.mm'].map(readSource));
assert.match(fileBindingSource,/openStorageReadOnlyDescriptor:[\s\S]*adoptReadOnlyDescriptor:fd/);
assert.match(fileBindingSource,/storageReadOnlyPath:entry.path matchesIdentity:&entry.identity/);
assert.match(fileBindingSource,/sdkReadOnlyDescriptorStillEligible/);
assert.doesNotMatch(fileBindingSource,/openPath:|writeText:|writeBase64:|globalRelease|releaseAllFrames/);
assert.match(fileBootstrapSource,/~ActiveScope\(\)\{value->store\(false,std::memory_order_release\);files->closeAll\(\)/);
assert.match(fileManifestSource,/fstatat\(directories_\.back\(\),leaf,&named,AT_SYMLINK_NOFOLLOW\)[\s\S]*openat\(directories_\.back\(\),leaf/);
assert.match(fileEngineSource,/adoptReadOnlyDescriptor:[\s\S]*\(flags&O_ACCMODE\)!=O_RDONLY[\s\S]*_writable=NO/);
console.log('SDK v2 read-only storage FileHandle source/opaque owner and protected engine wiring PASS (Apple execution not claimed).');

// S3d create-only write methods, explicit bundle intent and no legacy mutations.
for(const [platform,execution] of [['rootfull','native'],['rootfull','helper'],['trollstore','native']]){
 const data={'main.js':'','storage/existing.txt':'keep'};
 const f=create({platform,execution,required:['storage.writeText','storage.writeJSON'],files:data});f.install();
 const storage=f.context.device.storage;
 const features=f.context.device.runtime.capabilities().value.features;
 assert.equal(features['storage.writeText'].mode,'createExclusive');assert.equal(features['storage.writeText'].overwrite,false);
 assert.equal(features['storage.writeJSON'].remove,false);assert.equal(storage.remove,undefined);
 assert.equal(storage.open('existing.txt','w').code,'unsupported');
 assert.equal(storage.writeText('../main.js','x').code,'invalid_argument');
 assert.equal(storage.writeText('.PTIOS-SDK-STAGE-x','x').code,'invalid_argument');
 assert.equal(storage.writeText('text',{}).code,'invalid_argument');assert.equal(f.calls.create.length,0);
 const text=storage.writeText('text','Tiếng Việt\0😀');assert(text.ok&&text.value.atomic&&!text.value.crashDurable);
 assert.equal(data['storage/text'],'Tiếng Việt\0😀');assert.equal(text.value.bytesWritten,Buffer.byteLength(data['storage/text']));
 const result=vm.runInContext("device.storage.writeJSON('json',{x:[1,true,null,'Tiếng Việt']})",f.context);assert(result.ok);
 assert.deepEqual(JSON.parse(data['storage/json']),{x:[1,true,null,'Tiếng Việt']});
 assert.equal(storage.writeText('existing.txt','replace').reason,'destination_exists');assert.equal(data['storage/existing.txt'],'keep');
 assert.equal(storage.writeJSON('json',null).code,'context_changed');
 assert.equal(f.calls.create.length,4);
 assert.equal(vm.runInContext("device.storage.writeJSON('getter',{get x(){throw new Error('no getter')}})",f.context).code,'invalid_argument');
 assert.equal(storage.writeText('tooLarge','x'.repeat(524289)).code,'output_limit');assert.equal(f.calls.create.length,4);
 f.state.createOutcome={ok:false,code:'outcome_uncertain',effect:'maybe_created',retryable:false};
 const uncertain=storage.writeText('maybe','x');assert.equal(uncertain.code,'outcome_uncertain');assert.equal(f.calls.create.length,5);
 f.state.stopCode='cancelled';assert.equal(storage.writeText('stopped','x').code,'cancelled');assert.equal(f.calls.create.length,5);
}
const undeclaredWrite=create({files:{'main.js':''}});undeclaredWrite.install();
assert.equal(undeclaredWrite.context.device.runtime.capabilities().value.features['storage.writeText'].authorized,false);
assert.equal(undeclaredWrite.context.device.runtime.require(['storage.writeText']).code,'permission_denied');
assert.equal(undeclaredWrite.context.device.storage.writeText('x','hello').code,'permission_denied');
assert.equal(undeclaredWrite.context.device.storage.writeJSON('x',null).code,'permission_denied');assert.deepEqual(undeclaredWrite.calls.create,[]);
const quotaWrite=create({required:['storage.writeText'],files:{'main.js':''}});quotaWrite.install();
for(let i=0;i<32;++i)assert(quotaWrite.context.device.storage.writeText('entry-'+i,'x').ok);
assert.equal(quotaWrite.context.device.storage.writeText('overflow','x').code,'output_limit');assert.equal(quotaWrite.calls.create.length,32);
const writeDenied=create({required:['storage.writeText'],denied:['storage.writeText'],files:{'main.js':'throw new Error("not entered")'}});
assert.throws(()=>writeDenied.install(),/permission_denied/);assert.deepEqual(writeDenied.calls.create,[]);
const createExample='Examples-JavaScript-v2/StorageCreate.tl/';
const createManifest=JSON.parse(await readSource(createExample+'manifest.json'));
const createFiles=Object.fromEntries(await Promise.all(['main.js','storage/README.txt'].map(async path=>[path,await readSource(createExample+path)])));
for(const [platform,execution] of [['rootfull','native'],['rootfull','helper'],['trollstore','native']]){
 const files={...createFiles};const f=create({platform,execution,manifest:createManifest,files});
 const result=f.install().run();assert.equal(result.text,'created');assert.equal(result.json,'created');
 assert.equal(files['storage/result.txt'],'PTIOS SDK v2\n');
 assert.deepEqual(JSON.parse(files['storage/result.json']),{message:'PTIOS SDK v2',mode:'createExclusive'});
 const again=create({platform,execution,manifest:createManifest,files});
 assert.equal(again.install().run().text,'destination_exists');
 assert.equal(files['storage/result.txt'],'PTIOS SDK v2\n');
}
const [nativeCreate,createPOSIX,createBinding,createBootstrap]=await Promise.all([
 'shared/jsruntime/TLinkJSManifest.mm','shared/jsruntime/TLinkJSStorageCreatePOSIX.h','shared/jsruntime/TLinkJSStorageWriteBindings.h','shared/jsruntime/TLinkJSSDKBootstrap.mm'].map(readSource));
assert.match(nativeCreate,/if\(_scriptsFD<0\)return fail\(@"permission_denied"/);
const transaction=nativeCreate.slice(nativeCreate.indexOf('static NSDictionary *TLinkJSCommitStorageBytes('),nativeCreate.indexOf('static NSString *TLinkJSScreenshotFailureCode('));
const textWriter=nativeCreate.slice(nativeCreate.indexOf('- (NSDictionary *)createStorageAtRelativePath:'),nativeCreate.indexOf('- (NSDictionary *)createScreenshotAtRelativePath:'));
const screenshotWriter=nativeCreate.slice(nativeCreate.indexOf('- (NSDictionary *)createScreenshotAtRelativePath:'));
assert.match(textWriter,/TLinkJSStrictJSON\(snapshot[\s\S]*walk.open\(_scriptsFD,_rootFD[\s\S]*TLinkJSStorageDestinationFailure\(walk,destinationBytes\)[\s\S]*TLinkJSCommitStorageBytes\(walk,destinationBytes,snapshot,stop,nil,publication\)/);
assert.match(transaction,/Stage stageFile[\s\S]*publication.begin\(\)[\s\S]*publish\(walk.parent\(\),stageBytes,destinationBytes\)/);
assert.match(transaction,/publication.committed\(\)[\s\S]*ownedDestination[\s\S]*outcome_uncertain/);
assert.match(transaction,/exactBytes\(\)[\s\S]*TLinkJSStorageStop\(authorize,&error\)[\s\S]*walk.recheck\(&error\)[\s\S]*stageFile.verified\(name/);
assert.match(screenshotWriter,/screen.capture[\s\S]*screen.screenshot[\s\S]*walk.open\(_scriptsFD,_rootFD[\s\S]*TLinkJSStorageDestinationFailure\(walk,destinationBytes\)[\s\S]*TLinkJSStorageStop\(renew,&error\)[\s\S]*walk.recheck\(&error\)[\s\S]*produce\(&error\)[\s\S]*TLinkJSScreenshotSignature\(snapshot,formatSnapshot\)[\s\S]*TLinkJSCommitStorageBytes\(walk,destinationBytes,snapshot,check,renew,publication\)/);
assert.equal((screenshotWriter.match(/walk\.open\(/g)||[]).length,1);
assert.match(createPOSIX,/O_RDWR\|O_CREAT\|O_EXCL\|O_NOFOLLOW/);
assert.match(createPOSIX,/renameatx_np\(directoryFD,source,directoryFD,destination,RENAME_EXCL\)/);
assert.doesNotMatch(createPOSIX,/\b(?:renameat|rename|linkat|link|mkdirat|mkdir)\s*\(/);
assert.match(createPOSIX,/identity\(named,identity_\)[\s\S]*unlinkat\(directory_,name_,0\)/);
assert.match(createBinding,/outputAllowed\(512\)[\s\S]*invoked=true[\s\S]*createStorageAtRelativePath:/);
assert.match(createBootstrap,/host\[@"storageCreate"\][\s\S]*invokeCreate/);
console.log('SDK v2 create-only storage strict text/JSON, intent/no-overwrite, one-publication source wiring PASS (Apple execution not claimed).');

for(const platform of ['rootfull','trollstore']){
  const noIntent=create({platform,capture:{},manifest:{...validManifest,optionalCapabilities:[]},files:{'main.js':'module.exports=1;'}});
  noIntent.install().run();assert.equal(noIntent.context.device.screen.capture().code,'permission_denied');assert.equal(noIntent.calls.capture.length,0);
  const f=create({platform,capture:{},files:{'main.js':'module.exports=1;'}});f.install().run();const screen=f.context.device.screen;
  let getter=0;const bad={get ttlMs(){++getter;return 1;}};
  for(const value of [null,[],bad,{ttlMs:0},{ttlMs:5001},{ttlMs:1.5},{ttlMs:true},{format:'bgra'},{extra:true}])assert.equal(screen.capture(value).code,'invalid_argument');
  assert.equal(screen.capture({},1).code,'invalid_argument');assert.equal(getter,0);assert.equal(f.calls.capture.length,0);
  const a=screen.capture(),b=screen.capture({ttlMs:5000}),c=screen.capture();assert.equal(a.ok&&b.ok&&c.ok,true);
  assert.equal(a.value.pixelFormat,platform==='rootfull'?'BGRA':'RGBA');assert.equal(a.value.width,1080);assert.equal(a.value.coordinateSpace,'frame-pixels');
  assert.equal(a.value.token,undefined);assert.equal(a.value.id,undefined);assert.equal(Object.isFrozen(a.value),true);
  assert.equal(screen.capture().code,'busy');f.state.stopCode='cancelled';
  assert.equal(screen.capture().code,'cancelled');assert.equal(a.value.close(1).code,'invalid_argument');
  assert.equal(a.value.close().value.alreadyClosed,false);assert.equal(a.value.close().value.alreadyClosed,true);
  assert.deepEqual(f.calls.frameClose,[1,1]);
}

// Run identical checked-in example bytes through the two simulated native identities.
const frameExampleManifest=JSON.parse(await readSource('Examples-JavaScript-v2/FrameCapture.tl/manifest.json'));
const frameExampleSource=await readSource('Examples-JavaScript-v2/FrameCapture.tl/main.js');
for(const platform of ['rootfull','trollstore']){
  const example=create({platform,capture:{},manifest:frameExampleManifest,files:{'main.js':frameExampleSource}});
  const result=example.install().run();
  assert.equal(result.width,1080);assert.equal(result.height,1920);assert.equal(result.pixelFormat,platform==='rootfull'?'BGRA':'RGBA');
  assert.equal(example.calls.capture.length,1);assert.deepEqual(example.calls.frameClose,[1]);
}
console.log('SDK v2 identical FrameCapture.tl example PASS in both simulated native identities (no device execution).');

for(const platform of ['rootfull','trollstore']){
  const manifest={...validManifest,optionalCapabilities:['screen.capture','frame.pickColor','frame.pickColors']};
  const fixture=create({platform,capture:{pick:true},manifest,files:{'main.js':'module.exports=1;'}});fixture.install().run();
  const frame=fixture.context.device.screen.capture({ttlMs:1000}).value;
  let getters=0;const bad={get x(){++getters;return 1;},y:0};const arrayGetter=[{x:0,y:0}];Object.defineProperty(arrayGetter,'0',{get(){++getters;return {x:0,y:0};},enumerable:true});
  for(const p of [null,[],bad,{x:1.5,y:0},{x:-1,y:0},{x:NaN,y:0},{x:Infinity,y:0},{x:true,y:0},{x:'1',y:0},{x:1,y:0,space:'native-pixels'},{x:1,y:0,extra:true}])assert.equal(frame.pickColor(p).code,'invalid_argument');
  const extra=[{x:0,y:0}];extra.junk=1;
  for(const pts of [null,[],Array(1),arrayGetter,extra,Array(513).fill({x:0,y:0}),[{x:0,y:0},bad]])assert.equal(frame.pickColors(pts).code,'invalid_argument');
  assert.equal(getters,0);assert.equal(fixture.calls.framePick.length,0);
  const single=frame.pickColor({x:2,y:3,space:'frame-pixels'});assert.deepEqual(single.value,{x:2,y:3,red:5,green:3,blue:2});
  const batch=frame.pickColors([{x:2,y:3},{x:1,y:1},{x:2,y:3}]);assert.equal(batch.value.length,3);assert.deepEqual(batch.value[0],batch.value[2]);
  assert.equal(fixture.calls.framePick[1].op,32);assert.equal(fixture.calls.capture.length,1,'Never recapture on pick');
  assert.equal(frame.pickColors(Array(512).fill({x:0,y:0})).value.length,512);
  assert.equal(frame.pickColor({x:1080,y:0}).code,'invalid_argument');
  fixture.state.nowMs+=1000;assert.equal(frame.pickColor({x:0,y:0}).code,'expired');assert.equal(fixture.calls.capture.length,1);
  assert.equal(frame.close().ok,true);assert.equal(frame.pickColors([{x:0,y:0}]).code,'expired');
  const undeclared=create({platform,capture:{pick:true},files:{'main.js':'module.exports=1;'}});undeclared.install().run();const denied=undeclared.context.device.screen.capture().value;
  assert.equal(denied.pickColor({x:0,y:0}).code,'permission_denied');assert.equal(undeclared.calls.framePick.length,0);
}
const colorsManifest=JSON.parse(await readSource('Examples-JavaScript-v2/FrameColors.tl/manifest.json'));
const colorsSource=await readSource('Examples-JavaScript-v2/FrameColors.tl/main.js');
for(const platform of ['rootfull','trollstore']){
  const example=create({platform,capture:{pick:true},manifest:colorsManifest,files:{'main.js':colorsSource}});
  const result=example.install().run();assert.equal(result.batch.length,3);assert.deepEqual(result.first,result.batch[0]);assert.deepEqual(result.first,result.batch[2]);
  assert.equal(example.calls.capture.length,1);assert.equal(example.calls.framePick.length,2);assert.deepEqual(example.calls.frameClose,[1]);
}
console.log('SDK v2 same stored-frame RGB example, strict own integer points, ordered batch, cap/expiry and declaration PASS (simulated hosts).');

for(const platform of ['rootfull','trollstore']){
  const manifest={...validManifest,optionalCapabilities:['screen.capture','frame.findColor','frame.isColors']};
  const fixture=create({platform,capture:{pick:true},manifest,files:{'main.js':'module.exports=1;'}});fixture.install().run();
  const frame=fixture.context.device.screen.capture({ttlMs:1000}).value;
  const opt={region:{x:1,y:1,width:5,height:5,space:'frame-pixels'},color:{red:4,green:2,blue:2},tolerance:1,step:2};
  let getters=0;const bad={...opt,get tolerance(){++getters;return 1;}};
  for(const invalid of [null,[],bad,{...opt,extra:true},{...opt,step:0},{...opt,step:1025},{...opt,tolerance:1.5},{...opt,tolerance:256},{...opt,region:{...opt.region,width:0}},{...opt,region:{...opt.region,x:-1}},{...opt,color:{red:256,green:1,blue:1}}])assert.equal(frame.findColor(invalid).code,'invalid_argument');
  const sample=[{x:3,y:1,red:4,green:1,blue:3},{x:1,y:3,red:4,green:3,blue:1}],sparse=Array(2);
  const accessor=[sample[0]];Object.defineProperty(accessor,'0',{get(){++getters;return sample[0];},enumerable:true});
  for(const invalid of [null,[],sparse,accessor,Array(513).fill(sample[0]),[{...sample[0],space:'native-pixels'}],[{...sample[0],red:-1}]])assert.equal(frame.isColors(invalid).code,'invalid_argument');
  assert.equal(frame.isColors(sample,1.5).code,'invalid_argument');assert.equal(getters,0);assert.equal(fixture.calls.frameScan.length,0);
  const found=frame.findColor(opt);assert.equal(found.ok,true);assert.deepEqual(found.value,{matched:true,point:{x:3,y:1,red:4,green:1,blue:3}});
  assert.deepEqual(frame.findColor({...opt,color:{red:255,green:255,blue:255},tolerance:0}).value,{matched:false,point:null});
  assert.equal(frame.findColor({...opt,region:{x:1079,y:0,width:2,height:1}}).code,'invalid_argument');
  assert.equal(frame.isColors(sample).value,true);assert.equal(frame.isColors([{...sample[0],red:255},sample[1]]).value,false);
  assert.equal(frame.isColors([{...sample[0],red:255},{...sample[1],x:1080}]).code,'invalid_argument');
  assert.equal(fixture.calls.capture.length,1);fixture.state.nowMs+=1000;assert.equal(frame.findColor(opt).code,'expired');assert.equal(frame.close().ok,true);
  const denied=create({platform,capture:{pick:true},files:{'main.js':'module.exports=1;'}});denied.install().run();assert.equal(denied.context.device.screen.capture().value.findColor(opt).code,'permission_denied');
}
const searchManifest=JSON.parse(await readSource('Examples-JavaScript-v2/FrameSearch.tl/manifest.json'));
const searchSource=await readSource('Examples-JavaScript-v2/FrameSearch.tl/main.js');
for(const platform of ['rootfull','trollstore']){
  const example=create({platform,capture:{pick:true},manifest:searchManifest,files:{'main.js':searchSource}});
  const result=example.install().run();assert.equal(result.found.matched,true);assert.equal(result.checked,true);
  assert.equal(example.calls.capture.length,1);assert.equal(example.calls.framePick.length,1);assert.equal(example.calls.frameScan.length,2);assert.deepEqual(example.calls.frameClose,[1]);
}
console.log('SDK v2 S3g scan strict ROI/points/tolerance, row-major step, true/false/no-match and identical example PASS (simulated hosts).');
const waitColorBase='Examples-JavaScript-v2/WaitColor.tl/';
const waitColorManifest=JSON.parse(await readSource(waitColorBase+'manifest.json'));
const waitColorFiles=Object.fromEntries(await Promise.all(['main.js','scenario.json'].map(async path=>[path,await readSource(waitColorBase+path)])));
for(const platform of ['rootfull','trollstore']){
  const preview=create({platform,execution:'native',files:waitColorFiles,manifest:waitColorManifest,capture:{pick:true}});
  assert.equal(preview.install().run().preview,true);assert.deepEqual(preview.calls.capture,[]);
  const scenario=JSON.parse(waitColorFiles['scenario.json']);scenario.enabled=true;
  const f=create({platform,execution:'native',files:{...waitColorFiles,'scenario.json':JSON.stringify(scenario)},manifest:waitColorManifest,capture:{pick:true}});
  assert.equal(f.install().run().value.kind,'color');assert.equal(f.calls.capture.length,1);assert.equal(f.calls.frameScan.length,1);assert.equal(f.calls.frameClose.length,1);
  assert.deepEqual(f.calls.sleep,[]);assert.deepEqual(f.calls.touch,[]);
  const miss=create({platform,execution:'native',files:{'main.js':''},manifest:waitColorManifest,capture:{pick:true}});miss.install();
  const absent={...scenario.scan,color:{red:255,green:255,blue:255}};
  assert.equal(miss.context.device.wait.color(absent,{timeoutMs:25,intervalMs:20}).code,'timeout');
  assert.equal(miss.calls.capture.length,2);assert.equal(miss.calls.frameClose.length,2);assert.deepEqual(miss.calls.sleep,[20,5]);
}
for(const missing of ['wait.color','screen.capture','frame.findColor']){
  const manifest={...waitColorManifest,requiredCapabilities:waitColorManifest.requiredCapabilities.filter(name=>name!==missing)};
  const f=create({manifest,files:{'main.js':''},capture:{pick:true}});
  if(missing==='wait.color'){
    f.install();assert.equal(f.context.device.wait.color(JSON.parse(waitColorFiles['scenario.json']).scan).code,'permission_denied');
  }else assert.throws(()=>f.install(),/permission_denied/);
  assert.deepEqual(f.calls.capture,[]);assert.deepEqual(f.calls.frameScan,[]);
}
for(const capture of [{pick:true,authorized:false},{pick:true,pickAuthorized:false}]){
  const f=create({manifest:waitColorManifest,files:waitColorFiles,capture});assert.throws(()=>f.install(),/license_required/);assert.deepEqual(f.calls.reads,[]);assert.deepEqual(f.calls.capture,[]);
}
const helperColorWait=create({execution:'helper',manifest:{...waitColorManifest,execution:'auto'},files:waitColorFiles,capture:{pick:true}});
assert.throws(()=>helperColorWait.install(),/unsupported/);assert.deepEqual(helperColorWait.calls.reads,[]);assert.deepEqual(helperColorWait.calls.capture,[]);
console.log('SDK v2 color wait on-disk preview/enabled example, closed-frame misses, manifest dependencies and helper denial PASS (simulated hosts).');
const multiBase='Examples-JavaScript-v2/FrameMultiColor.tl/';
const multiManifest=JSON.parse(await readSource(multiBase+'manifest.json'));
const multiFiles={'main.js':await readSource(multiBase+'main.js')};
for(const platform of ['rootfull','trollstore']){
  const f=create({platform,manifest:multiManifest,files:multiFiles,capture:{pick:true}});
  assert.equal(f.install().run().matched,true);assert.equal(f.calls.capture.length,1);assert.equal(f.calls.frameScan.length,1);
  assert.equal(f.calls.frameScan[0].op,35);assert.equal(f.calls.frameClose.length,1);assert.deepEqual(f.calls.touch,[]);
  const frame=f.context.device.screen.capture().value;
  const plan={region:{x:2,y:2,width:3,height:3},points:[{dx:0,dy:0,red:4,green:2,blue:2},{dx:-1,dy:1,red:4,green:3,blue:1}]};
  assert.deepEqual(frame.findMultiColor(plan).value,{matched:true,point:{x:2,y:2,space:'frame-pixels'}});
  assert.deepEqual(frame.findMultiColor({...plan,points:[{...plan.points[0],red:255},plan.points[1]]}).value,{matched:false,point:null});
  const before=f.calls.frameScan.length;let getters=0;
  for(const options of [null,{},[],{...plan,extra:1},{...plan,get points(){getters++;return plan.points;}},
    {...plan,points:[{...plan.points[0],dx:1}]},{...plan,points:[plan.points[0],{...plan.points[1],dy:NaN}]}])
    assert.equal(frame.findMultiColor(options).code,'invalid_argument');
  assert.equal(getters,0);assert.equal(f.calls.frameScan.length,before);
  assert.equal(frame.findMultiColor({...plan,points:[plan.points[0],{...plan.points[1],dx:-100}]}).code,'invalid_argument');
  frame.close();assert.equal(frame.findMultiColor(plan).code,'expired');
}
const undeclaredMulti=create({manifest:{...multiManifest,requiredCapabilities:['screen.capture']},files:{'main.js':''},capture:{pick:true}});
undeclaredMulti.install();const opaque=undeclaredMulti.context.device.screen.capture().value;
assert.equal(opaque.findMultiColor({region:{x:0,y:0,width:1,height:1},points:[{dx:0,dy:0,red:0,green:0,blue:0}]}).code,'permission_denied');
assert.deepEqual(undeclaredMulti.calls.frameScan,[]);opaque.close();
const helperMulti=create({execution:'helper',manifest:{...multiManifest,execution:'auto'},files:multiFiles,capture:{pick:true}});
assert.throws(()=>helperMulti.install(),/unsupported/);assert.deepEqual(helperMulti.calls.reads,[]);assert.deepEqual(helperMulti.calls.capture,[]);
console.log('SDK v2 identical owned multi-color example, strict plans, match/miss, closed handle and declaration/helper refusals PASS (simulated hosts).');
for(const platform of ['rootfull','trollstore']){
  const f=create({platform,status:{},files:{'main.js':''}});f.install();
  const result=f.context.device.system.status();assert.equal(result.ok,true);assert.equal(result.value.schema,'system_status_v2');
  assert.equal(result.value.memory.physicalBytes.value,'18446744073709551615');assert.equal(result.value.services[0].status,'unknown');
  for(const args of [[undefined],[null],[{}],[1],[true],['all'],[1,2]])assert.equal(f.context.device.system.status(...args).code,'invalid_argument');
  assert.equal(f.calls.status.length,1);f.state.stopCode='cancelled';assert.equal(f.context.device.system.status().code,'cancelled');assert.equal(f.calls.status.length,1);
}
for(const status of [{available:false},{authorized:false}]){
  const f=create({required:['system.status'],status,files:{'main.js':'throw new Error("must not run")'}});
  assert.throws(()=>f.install(),status.available===false?/unsupported/:/license_required/);assert.deepEqual(f.calls.reads,[]);assert.deepEqual(f.calls.status,[]);
}
const helperStatus=create({execution:'helper',required:['system.status'],status:{},files:{'main.js':''}});
assert.throws(()=>helperStatus.install(),/unsupported/);assert.deepEqual(helperStatus.calls.reads,[]);assert.deepEqual(helperStatus.calls.status,[]);
const statusBase='Examples-JavaScript-v2/SystemStatus.tl/';
const statusManifest=JSON.parse(await readSource(statusBase+'manifest.json'));
const statusFiles={'main.js':await readSource(statusBase+'main.js')};
for(const platform of ['rootfull','trollstore']){
  const f=create({platform,manifest:statusManifest,files:statusFiles,status:{}});
  assert.equal(f.install().run().status,'partial');assert.equal(f.calls.status.length,1);
  for(const key of ['touch','appRunning','capture','create','battery','screen'])assert.deepEqual(f.calls[key],[]);
}
console.log('SDK v2 partial system.status shared example, strict calls, unknown services and preflight/helper refusal PASS (simulated hosts).');
for(const platform of ['rootfull','trollstore']){
  const f=create({platform,settings:{},files:{'main.js':''}});f.install();
  const result=f.context.device.settings.read();assert.equal(result.value.schema,'device_settings_v2');assert.equal(result.value.readOnly,true);
  assert.equal(result.value.brightness.value,0.5);assert.equal(result.value.absoluteVolume.value,null);assert.equal(result.value.brightness.writeSupported,false);
  for(const args of [[undefined],[null],[{}],[1],[true],['brightness'],[1,2]])assert.equal(f.context.device.settings.read(...args).code,'invalid_argument');
  assert.equal(f.calls.settings.length,1);assert.equal(Object.isFrozen(f.context.device.settings),true);
  for(const name of ['write','set','brightness','rotationLock'])assert.equal(f.context.device.settings[name],undefined);
  f.state.stopCode='cancelled';assert.equal(f.context.device.settings.read().code,'cancelled');assert.equal(f.calls.settings.length,1);
}
for(const settings of [{available:false},{authorized:false}]){
  const f=create({required:['settings.read'],settings,files:{'main.js':'throw new Error("must not run")'}});
  assert.throws(()=>f.install(),settings.available===false?/unsupported/:/license_required/);assert.deepEqual(f.calls.reads,[]);assert.deepEqual(f.calls.settings,[]);
}
const helperSettings=create({execution:'helper',required:['settings.read'],settings:{},files:{'main.js':''}});
assert.throws(()=>helperSettings.install(),/unsupported/);assert.deepEqual(helperSettings.calls.reads,[]);assert.deepEqual(helperSettings.calls.settings,[]);
const settingsBase='Examples-JavaScript-v2/SettingsRead.tl/';
const settingsManifest=JSON.parse(await readSource(settingsBase+'manifest.json'));
const settingsFiles={'main.js':await readSource(settingsBase+'main.js')};
for(const platform of ['rootfull','trollstore']){
  const f=create({platform,manifest:settingsManifest,files:settingsFiles,settings:{}});
  assert.equal(f.install().run().readOnly,true);assert.equal(f.calls.settings.length,1);
  for(const key of ['touch','capture','create','battery','screen','status'])assert.deepEqual(f.calls[key],[]);
}
console.log('SDK v2 read-only settings shared example, strict calls, closed setters and preflight/helper refusal PASS (simulated hosts).');
for(const platform of ['rootfull','trollstore']){
  const f=create({platform,geometry:{},screen:{},files:{'main.js':''}});f.install();
  const value=f.context.device.screen.geometry().value;
  assert.equal(value.schema,'screen_geometry_v2');assert.equal(value.mode,'liveDisplay');
  assert.equal(value.uiPoints.width,414);assert.equal(value.referencePoints.height,736);assert.equal(value.nativeDisplayPixels.width,1080);
  assert.equal(value.renderPixels.width,1242);assert.equal(value.touchPixels.height,2208);assert.equal(value.renderPixelsVerified,false);
  assert.equal(value.touchMapping,'unverified');assert.equal(value.touchGeometryGeneration,7);assert.equal(value.geometryGeneration,3);
  assert.equal(value.capturePixels,null);assert.equal(value.capturePoints,null);assert.equal(value.orientation,'unknown');assert.equal(value.uiMapping,'unsupported');
  for(const field of ['verified','deviceQualified','rotationTracked','pixelsVerified','contextStable','atomic'])assert.equal(value[field],false);
  let getters=0;const legacy={get frameId(){++getters;return 7;}};
  for(const args of [[undefined],[null],[{}],[1],[true],['native'],[legacy],[{convert:{from:'ui_points',to:'capture_pixels',point:[1,2]}}],[1,2]])
    assert.equal(f.context.device.screen.geometry(...args).code,'invalid_argument');
  assert.equal(getters,0);assert.equal(f.calls.geometry.length,1);assert.equal(f.calls.geometry[0].length,0);
  assert.equal(Object.isFrozen(f.context.device.screen),true);
  const caps=f.context.device.runtime.capabilities().value.features['screen.geometry'];
  assert.equal(caps.qualification,'not_run');assert.deepEqual(Array.from(caps.supportedQueries),['liveDisplay']);
  assert.equal(caps.frameQueries,false);assert.equal(caps.conversion,false);assert.equal(caps.requiresCapture,false);
  assert.equal(f.context.device.screen.size().value.width,1080); // Installing geometry preserves size/capture methods.
  f.state.stopCode='cancelled';assert.equal(f.context.device.screen.geometry().code,'cancelled');assert.equal(f.calls.geometry.length,1);
}
for(const geometry of [{available:false},{authorized:false}]){
  const f=create({required:['screen.geometry'],geometry,files:{'main.js':'throw new Error("must not run")'}});
  assert.throws(()=>f.install(),geometry.available===false?/unsupported/:/license_required/);
  assert.deepEqual(f.calls.reads,[]);assert.deepEqual(f.calls.geometry,[]);
}
const helperGeometry=create({execution:'helper',required:['screen.geometry'],geometry:{},files:{'main.js':''}});
assert.throws(()=>helperGeometry.install(),/unsupported/);assert.deepEqual(helperGeometry.calls.reads,[]);assert.deepEqual(helperGeometry.calls.geometry,[]);
const optionalGeometry=create({manifest:{...validManifest,optionalCapabilities:['screen.geometry']},files:{'main.js':'module.exports=device.screen.geometry();'}});
assert.equal(optionalGeometry.install().run().code,'unsupported');assert.deepEqual(optionalGeometry.calls.geometry,[]);
const geometryBase='Examples-JavaScript-v2/ScreenGeometry.tl/';
const geometryManifest=JSON.parse(await readSource(geometryBase+'manifest.json'));
const geometryFiles={'main.js':await readSource(geometryBase+'main.js')};
for(const platform of ['rootfull','trollstore']){
  const f=create({platform,manifest:geometryManifest,files:geometryFiles,geometry:{}});
  assert.equal(f.install().run().nativeDisplayPixels.width,1080);assert.equal(f.calls.geometry.length,1);
  for(const key of ['touch','appRunning','capture','framePick','frameScan','create','battery','screen','status','settings'])assert.deepEqual(f.calls[key],[]);
}
console.log('SDK v2 live geometry shared example, explicit units/unknown mapping, strict calls and preflight/helper refusal PASS (simulated hosts).');
