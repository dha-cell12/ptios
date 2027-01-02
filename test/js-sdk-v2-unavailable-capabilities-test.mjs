import assert from 'node:assert/strict';
import vm from 'node:vm';
import {readdir} from 'node:fs/promises';
import {resolve} from 'node:path';
import {root,readSource,parseRegistry,extractBindings,bindingSources,collectJavaScriptConsumers} from '../scripts/lib/js-sdk-v2-contract.mjs';

const fixturePath='test/fixtures/js-sdk-v2-unavailable-capabilities.json';
const sourcePath='test/fixtures/js-sdk-v2-unavailable-probe.js';
const [fixtureJSON,main,bootstrapSource,argumentSource,moduleSource,waitSource,nativeSource,registrySource]=await Promise.all([
  fixturePath,sourcePath,'shared/jsruntime/TLinkJSSDKBootstrap.js','shared/jsruntime/TLinkJSArguments.js',
  'shared/jsruntime/TLinkJSModuleLoader.js','shared/jsruntime/TLinkJSWait.js','shared/jsruntime/TLinkJSSDKBootstrap.mm',
  'shared/jsruntime/TLinkJSContract.def'].map(readSource));
const fixture=JSON.parse(fixtureJSON),names=fixture.blocked.map(x=>x.capability),wired=fixture.wiredUnavailable,wiredNames=wired.map(x=>x.capability),requested=[...names,...wiredNames,fixture.hardStop];
assert.equal(names.length,8);assert.equal(new Set(names).size,8);
assert.deepEqual(wiredNames,['feedback.toast','feedback.alert','feedback.dialog','app.open','touch.zoom','app.canHandleURL']);assert.equal(new Set(requested).size,15);
const registry=parseRegistry(registrySource);
assert.equal(registry.length,68);assert.equal(registry.length-names.length,60);
for(const row of wired)assert.deepEqual(registry.filter(op=>op.id===row.id).map(op=>[op.symbol,op.name,op.capability]),[[row.symbol,row.capability,row.capability]]);
for(const row of fixture.blocked){
  const op=registry.find(x=>x.id===row.id);
  assert.ok(op,row.capability);assert.equal(op.symbol,row.symbol);assert.equal(op.name,row.capability);assert.equal(op.capability,row.capability);
}
assert.ok(!registry.some(op=>op.capability===fixture.unknown||op.capability===fixture.hardStop));
assert.equal(fixture.hardStop,'runtime.stop.hard');

// Source-only test: these are registry definitions, not native SDK bridges.
const sourceDir='shared/jsruntime',providerFiles=(await readdir(resolve(root,sourceDir))).filter(n=>/\.(h|mm|js)$/.test(n));
const providerSources=await Promise.all(providerFiles.map(n=>readSource(sourceDir+'/'+n)));
const nativeProviders=providerSources.join('\n');
const gateSource=await readSource('shared/jsruntime/TLinkJSDeferredReadinessCore.h');
const gateBinding=await readSource('shared/jsruntime/TLinkJSDeferredReadinessBindings.h');
assert.match(nativeSource,/if\(NSDictionary \*closed=TLinkJSSDK::DeferredReadiness::closedFeature\(contracts\[i\]\.operation\)\)\{[\s\S]*?UIBatch::availability\(provider,contracts\[i\]\.operation\)==TLinkJSSDK::UIReady::Code::OK[\s\S]*?features\[name\]=closed;continue;/);
const uiForeground=await readSource('shared/jsruntime/TLinkJSUIForegroundDarwin.h');
assert.match(uiForeground,/op==Operation::UITap\|\|!authority\)return U::Code::Unsupported/);
assert.match(uiForeground,/fixed.scope=U::Scope::ForegroundProcess/);
assert.match(uiForeground,/NativeSource::policyAvailable\(\)/);
assert.match(uiForeground,/TLinkAXCopyFrontmostContext\(\)/);
assert.equal([...gateSource.matchAll(/TLINK_READINESS_GATE\(([A-Z]\w+),"/g)].length,8);
assert.match(gateBinding,/@"productionGateOpen":@NO[\s\S]*?@"noFallback":@YES/);
assert.match(gateBinding,/@"apiAvailable":@NO,@"backendAvailable":@NO,@"authorized":@NO/);
assert.doesNotMatch(gateBinding,/dispatch_|invoke[A-Z]|host\[/);
const supported=nativeSource.match(/NSSet \*supported=\[NSSet setWithArray:@\[([\s\S]*?)\]\];/);
assert.ok(supported,'explicit shared capability list remains identifiable');
assert.match(nativeSource,/BOOL touch=operation\(contracts\[i\]\.operation\);[\s\S]{0,220}BOOL available=touch\|\|\[supported containsObject:name\]/);
assert.match(nativeSource,/@\"provider_not_migrated\"/);
assert.match(nativeSource,/features\[@"runtime\.stop\.hard"\]=@\{@"apiAvailable":@NO,@"backendAvailable":@NO,@"authorized":@NO,[\s\S]{0,110}@"actual_runner_watchdog_not_qualified"/);
for(const {symbol,capability,readiness} of fixture.blocked){
  assert.ok(gateSource.includes('TLINK_READINESS_GATE('+symbol+',"'+readiness.contract+'","'+readiness.prerequisite+'",'),symbol+' exact readiness entry');
  assert.equal(readiness.productionGateOpen,false);assert.equal(readiness.controlledFixtureOnly,true);assert.equal(readiness.noFallback,true);assert.equal(readiness.deviceQualified,false);
  assert.ok(readiness.requiredProofs.length>=5&&readiness.requiredProofs.every(p=>gateSource.includes('"'+p+'"')));
  assert.ok(!supported[1].includes('@"'+capability+'"'),capability+' must not enter shared capability whitelist');
  if(!capability.startsWith("ui.")&&!capability.startsWith("wait.element")){
    assert.doesNotMatch(nativeProviders,new RegExp('Operation::'+symbol+'\\b'),symbol+' must not have SDK native route');
    assert.ok(!nativeSource.includes('@"'+capability+'"'),capability+' must not gain an ad hoc native feature override');
  }
}
const legacyForbidden=/(?:TLinkAXPrepare|TLinkAccessibilityTree|AXRuntime\.framework|_AXSApplicationAccessibilitySetEnabled|_AXSSetAutomationEnabled|__AXSetRequestingClient|_AXOverrideRequestingClientType|generalPasteboard|UIPasteboard|TLinkInvokeClipboardInfo|TLinkRunClipboardMetadata|TLinkJSNativeMethodClipboardInfo|TLinkSmartWaitPreludeSource|executeRawPayload)/;
// A single explicit stock-app diagnostic may borrow the already-loaded AX
// library. Remove only its exact NOLOAD path literal, not any symbols or calls;
// all other forbidden legacy entry points remain forbidden across all sources.
const probeFile='TLinkJSAXProbeBindings.h',probeSource=providerSources[providerFiles.indexOf(probeFile)];
const probeLoad='dlopen("/System/Library/PrivateFrameworks/AXRuntime.framework/AXRuntime",\n        RTLD_NOLOAD|RTLD_LAZY|RTLD_LOCAL)';
assert.ok(probeSource&&probeSource.split(probeLoad).length===2);
const commonFile='TLinkJSAXPublicControlBindings.h',commonSource=providerSources[providerFiles.indexOf(commonFile)];
const loadPattern=/dlopen\("\/System\/Library\/PrivateFrameworks\/AXRuntime\.framework\/AXRuntime",\s*RTLD_NOLOAD\|RTLD_LAZY\|RTLD_LOCAL\)/g;
assert.equal((commonSource.match(loadPattern)||[]).length,2);
assert.match(commonSource,/classifyToken\(token,fresh/);
assert.doesNotMatch(commonSource,/TLinkAXPrepare\(|TLinkAXFindElement\(|TLinkAXCopySnapshot\(/);
const auditedProviders=providerSources.map((source,i)=>providerFiles[i]===probeFile?source.replace(probeLoad,'NOLOAD_AX_ROOT_QUALIFICATION'):
  providerFiles[i]===commonFile?source.replace(loadPattern,'NOLOAD_AX_PUBLIC_CONTROLS'):source).join('\n');
assert.doesNotMatch(auditedProviders,legacyForbidden,'SDK v2 sources do not invoke legacy privileged providers or generic task tunnel');
assert.equal((probeSource.match(/reinterpret_cast<Copy>/g)||[]).length,1);
assert.match(probeSource,/uintptr_t\)3015/);
assert.doesNotMatch(probeSource,/CFArrayGet(?:Count|ValueAtIndex)|TLinkAXCopySnapshot|TLinkAXFindElement|TLinkAXElementAtPoint/);
assert.match(probeSource,/@"treeAuthorized":@NO/);
assert.match(probeSource,/@"elementMetadataRead":@NO/);
assert.match(nativeSource,/if\(!TLinkJSSDKPreflightWithTouch\(bundle\.manifest,[\s\S]*?context\.exception=[\s\S]*?return NO;[\s\S]*?host\[@\"readModule\"\]/);
assert.match(bootstrapSource,/var admission = requireCapabilities\(info\.manifest\.requiredCapabilities\);[\s\S]*?if \(!admission\.ok\) throw new Error[\s\S]*?var loader = moduleFactory/);

// Preserve the existing independent legacy contracts; they are not proof of
// typed v2 support. AX preparation would mutate flags/client identity.
const ax=await readSource('shared/TLinkAccessibilityTree.mm');
const prep=ax.slice(ax.indexOf('static BOOL TLinkAXPrepare(void)'),ax.indexOf('static NSDictionary *TLinkAXError'));
assert.match(prep,/enable\(YES\)/);assert.match(prep,/automation\(YES\)/);
assert.match(prep,/requestingClient\(2\)/);assert.match(prep,/overrideClient\(2\)/);
const clip=await readSource('shared/TLinkClipboardMetadataBindings.h'),clipNative=await readSource('shared/TLinkClipboardMetadataNative.h');
assert.match(clip,/@\"metadataReadSupported\":@NO[\s\S]*?@\"contentReadSupported\":@NO/);
assert.match(clip,/TLinkRunClipboardMetadata\(stop\)/);
assert.doesNotMatch(clip.replace(/^\s*\/\/.*$/gm,''),/generalPasteboard|TLinkClipboardMetadataDefaultBoard|Access::Allowed|clipboardd/,'legacy wrapper invokes no board acquisition');
assert.match(clipNative,/const TLinkClipboardMetadataPolicy &policy=\{\}/);
const {files:legacyFiles}=await collectJavaScriptConsumers();
assert.equal(legacyFiles.length,42);
assert.equal(legacyFiles.filter(p=>p.startsWith('test/fixtures/legacy-js-v1/rootfull/')).length,23);
assert.equal(legacyFiles.filter(p=>p.startsWith('test/fixtures/legacy-js-v1/trollstore/')).length,12);
assert.equal(legacyFiles.filter(p=>p.startsWith('test/fixtures/legacy-js-v1/testhost/')).length,7);
const oldCases=(await readdir(resolve(root,'test/fixtures/legacy-js-v1/testhost'))).filter(n=>n.endsWith('.js')).sort();
assert.deepEqual((await readdir(resolve(root,'test-host'))).filter(n=>n.endsWith('.js')),[],'Only current v2 lab scripts belong in active qualification paths');
assert.deepEqual(oldCases,['AppQueries.js','ClipboardInfo.js','DescribeScreen.js','DeviceSettings.js','ScreenGeometry.js','SmartWait.js','SystemStatus.js']);
const smart=await readSource('test/fixtures/legacy-js-v1/testhost/SmartWait.js'),oldClip=await readSource('test/fixtures/legacy-js-v1/testhost/ClipboardInfo.js');
for(const call of ['uiFind','tapElement','waitForElement','waitUntilElementGone'])assert.match(smart,new RegExp('device\\.'+call+'\\('));
assert.match(smart,/after\.generation === reset\.generation && after\.revision === reset\.revision/);
assert.match(oldClip,/metadataReadSupported !== false/);
assert.match(oldClip,/contentIncluded !== false/);
assert.match(oldClip,/representationKindsKnown !== false/);
assert.doesNotMatch(oldClip,/device\.(getClipboardText|pasteFromClipboard|setClipboardText|setClipboardImage)\(/);
for(const [platform,path] of Object.entries(bindingSources)){
  const legacy=extractBindings(platform,await readSource(path));
  assert.ok(legacy.includes('getClipboardText')&&legacy.includes('openUrl')&&legacy.includes('zoom'));
  if(platform==='helper')assert.ok(!legacy.includes('clipboardInfo')&&!legacy.includes('uiFind'));
  else assert.ok(legacy.includes('clipboardInfo')&&legacy.includes('uiFind')&&legacy.includes('tapElement'));
}

const blockedFeature=row=>({apiAvailable:false,backendAvailable:false,authorized:false,qualification:'not_run',
  reason:'provider_not_migrated',authorizationCode:'permission_denied',readiness:row.readiness});
const sharedFeature=()=>({apiAvailable:true,backendAvailable:true,authorized:true,qualification:'not_run',
  reason:'shared_runtime_component',authorizationCode:'permission_denied'});
const identities=[['rootfull','native'],['rootfull','helper'],['trollstore','native']];
function boot(platform,execution,required,optional){
  const context=vm.createContext({}),calls={reads:[],fallbacks:[],sleeps:[],clock:0};
  const info={apiVersion:2,engine:'JavaScriptCore',runtime:platform,execution,runId:'blocked-fixture',
    manifest:{name:'Blocked SDK fixture',runtime:'javascriptcore',apiVersion:2,entry:'main.js',coordinateSpace:'native-pixels',
      execution,profile:'rich',requiredCapabilities:required,optionalCapabilities:optional}};
  const features=Object.fromEntries([...fixture.base.map(n=>[n,sharedFeature()]),...fixture.blocked.map(row=>[row.capability,blockedFeature(row)])]);
  for(const row of wired)features[row.capability]={apiAvailable:true,backendAvailable:false,authorized:false,qualification:'not_run',
    reason:row.reasons[platform+'/'+execution],authorizationCode:'unsupported'};
  features[fixture.hardStop]={apiAvailable:false,backendAvailable:false,authorized:false,qualification:'not_run',reason:'actual_runner_watchdog_not_qualified'};
  const trap=name=>()=>{calls.fallbacks.push(name);throw new Error('Unexpected backend '+name);};
  const host={info,capabilities:{contractVersion:2,runtime:platform,execution,features},stopCode:()=>null,
    waitClock:()=>{++calls.clock;return {ok:true,code:'ok',value:100};},
    sleep:ms=>{calls.sleeps.push(ms);throw new Error('Unexpected wait retry');},
    readModule(path){calls.reads.push(path);const text={'main.js':main,'blocked.json':fixtureJSON}[path];
      return typeof text==='string'?{ok:true,id:path,source:text}:{ok:false,code:'not_found'};},
    touchOperations:[{id:10,name:'tap',capability:'touch.tap'}]};
  // Benign installed namespace hooks plus forbidden host-shaped hooks are
  // traps: no capability denial can reach them, even if a future adapter
  // accidentally tries to fall back. This is a controlled Node host, not iOS.
  for(const name of [...fixture.legacyAliases,'touch','appInfo','appRunning','screenCapture','frameClose','screenDescribe',
    'waitAppProbe','waitColorProbe','waitImageProbe','waitTextProbe','uiSnapshot','uiTap','waitElement','waitElementGone',
    'clipboardMetadata','storageRead','storageOpen','storageFileCall','storageCreate','storageRemove','feedbackToast',
    'feedbackAlert','feedbackDialog','appCanHandleURL','appOpen','touchZoom'])host[name]=trap(name);
  const args=vm.runInContext('(function(){var module={exports:{}};'+argumentSource+';return module.exports;})()',context);
  const factory=vm.runInContext(bootstrapSource,context),loader=vm.runInContext(moduleSource,context),
    wait=vm.runInContext(waitSource,context);
  const install=()=>factory(vm.runInContext('this',context),host,args,loader,{log:trap('log')},wait);
  return {context,calls,install};
}

let requiredRefusals=0,optionalRuns=0;
for(const [platform,execution] of identities){
  for(const required of [...requested.map(n=>[...fixture.base,n]),[...fixture.base,...requested],[...fixture.base,fixture.unknown]]){
    const f=boot(platform,execution,required,[]);
    assert.throws(()=>f.install(),/unsupported/);
    assert.deepEqual(f.calls.reads,[],'required refusal before module reader');
    assert.deepEqual(f.calls.fallbacks,[]);assert.deepEqual(f.calls.sleeps,[]);assert.equal(f.calls.clock,0);
    assert.equal(f.context.blockedProbeStarted,undefined);assert.equal(f.context.device,undefined);
    ++requiredRefusals;
  }
  for(const optional of [[],requested]){
    const f=boot(platform,execution,fixture.base,optional);const result=f.install().run();
    assert.deepEqual(Array.from(result.blocked),names);assert.equal(result.blockedCount,names.length);
    assert.equal(result.waitRefusals,requested.length);assert.equal(result.sharedWaitControl,true);assert.equal(result.hardStopBlocked,true);assert.deepEqual(Array.from(result.wiredUnavailable),wiredNames);assert.equal(result.componentOnly,true);
    assert.equal(result.device_verified,false);assert.equal(result.qualification_complete,false);
    for(const name of ['toast','alert','dialog'])assert.equal(typeof f.context.device.feedback[name],'function','installed '+name+' hook has typed API even when backend is unavailable');
    assert.equal(typeof f.context.device.app.open,'function','app.open wired but unavailable');
    assert.equal(typeof f.context.device.touch.zoom,'function','touch.zoom wired but unavailable');
    assert.equal(f.context.blockedProbeStarted,true);assert.deepEqual(f.calls.reads,['main.js','blocked.json']);
    assert.deepEqual(f.calls.sleeps,[]);assert.deepEqual(f.calls.fallbacks,[]);
    ++optionalRuns;
  }
}
assert.equal(requiredRefusals,51);assert.equal(optionalRuns,6);
console.log('S5i unavailable registry gates: '+requiredRefusals+' preflight refusals, '+optionalRuns+' optional/undeclared real shared bootstrap runs, '+(optionalRuns*requested.length)+' single wait refusals; no backend/fallback/module execution before refusal. Source/controlled Node only, Apple/device NOT RUN.');
