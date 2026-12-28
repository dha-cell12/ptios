import assert from 'node:assert/strict';
import vm from 'node:vm';
import {link, lstat, mkdir, mkdtemp, readFile, readdir, realpath, rm, symlink, unlink, writeFile} from 'node:fs/promises';
import {spawnSync} from 'node:child_process';
import {tmpdir} from 'node:os';
import {join,relative,resolve,sep} from 'node:path';
import {cases,contract,prepare,review,sourceFiles,strictJSON} from '../scripts/lib/testhost-sdk-v2-observations.mjs';
import {root,readSource} from '../scripts/lib/js-sdk-v2-contract.mjs';

const [bootstrapSource,argumentSource,moduleSource]=await Promise.all([
  'shared/jsruntime/TLinkJSSDKBootstrap.js','shared/jsruntime/TLinkJSArguments.js','shared/jsruntime/TLinkJSModuleLoader.js'].map(readSource));
const runtime=platform=>({platform,execution:'native',source:'registered_sdk_endpoint',deviceQualified:false});
const field=(status,value,unit,source)=>({status,value,unit,source,supported:status!=='unsupported',verified:status==='available',
  reliability:status==='available'?'reported':'unverified'});
const software=()=>field('unknown',null,'version','ptios_version_not_embedded');
const setting=(status,value,source,unit)=>({status,value,readSupported:status!=='unsupported',writeSupported:false,verified:false,
  deviceQualified:false,source,unit,reliability:status==='available'?'reported':'unverified',
  samplesAgree:status==='available'?true:status==='inconsistent'?false:null});
function settings(platform){return {schema:'device_settings_v2',version:2,status:'partial',readOnly:true,atomic:false,cache:'none',runtime:runtime(platform),
  startedMonoMs:100,completedMonoMs:101,brightnessSampleTolerance:0.000001,
  brightness:setting('available',0.25,'UIScreen.mainScreen.brightness','normalized_0_1'),
  lowPowerMode:setting('available',false,'NSProcessInfo.isLowPowerModeEnabled','boolean'),
  absoluteVolume:setting('unsupported',null,'no_verified_absolute_volume_provider','normalized_0_1'),
  volumeKind:'unsupported_no_audio_route_or_category_observed',rotationLock:setting('unsupported',null,'no_rotation_lock_provider','boolean'),
  autoBrightness:setting('unsupported',null,'not_observed','boolean'),timezone:setting('unsupported',null,'not_requested_no_use_case','iana_identifier'),
  warnings:['non_atomic_observation','external_changes_not_prevented','stable_samples_do_not_prove_unchanged_between_reads','device_qualification_pending'],
  deviceQualified:false};}
function status(platform){return {schema:'system_status_v2',version:2,status:'partial',atomic:false,cache:'none',runtime:runtime(platform),
  startedMonoMs:100,completedMonoMs:101,byteEncoding:'uint64_decimal_string',osVersion:field('available','17.7.2','version','NSProcessInfo.operatingSystemVersion'),
  hardwareMachine:field('available','iPhone10,6','model_code','uname.machine'),cpu:{logicalCount:field('available',6,'count','NSProcessInfo.processorCount'),
    activeCount:field('available',4,'count','NSProcessInfo.activeProcessorCount')},memory:{physicalBytes:field('available','18446744073709551615','byte','NSProcessInfo.physicalMemory'),
    availableBytes:field('unsupported',null,'byte','no_available_memory_provider')},
  storage:{scope:'data_volume',status:'available',supported:true,reliability:'reported',source:'statfs.fixed_data_volume',totalBytes:'18446744073709551615',
    freeBytes:'18446744073709551615',availableBytes:'922337203685477580',unit:'byte',condition:'low',lowThresholdPercent:5,verified:true},
  uptime:field('available',123.5,'second','NSProcessInfo.systemUptime'),
  battery:{monitoringEnabled:field('available',false,'boolean','UIDevice.isBatteryMonitoringEnabled'),
    levelPercent:field('unknown',null,'percent','UIDevice.batteryLevel'),charging:field('unknown',null,'boolean','UIDevice.batteryState')},
  lowPowerMode:field('available',false,'boolean','NSProcessInfo.isLowPowerModeEnabled'),softwareVersion:software(),
  services:['springboard_bridge','streamd','tlinkautod','tlinkauto-jsd'].map(name=>({name,status:'unknown',verified:false,source:'not_observed',
    observedMonoMs:null,version:software(),peerProbeSupported:false})),warnings:['non_atomic_observation','peer_service_state_not_observed','ptios_version_unknown'],
  deviceQualified:false};}
function running(){
  return {schema:'app_running_v2',status:'partial',complete:false,verified:false,deviceQualified:false,atomic:false,cache:'none',
    source:'corroborated_registry_process_observation',startedMonoMs:100,completedMonoMs:101,
    items:[{bundleId:'com.private.fixture',pid:1234567,state:'unknown'},{bundleId:'com.second.fixture',pid:2345678,state:'unknown'}],
    rejectedCount:1,ambiguousCount:2,truncated:false,warnings:['incomplete_observation_not_absence','device_qualification_pending']};
}
function geometry(){
  return {schema:'screen_geometry_v2',version:2,status:'partial',source:'UIScreen.mainScreen',mode:'liveDisplay',
    origin:'top_left',coordinates:'continuous_edges',uiPoints:{width:390.5,height:844},referencePoints:{width:844,height:390.5},
    nativeDisplayPixels:{width:1170,height:2532},referenceSource:'UIScreen.fixedCoordinateSpace',scale:3,nativeScale:2.5,
    scaleSource:'UIScreen.scale',nativeScaleSource:'UIScreen.nativeScale',
    renderPixels:null,renderPixelsSource:'unavailable',renderPixelsVerified:false,
    touchPixels:null,touchPixelsSource:'unavailable',touchMapping:'unverified',touchGeometryGeneration:null,geometryGeneration:null,
    capturePixels:null,capturePoints:null,pixelsVerified:false,
    orientation:'unknown',orientationSource:'unavailable',rotationTracked:false,uiMapping:'unsupported',contextStable:false,
    verified:false,deviceQualified:false,atomic:false,cache:'none',consistency:'endpoint_samples_equal',startedMonoMs:100,completedMonoMs:101};
}
function observedGeometry(){
  const v=geometry();Object.assign(v,{uiPoints:{width:414,height:736},referencePoints:{width:414,height:736},
    nativeDisplayPixels:{width:1080,height:1920},scale:3,nativeScale:1080/414,renderPixels:{width:1242,height:2208},
    renderPixelsSource:'UIScreen.bounds*UIScreen.scale',touchPixels:{width:1242,height:2208},
    touchPixelsSource:'numeric_touch_endpoint',touchGeometryGeneration:9,geometryGeneration:7});return v;
}
// Lightweight source-shape regression: compare the actual native top-level
// dictionary keys against controlled host payloads. Skip nested values while
// respecting strings and balanced braces/brackets/parentheses. A new native
// field must not leave the mock/reviewer silently using an obsolete schema.
function nativeDictionaryKeys(source,schema){
  const marker='@{@"schema":@"'+schema+'"',start=source.indexOf(marker);
  assert.ok(start>=0&&source.indexOf(marker,start+marker.length)<0,'Missing/ambiguous native schema '+schema);
  let pos=start+2,stack=['{'],wantKey=true;const keys=[];
  const pairs={'}':'{',']':'[',')':'('};
  while(pos<source.length&&stack.length){
    const ch=source[pos];
    if(stack.length===1&&wantKey){
      const match=/^\s*@"([A-Za-z][A-Za-z0-9_]*)"\s*:/.exec(source.slice(pos));
      assert.ok(match,'Malformed top-level native dictionary '+schema+' at '+pos);
      keys.push(match[1]);pos+=match[0].length;wantKey=false;continue;
    }
    if(ch==='"'||ch==="'"){
      const quote=ch;for(++pos;pos<source.length;++pos){if(source[pos]==='\\'){++pos;continue;}if(source[pos]===quote)break;}
      ++pos;continue;
    }
    if(ch==='{'||ch==='['||ch==='(')stack.push(ch);
    else if(Object.hasOwn(pairs,ch))assert.equal(stack.pop(),pairs[ch],'Unbalanced dictionary '+schema);
    else if(ch===','&&stack.length===1)wantKey=true;
    ++pos;
  }
  assert.equal(stack.length,0,'Unterminated native dictionary '+schema);
  assert.equal(new Set(keys).size,keys.length,'Duplicate native fields '+schema);return keys;
}
async function nativeShape(path,schema,fixture,wrapperPath){
  const keys=nativeDictionaryKeys(await readSource(path),schema);
  // SDK settings/status adapt existing native serializers by explicit key writes.
  if(wrapperPath){
    const wrapper=await readSource(wrapperPath);
    for(const key of [...wrapper.matchAll(/value\[@"([A-Za-z][A-Za-z0-9_]*)"\]\s*=/g)].map(m=>m[1]))
      if(!keys.includes(key))keys.push(key);
  }
  assert.deepEqual(keys.sort(),Object.keys(fixture).sort(),'Exact actual native provider shape '+schema);
}
function description(requested){
  return {schema:'screen_describe_v2',version:2,status:'partial',atomic:false,uiStateVerified:false,deviceQualified:false,consistency:'unknown',
    startedMonoMs:100,completedMonoMs:101,capture:{width:1170,height:2532,pixelFormat:'BGRA',retained:false,released:true},
    geometry:{schema:'screen_geometry_v2',source:'stored_capture_snapshot',status:'partial',capturePixels:{width:1170,height:2532},
      uiPoints:{width:390.5,height:844},referencePoints:{width:844,height:390.5},nativeDisplayPixels:{width:1170,height:2532},scale:3,nativeScale:2.5,
      coordinateSpace:'frame-pixels',origin:'top_left',sampleAvailable:true,captureEndpointSamplesEqual:true,pixelsVerified:true,
      verified:false,rotationTracked:false,orientation:'unknown',uiMapping:'unsupported',deviceQualified:false},
    context:{status:'unsupported'},ax:{status:'unsupported'},ocr:requested?
      {ok:true,status:'success',code:'ok',engine:'tesseract',text:'PRIVATE_OCR_CANARY\uFEFF\u{1f600}',confidence:81.25,source:'same_private_capture',boxesStatus:'unsupported'}:
      {ok:true,status:'skipped',boxesStatus:'unsupported'},
    warnings:['ui_state_not_atomic','ui_mapping_unverified','ax_context_unavailable'],truncated:false,inlineImageStatus:'unsupported'};
}
const fixture=(name,platform)=>({DeviceSettings:settings,SystemStatus:status,AppQueries:running,ScreenGeometry:geometry,
  DescribeScreen:()=>description(false),DescribeScreenOCR:()=>description(true)})[name](platform);
await nativeShape('shared/TLinkDeviceSettingsNative.h','device_settings_v1',settings('rootfull'),'shared/jsruntime/TLinkJSSettingsBindings.h');
await nativeShape('shared/TLinkSystemStatusNative.h','system_status_v1',status('rootfull'),'shared/jsruntime/TLinkJSStatusBindings.h');
await nativeShape('shared/jsruntime/TLinkJSAppBindings.h','app_running_v2',running());
await nativeShape('shared/jsruntime/TLinkJSScreenBindings.h','screen_geometry_v2',geometry());
for(const requested of [false,true]){
  await nativeShape('shared/jsruntime/TLinkJSDescribeBindings.h','screen_describe_v2',description(requested));
  await nativeShape('shared/jsruntime/TLinkJSDescribeBindings.h','screen_geometry_v2',description(requested).geometry);
}
const temp=await realpath(await mkdtemp(join(tmpdir(),'ptios-testhost-v2-observations-')));
const cli=(name,...args)=>spawnSync(process.execPath,['scripts/'+name,...args],{cwd:root,encoding:'utf8',timeout:30000});
try{
  const stage=join(temp,'lab-projects'),built=cli('prepare-testhost-sdk-v2-observations.mjs',stage);
  assert.equal(built.status,0,built.stderr);assert.match(built.stdout,/Prepared 6 manual-only SDK v2 TestHost observation projects, 24 files/);
  const expected=await sourceFiles();assert.match(built.stdout,new RegExp(expected.evidence.sha256));
  for(const [relative,bytes] of expected.files)assert.deepEqual(await readFile(join(stage,...relative.split('/'))),bytes);
  assert.deepEqual((await readdir(stage)).sort(),['AppQueries.tl','DescribeScreen.tl','DescribeScreenOCR.tl','DeviceSettings.tl','ScreenGeometry.tl','SystemStatus.tl']);
  assert.notEqual(cli('prepare-testhost-sdk-v2-observations.mjs',stage).status,0);
  for(const [path,bytes] of expected.files)assert.deepEqual(await readFile(join(stage,...path.split('/'))),bytes);
  const linked=join(temp,'linked'),outside=join(temp,'outside');await mkdir(outside);
  await symlink(outside,linked,process.platform==='win32'?'junction':'dir');
  assert.notEqual(cli('prepare-testhost-sdk-v2-observations.mjs',linked).status,0);
  assert.notEqual(cli('prepare-testhost-sdk-v2-observations.mjs',join(linked,'new')).status,0);
  assert.deepEqual(await readdir(outside),[]);await unlink(linked);
  const manifests=new Map(),modules=new Map();
  for(const name of cases){
    const bundle=join(stage,name+'.tl');
    manifests.set(name,JSON.parse(await readFile(join(bundle,'manifest.json'),'utf8')));
    modules.set(name,{'main.js':await readFile(join(bundle,'main.js'),'utf8'),'lib/observation.js':await readFile(join(bundle,'lib','observation.js'),'utf8')});
  }
  function actual(name,{platform='rootfull',execution='native',value=fixture(name,platform),exists=false,reply=null,throwQuery=false,writeOutcome=null,deny=null}={}){
    const context=vm.createContext({}),calls={reads:[],observe:[],exists:[],writes:[],logs:[]};
    const manifest=manifests.get(name),cfg=contract.configuration(name),files=modules.get(name),features=Object.fromEntries(manifest.requiredCapabilities.map(cap=>
      [cap,{apiAvailable:true,backendAvailable:execution==='native'||cap!==cfg.capability,authorized:cap!==deny,authorizationCode:'permission_denied'}]));
    let stored;
    function observe(args){
      calls.observe.push(args);
      if(name==='AppQueries'){assert.deepEqual(Object.keys(args),['limit']);assert.equal(args.limit,64);}
      else if(name==='DescribeScreen'||name==='DescribeScreenOCR')assert.deepEqual(JSON.parse(JSON.stringify(args)),{
        timeoutMs:3000,maxOutputBytes:8192,ocrTimeoutMs:1500,ocr:name==='DescribeScreenOCR'?
          {region:{x:0,y:0,width:64,height:32},language:'eng',psm:7,scaleUp:2,thresholdMode:0,whitelist:''}:null});
      else assert.deepEqual(Array.from(args),[]);
      if(throwQuery)throw Error('private diagnostic');
      return reply??{ok:true,code:'ok',value};
    }
    const host={info:{apiVersion:2,engine:'JavaScriptCore',runtime:platform,execution,runId:'fixture-run',manifest},
      capabilities:{features},stopCode:()=>null,
      readModule(path){calls.reads.push(path);return Object.hasOwn(files,path)?{ok:true,id:path,source:files[path]}:{ok:false,code:'not_found'};},
      settingsRead:observe,systemStatus:observe,appRunning:observe,screenGeometry:observe,screenDescribe:observe,
      storageRead(id,path){assert.equal(id,85);assert.equal(path,cfg.path);calls.exists.push(path);return {ok:true,code:'ok',value:exists};},
      storageCreate(id,path,data){assert.equal(id,83);assert.equal(path,cfg.path);calls.writes.push({path,data});
        if(writeOutcome)return writeOutcome;
        stored=data;return {ok:true,code:'ok',value:{bytesWritten:Buffer.byteLength(data),created:true,atomic:true,mode:'createExclusive',crashDurable:false}};}
    };
    const args=vm.runInContext('(function(){var module={exports:{}};'+argumentSource+';return module.exports;})()',context);
    const loaderFactory=vm.runInContext(moduleSource,context),bootstrap=vm.runInContext(bootstrapSource,context);
    let error=null,result;
    try{result=bootstrap(vm.runInContext('this',context),host,args,loaderFactory,{log(s){calls.logs.push(s);}}).run();}
    catch(e){error=String(e.message||e);}
    return {calls,error,result,stored,report:stored?strictJSON(Buffer.from(stored)):null};
  }
  for(const name of cases)for(const platform of ['rootfull','trollstore']){
    const f=actual(name,{platform});
    assert.equal(f.error,null);assert.equal(f.result.status,'PARTIAL');assert.equal(f.result.device_verified,false);
    assert.equal(f.calls.observe.length,1);assert.equal(f.calls.exists.length,1);assert.equal(f.calls.writes.length,1);
    assert.deepEqual(f.calls.reads,['main.js','lib/observation.js']);assert.match(f.calls.logs.at(-1),/qualification remain pending/);
    const report=contract.validateReport(name,f.report);assert.equal(report.status,'PARTIAL');
    assert.equal(report.device_verified,false);assert.equal(report.qualification_complete,false);assert.equal(report.runtime_sha_verified,false);
    assert.equal(report.runtime.platform,platform);assert.equal(report.testhost_ground_truth,'not_observed');
    if(name==='AppQueries'){
      assert.equal(report.appQueries.schema,'app_running_summary_v2');assert.equal(report.appQueries.providerSchema,'app_running_v2');
      assert.equal(report.appQueries.itemCount,2);assert.equal(report.appQueries.urlHandler,'not_run_unsupported_v2');
      assert.equal(report.appQueries.foreground,'not_observed');assert.ok(!f.stored.includes('com.private.fixture')&&!f.stored.includes('1234567'));
      assert.ok(!JSON.stringify(f.calls.logs).includes('com.private.fixture'));assert.ok(!Object.hasOwn(report.appQueries,'items'));
    }else if(name==='ScreenGeometry'){
      assert.equal(report.screenGeometry.uiPoints.width,390.5);assert.equal(report.screenGeometry.referencePoints.width,844);
      assert.equal(report.screenGeometry.nativeScale,2.5);assert.equal(report.screenGeometry.capturePixels,null);
      assert.equal(report.screenGeometry.renderPixels,null);assert.equal(report.screenGeometry.renderPixelsSource,'unavailable');
      assert.equal(report.screenGeometry.renderPixelsVerified,false);assert.equal(report.screenGeometry.touchPixels,null);
      assert.equal(report.screenGeometry.touchPixelsSource,'unavailable');assert.equal(report.screenGeometry.touchGeometryGeneration,null);
      assert.equal(report.screenGeometry.geometryGeneration,null);assert.equal(report.screenGeometry.touchMapping,'unverified');
    }else if(name==='DescribeScreen'||name==='DescribeScreenOCR'){
      const d=report.screenDescribe;
      assert.equal(d.schema,'screen_describe_summary_v2');assert.equal(d.providerSchema,'screen_describe_v2');
      assert.equal(d.deviceQualified,false);assert.equal(d.capture.released,true);assert.equal(d.capture.retained,false);
      assert.equal(d.geometry.capturePixels.width,d.capture.width);assert.equal(d.geometry.pixelsVerified,true);
      assert.equal(d.context.status,'unsupported');assert.equal(d.ax.status,'unsupported');assert.equal(d.ocr.textRetained,false);
      assert.equal(d.ocr.requested,name==='DescribeScreenOCR');assert.equal(d.ocr.status,name==='DescribeScreenOCR'?'success':'skipped');
      assert.ok(!Object.hasOwn(d.ocr,'text')&&!Object.hasOwn(d.ocr,'confidence')&&!f.stored.includes('PRIVATE_OCR_CANARY')&&!f.stored.includes('81.25'));
      assert.ok(!JSON.stringify(f.calls.logs).includes('PRIVATE_OCR_CANARY'));
    }
    const reportPath=join(temp,name+'-'+platform+'.json');await writeFile(reportPath,f.stored,{flag:'wx'});
    const reviewed=await review(reportPath);assert.equal(reviewed.structuralValid,true);assert.equal(reviewed.status,'PARTIAL');
    assert.equal(reviewed.eligible_for_qualification,false);
    const external=cli('review-testhost-sdk-v2-observation.mjs',reportPath);
    assert.equal(external.status,0,external.stderr);assert.equal(JSON.parse(external.stdout).device_verified,false);
  }
  function bad(name,value){
    const f=actual(name,{value});assert.match(f.error,/observation_contract_mismatch_failure_report_saved/);
    assert.equal(f.calls.observe.length,1);assert.equal(f.calls.writes.length,1);assert.equal(f.report.status,'FAIL');
    assert.equal(f.report[contract.configuration(name).field],null);assert.deepEqual(f.report.errors,['contract_mismatch']);
    assert.equal(contract.validateReport(name,f.report).status,'FAIL');
    return f;
  }
  for(const mutate of [
    v=>v.version=true,v=>v.deviceQualified=true,v=>v.runtime.platform='trollstore',v=>v.brightness.value=1.1,
    v=>v.brightness.value=NaN,v=>v.brightness.verified=true,v=>v.brightness.writeSupported=true,
    v=>v.brightness.samplesAgree=false,v=>v.lowPowerMode.value=1,v=>v.absoluteVolume=setting('available',0.2,'no_verified_absolute_volume_provider','normalized_0_1'),
    v=>v.rotationLock.value=false,v=>v.brightness.source='other',v=>v.completedMonoMs=600,v=>v.serialNumber='private',
    v=>{delete v.timezone;},v=>v.warnings.push('unexpected')
  ]){const v=settings('rootfull');mutate(v);bad('DeviceSettings',v);}
  for(const state of ['unavailable','unsupported','inconsistent']){
    const v=settings('rootfull');v.brightness=setting(state,null,'UIScreen.mainScreen.brightness','normalized_0_1');
    assert.equal(actual('DeviceSettings',{value:v}).report.status,'PARTIAL');
  }
  let getters=0;const accessor=settings('rootfull');
  Object.defineProperty(accessor.brightness,'value',{enumerable:true,get(){++getters;return 0.1;}});
  bad('DeviceSettings',accessor);assert.equal(getters,0);
  for(const mutate of [
    v=>v.runtime.deviceQualified=true,v=>v.memory.physicalBytes.value='18446744073709551616',v=>v.memory.physicalBytes.value=2**60,
    v=>v.memory.availableBytes=field('available','10','byte','no_available_memory_provider'),
    v=>v.storage.freeBytes='18446744073709551616',v=>v.storage.availableBytes='0922337203685477580',
    v=>v.storage.condition='normal',v=>v.storage.totalBytes='0',v=>v.storage.verified=false,
    v=>v.cpu.activeCount.value=7,v=>v.osVersion.value='1000.0.0',v=>v.hardwareMachine.value='private host name',
    v=>v.battery.levelPercent=field('available',50,'percent','UIDevice.batteryLevel'),
    v=>v.services[0].status='running',v=>v.services[3].verified=true,v=>v.services[2].observedMonoMs=99,
    v=>v.services[1].version.value='1.0',v=>v.services.pop(),v=>v.softwareVersion.status='available',
    v=>v.uptime.value=-1,v=>v.completedMonoMs=2100,v=>v.hardwareMachine.serial='private'
  ]){const v=status('rootfull');mutate(v);bad('SystemStatus',v);}
  let s=status('rootfull');s.storage.availableBytes='922337203685477581';s.storage.condition='normal';
  assert.equal(actual('SystemStatus',{value:s}).report.status,'PARTIAL');
  s=status('rootfull');s.storage={...s.storage,status:'unavailable',reliability:'unverified',verified:false,totalBytes:null,freeBytes:null,availableBytes:null,condition:'unknown'};
  s.battery={monitoringEnabled:field('unsupported',null,'boolean','UIDevice.isBatteryMonitoringEnabled'),
    levelPercent:field('unsupported',null,'percent','UIDevice.batteryLevel'),charging:field('unsupported',null,'boolean','UIDevice.batteryState')};
  assert.equal(actual('SystemStatus',{value:s}).report.status,'PARTIAL');
  // A2 can return all 64 items. Validate sorted unique corroborated identity
  // fields in memory, retain only counts, and never treat zero as app absence.
  let app=running();app.items=Array.from({length:64},(_,i)=>({bundleId:'com.private.'+String(i).padStart(2,'0'),pid:10000+i,state:'unknown'}));
  app.truncated=true;let observed=actual('AppQueries',{value:app});assert.equal(observed.report.appQueries.itemCount,64);
  assert.ok(!observed.stored.includes('com.private.')&&!observed.stored.includes('"pid"'));
  app=running();app.items=[];app.truncated=true;observed=actual('AppQueries',{value:app});
  assert.equal(observed.report.appQueries.itemCount,0);assert.equal(observed.report.appQueries.complete,false);
  assert.equal(observed.report.appQueries.truncated,true);
  for(const mutate of [
    v=>v.complete=true,v=>v.verified=true,v=>v.atomic=true,v=>v.deviceQualified=true,v=>v.source='process_scan',
    v=>v.items[0].state='foreground_observed',v=>v.items[0].pid=0,v=>v.items[0].pid=2147483648,v=>v.items[0].pid=1.5,
    v=>v.items[0].bundleId='com..private',v=>v.items[0].bundleId='.private',v=>v.items[0].bundleId='private.',
    v=>v.items[0].bundleId='private/path',v=>v.items[0].bundleId='private\n',v=>v.items[0].bundleId='a'.repeat(256),v=>v.items[0].pid=v.items[1].pid,
    v=>v.items[0].bundleId=v.items[1].bundleId,v=>v.items.reverse(),v=>v.items[0].executable='private',
    v=>v.items=new Array(65).fill(v.items[0]),v=>v.rejectedCount=1025,v=>v.ambiguousCount=1023,
    v=>v.truncated=1,v=>v.complete=null,v=>v.completedMonoMs=2100,v=>v.items[0].name='private'
  ]){const v=running();mutate(v);const f=bad('AppQueries',v);assert.ok(!f.stored.includes('private')&&!JSON.stringify(f.calls.logs).includes('com.private.'));}
  app=running();app.completedMonoMs=2099;
  observed=actual('AppQueries',{value:app});assert.equal(observed.report.appQueries.completedMonoMs-observed.report.appQueries.startedMonoMs,1999);
  app=running();let identityGetters=0;
  Object.defineProperty(app.items[0],'bundleId',{enumerable:true,get(){++identityGetters;return 'com.private';}});
  bad('AppQueries',app);assert.equal(identityGetters,0);
  const summary=actual('AppQueries').report;
  for(const mutate of [v=>v.appQueries.items=[],v=>v.appQueries.itemCount=65,v=>v.appQueries.foreground='observed',
    v=>v.appQueries.urlHandler='supported',v=>v.appQueries.deviceQualified=true,v=>v.appQueries.providerSchema='legacy']){
    const r=JSON.parse(JSON.stringify(summary));mutate(r);assert.throws(()=>contract.validateReport('AppQueries',r));
  }
  for(const mutate of [
    v=>v.mode='storedFrame',v=>v.source='capture',v=>v.schema='screen_geometry_v1',v=>v.version=true,v=>v.uiPoints.width=0,
    v=>v.referencePoints.width=32769,v=>v.nativeDisplayPixels.width=1.5,v=>v.nativeDisplayPixels={width:32768,height:513},
    v=>v.nativeScale=0.999,v=>v.scale=8.001,v=>v.nativeDisplayPixels.height=NaN,v=>v.scaleSource='inferred',
    v=>v.referenceSource='capture',v=>v.capturePixels={width:1170,height:2532},v=>v.capturePoints={width:390,height:844},
    v=>v.pixelsVerified=true,v=>v.orientation='portrait',v=>v.orientationSource='aspect_ratio',v=>v.rotationTracked=true,
    v=>v.uiMapping='verified',v=>v.contextStable=true,v=>v.verified=true,v=>v.deviceQualified=true,v=>v.atomic=true,
    v=>v.consistency='atomic',v=>v.completedMonoMs=2100,v=>v.generation=42,v=>v.frameId=1
  ]){const v=geometry();mutate(v);bad('ScreenGeometry',v);}
  // P3a full native shape: independent render/touch availability and epochs.
  for(const platform of ['rootfull','trollstore']){
    for(const variant of ['observed','touch-absent','render-absent','different-driver','no-display-generation']){
      const v=observedGeometry();
      if(variant==='touch-absent')Object.assign(v,{touchPixels:null,touchPixelsSource:'unavailable',touchGeometryGeneration:null});
      if(variant==='render-absent')Object.assign(v,{uiPoints:{width:390.5,height:844},renderPixels:null,renderPixelsSource:'unavailable'});
      if(variant==='different-driver')v.touchPixels={width:1200,height:2100};
      if(variant==='no-display-generation')v.geometryGeneration=null;
      const f=actual('ScreenGeometry',{platform,value:v});
      assert.equal(f.error,null,variant);assert.equal(f.report.status,'PARTIAL');
      assert.equal(f.report.screenGeometry.touchMapping,'unverified');assert.equal(f.report.device_verified,false);
      assert.deepEqual(f.report.screenGeometry,v);
      const path=join(temp,'geometry-'+platform+'-'+variant+'.json');await writeFile(path,f.stored,{flag:'wx'});
      const result=await review(path);assert.equal(result.status,'PARTIAL');assert.equal(result.eligible_for_qualification,false);
    }
  }
  const geometryReport=actual('ScreenGeometry',{value:observedGeometry()}).report;
  for(const mutate of [
    v=>delete v.renderPixels,v=>delete v.touchGeometryGeneration,v=>delete v.geometryGeneration,
    v=>v.renderPixels={width:1080,height:1920},v=>v.renderPixels=null,v=>v.renderPixels.width=1241.5,
    v=>v.renderPixelsSource='capture',v=>v.renderPixelsSource='unavailable',v=>v.renderPixelsVerified=true,
    v=>v.touchPixels=null,v=>v.touchPixelsSource='UIScreen.bounds*UIScreen.scale',v=>v.touchPixelsSource='unavailable',
    v=>v.touchPixels={width:32768,height:513},v=>v.touchPixels.width=1242.5,v=>v.touchPixels.height=0,
    v=>v.touchGeometryGeneration=null,v=>v.touchGeometryGeneration=0,v=>v.touchGeometryGeneration=1.5,
    v=>v.touchGeometryGeneration=2**53,v=>v.touchMapping='verified',v=>v.geometryGeneration=0,v=>v.geometryGeneration='7',
    v=>v.geometryGeneration=2**53,v=>v.touchPixels.providerId='PRIVATE',v=>v.extra='PRIVATE'
  ]){
    const v=observedGeometry();mutate(v);const f=bad('ScreenGeometry',v);
    assert.ok(!f.stored.includes('PRIVATE')&&!JSON.stringify(f.calls.logs).includes('PRIVATE'));
    const r=JSON.parse(JSON.stringify(geometryReport));mutate(r.screenGeometry);assert.throws(()=>contract.validateReport('ScreenGeometry',r));
  }
  for(const mutate of [
    v=>v.renderPixels={width:1172,height:2532},v=>v.renderPixelsSource='UIScreen.bounds*UIScreen.scale',
    v=>v.touchPixelsSource='numeric_touch_endpoint',v=>v.touchGeometryGeneration=1
  ]){const v=geometry();mutate(v);bad('ScreenGeometry',v);}
  // The old 30-key pre-P3a mock/report must fail rather than silently qualify.
  const addedGeometryFields=['renderPixels','renderPixelsSource','renderPixelsVerified','touchPixels','touchPixelsSource','touchMapping',
    'touchGeometryGeneration','geometryGeneration'];
  for(const key of addedGeometryFields){
    const v=observedGeometry();delete v[key];bad('ScreenGeometry',v);
  }
  const stale=observedGeometry();for(const key of addedGeometryFields)delete stale[key];
  assert.equal(Object.keys(stale).length,30);bad('ScreenGeometry',stale);
  assert.throws(()=>contract.validateReport('ScreenGeometry',{...geometryReport,screenGeometry:stale}));
  const edge=geometry();edge.nativeDisplayPixels={width:32768,height:512};edge.scale=1;edge.nativeScale=8;
  assert.equal(actual('ScreenGeometry',{value:edge}).report.status,'PARTIAL');
  const accessorGeometry=geometry();
  Object.defineProperty(accessorGeometry.uiPoints,'width',{enumerable:true,get(){++identityGetters;return 390;}});bad('ScreenGeometry',accessorGeometry);
  const accessorTouch=observedGeometry();
  Object.defineProperty(accessorTouch,'touchGeometryGeneration',{enumerable:true,get(){++identityGetters;return 9;}});bad('ScreenGeometry',accessorTouch);
  assert.equal(identityGetters,0);
  // D1: one controlled typed request, no foreground/AX, no raw pixels,
  // frame handle or OCR content in the projected report.
  for(const name of ['DescribeScreen','DescribeScreenOCR']){
    const requested=name==='DescribeScreenOCR';
    for(const mutate of [
      v=>v.schema='screen_describe_v1',v=>v.status='context_changed',v=>v.consistency='atomic',v=>v.atomic=true,
      v=>v.uiStateVerified=true,v=>v.deviceQualified=true,v=>v.inlineImageStatus='available',v=>v.completedMonoMs=3100,
      v=>v.capture.retained=true,v=>v.capture.released=false,v=>v.capture.id=7,v=>v.capture.token=8,v=>v.capture.bytes='pixels',
      v=>v.capture.pixelFormat='RGB',v=>v.capture.width=8193,v=>v.capture.width=1.5,v=>v.capture.height=0,
      v=>{v.capture.width=8192;v.capture.height=8192;},v=>v.geometry.capturePixels.width=123,v=>v.geometry.pixelsVerified=false,
      v=>v.geometry.sampleAvailable=false,v=>v.geometry.nativeScale=0,v=>v.geometry.orientation='portrait',v=>v.geometry.rotationTracked=true,
      v=>v.geometry.uiMapping='verified',v=>v.geometry.verified=true,v=>v.geometry.deviceQualified=true,
      v=>v.geometry.frameId=1,v=>v.geometry.generation=1,v=>v.context.status='observed',v=>v.context.bundleId='PRIVATE_APP',
      v=>v.ax.status='partial',v=>v.ax.elements=['PRIVATE_AX'],v=>v.warnings.push('fake_warning'),v=>v.truncated=true
    ]){const v=description(requested);mutate(v);const f=bad(name,v);assert.ok(!f.stored.includes('PRIVATE')&&!JSON.stringify(f.calls.logs).includes('PRIVATE'));}
    const noSample=description(requested);Object.assign(noSample.geometry,{sampleAvailable:false,captureEndpointSamplesEqual:false,
      uiPoints:null,referencePoints:null,nativeDisplayPixels:null,scale:null,nativeScale:null});
    noSample.warnings.push('capture_context_unverified');assert.equal(actual(name,{value:noSample}).report.status,'PARTIAL');
    const unstable=description(requested);unstable.geometry.captureEndpointSamplesEqual=false;unstable.warnings.push('capture_context_unverified');
    assert.equal(actual(name,{value:unstable}).report.status,'PARTIAL');
    const rgba=description(requested);rgba.capture.pixelFormat='RGBA';assert.equal(actual(name,{value:rgba}).report.status,'PARTIAL');
    const raw=description(requested);let getters=0;
    Object.defineProperty(raw.capture,'width',{enumerable:true,get(){++getters;return 1170;}});bad(name,raw);assert.equal(getters,0);
    const summary=actual(name).report;
    for(const mutate of [v=>v.screenDescribe.capture.id=2,v=>v.screenDescribe.ocr.text='PRIVATE',v=>v.screenDescribe.ocr.confidence=90,
      v=>v.screenDescribe.ocr.textRetained=true,v=>v.screenDescribe.ocr.requested=!requested,v=>v.screenDescribe.ax.elements=[],
      v=>v.screenDescribe.geometry.verified=true,v=>v.screenDescribe.providerSchema='legacy']){
      const r=JSON.parse(JSON.stringify(summary));mutate(r);assert.throws(()=>contract.validateReport(name,r));
    }
  }
  const noOCR=description(false);noOCR.ocr=description(true).ocr;bad('DescribeScreen',noOCR);
  const skipped=description(true);skipped.ocr=description(false).ocr;bad('DescribeScreenOCR',skipped);
  for(const code of ['busy','timeout','backend_unavailable','output_limit','ocr_model_missing','ocr_model_corrupt','ocr_language_unsupported','ocr_engine_init_failed']){
    const v=description(true);v.ocr={ok:false,status:'unavailable',code,text:null,confidence:null,boxesStatus:'unsupported'};
    v.warnings.push('ocr_incomplete');const f=actual('DescribeScreenOCR',{value:v});
    assert.equal(f.report.status,'PARTIAL');assert.equal(f.report.screenDescribe.ocr.code,code);assert.equal(f.report.screenDescribe.ocr.textRetained,false);
  }
  const dropped=description(true);dropped.ocr={ok:false,status:'unavailable',code:'output_limit',text:null,confidence:null,boxesStatus:'unsupported'};
  dropped.truncated=true;dropped.warnings.push('output_truncated');
  assert.equal(actual('DescribeScreenOCR',{value:dropped}).report.screenDescribe.truncated,true);
  for(const mutate of [
    v=>v.ocr.text=null,v=>v.ocr.text=true,v=>v.ocr.text='x'.repeat(8193),v=>v.ocr.text='\u00e9'.repeat(4097),
    v=>v.ocr.text='\u0000',v=>v.ocr.text='\ud800',v=>v.ocr.text='\udc00',v=>v.ocr.text='\ud800a',
    v=>v.ocr.confidence=101,v=>v.ocr.confidence=-1,v=>v.ocr.confidence='80',v=>v.ocr.source='recaptured_frame',
    v=>v.ocr.engine='other',v=>v.ocr.boxesStatus='available',v=>v.ocr.boxes=[],v=>v.ocr.frameId=77,
    v=>{v.ocr={ok:false,status:'unavailable',code:'license_required',text:null,confidence:null,boxesStatus:'unsupported'};v.warnings.push('ocr_incomplete');},
    v=>{v.ocr={ok:false,status:'unavailable',code:'timeout',text:null,confidence:null,boxesStatus:'unsupported'};v.truncated=true;v.warnings.push('output_truncated');},
    v=>{v.ocr={ok:false,status:'unavailable',code:'busy',text:'PRIVATE',confidence:null,boxesStatus:'unsupported'};v.warnings.push('ocr_incomplete');},
    v=>{v.capture.width=63;v.geometry.capturePixels.width=63;},v=>{v.capture.height=31;v.geometry.capturePixels.height=31;}
  ]){const v=description(true);mutate(v);bad('DescribeScreenOCR',v);}
  for(const text of ['', 'PRIVATE_LONG_'+ 'x'.repeat(3000), '\uFEFF\u{1f600}', '\u{1f600}'.repeat(1024)]){
    const v=description(true);v.ocr.text=text;v.ocr.confidence=null;const f=actual('DescribeScreenOCR',{value:v});
    assert.equal(f.report.screenDescribe.ocr.confidenceReported,false);assert.ok(!f.stored.includes('PRIVATE_LONG')&&!f.stored.includes('\u{1f600}'));
  }
  let ocrGetters=0;const accessorOCR=description(true);
  Object.defineProperty(accessorOCR.ocr,'text',{enumerable:true,get(){++ocrGetters;return 'PRIVATE';}});bad('DescribeScreenOCR',accessorOCR);
  assert.equal(ocrGetters,0);
  for(const name of cases){
    let f=actual(name,{execution:'helper'});assert.match(f.error,/unsupported/);assert.deepEqual(f.calls.reads,[]);assert.deepEqual(f.calls.observe,[]);
    for(const deny of [contract.configuration(name).capability,...(contract.configuration(name).additionalCapabilities||[]),'storage.writeJSON']){
      f=actual(name,{deny});assert.match(f.error,/permission_denied/);assert.deepEqual(f.calls.reads,[]);assert.deepEqual(f.calls.writes,[]);
    }
    f=actual(name,{exists:true});assert.match(f.error,/report_exists/);assert.equal(f.calls.observe.length,0);assert.equal(f.calls.writes.length,0);
    f=actual(name,{reply:{ok:false,code:'backend_unavailable',error:'private secret'}});
    assert.match(f.error,/failure_report_saved/);assert.deepEqual(f.report.errors,['backend_unavailable']);assert.ok(!f.stored.includes('private'));
    f=actual(name,{throwQuery:true});assert.match(f.error,/failure_report_saved/);assert.deepEqual(f.report.errors,['observation_exception']);assert.ok(!f.stored.includes('private'));
    for(const writeOutcome of [{ok:false,code:'outcome_uncertain'},{ok:false,code:'context_changed',reason:'destination_exists'},
      {ok:false,code:'permission_denied'},{ok:true,code:'ok',value:{created:false,mode:'createExclusive',atomic:true,bytesWritten:1,crashDurable:false}}]){
      f=actual(name,{writeOutcome});assert.ok(f.error);assert.equal(f.calls.writes.length,1);assert.equal(f.stored,undefined);
      assert.ok(!f.calls.logs.some(l=>l.includes('report created')));
    }
  }
  const failReport=bad('DeviceSettings',{...settings('rootfull'),deviceQualified:true}).report;
  const failed=join(temp,'fail.json');await writeFile(failed,JSON.stringify(failReport));
  assert.equal((await review(failed)).status,'FAIL');assert.equal(cli('review-testhost-sdk-v2-observation.mjs',failed).status,2);
  const valid=actual('SystemStatus').report;
  for(const mutate of [v=>v.device_verified=true,v=>v.qualification_complete=true,v=>v.runtime_sha_verified=true,
    v=>v.testhost_ground_truth='observed',v=>v.independent_comparison='passed',v=>v.status='PASS',v=>v.runtime.execution='helper',
    v=>v.errors=['observer_failed'],v=>v.extra='private']){
    const r=JSON.parse(JSON.stringify(valid));mutate(r);assert.throws(()=>contract.validateReport('SystemStatus',r));
  }
  const malformed=join(temp,'malformed.json');
  for(const text of ['{"schema":1,"\\u0073chema":2}', '\ufeff{}', '['.repeat(33)+'0'+']'.repeat(33), 'x'.repeat(32769)]){
    await writeFile(malformed,text);await assert.rejects(review(malformed));assert.equal(cli('review-testhost-sdk-v2-observation.mjs',malformed).status,1);
  }
  const sourceReport=join(temp,'good.json');await writeFile(sourceReport,JSON.stringify(valid));
  const hard=join(temp,'hard.json');await link(sourceReport,hard);
  await assert.rejects(review(hard));await assert.rejects(review(sourceReport));
  await unlink(hard);assert.equal((await review(sourceReport)).status,'PARTIAL');
  // Production package/example inventory and legacy TestHost scan remain separate.
  const packageSource=await readSource('scripts/lib/js-sdk-v2-examples.mjs');
  assert.doesNotMatch(packageSource,/Qualification-JavaScript-v2|prepare-testhost-sdk-v2-observations/);
  const oldRoot=await readSource('scripts/lib/js-sdk-v2-contract.mjs');
  assert.doesNotMatch(oldRoot,/Qualification-JavaScript-v2/);
  console.log('S5f/g/h six actual staged ES5/SDK bootstrap companions, strict typed observation/fault/privacy/precision, exclusive report flow and offline review PASS (controlled source/host; no device).');
}finally{
  const rel=relative(resolve(await realpath(tmpdir())),resolve(temp));
  assert.ok(rel.startsWith('ptios-testhost-v2-observations-')&&!rel.includes(sep)&&!(await lstat(temp)).isSymbolicLink());
  await rm(temp,{recursive:true,force:true});
}
