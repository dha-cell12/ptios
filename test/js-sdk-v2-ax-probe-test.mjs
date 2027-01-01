import assert from 'node:assert/strict';
import vm from 'node:vm';
import {readSource} from '../scripts/lib/js-sdk-v2-contract.mjs';
const [args,boot,loader,wait]=await Promise.all(['TLinkJSArguments.js','TLinkJSSDKBootstrap.js','TLinkJSModuleLoader.js','TLinkJSWait.js'].map(x=>readSource('shared/jsruntime/'+x)));
const caps=['runtime.capabilities','app.frontmost','app.state'];
function setup({omitted,denied,backend=true,stop=null}={}){
    const context=vm.createContext({}),calls=[],state={stop:null};
    const prepare=vm.runInContext('(function(){var module={exports:{}};'+args+';return module.exports;})()',context);
    const host={info:{runtime:'rootfull',execution:'native',manifest:{entry:'main.js',requiredCapabilities:[],optionalCapabilities:caps.filter(c=>c!==omitted)}},
       capabilities:{features:Object.fromEntries(caps.map(c=>[c,{apiAvailable:true,backendAvailable:true,authorized:c!==denied,authorizationCode:'permission_denied'}]))},
       stopCode:()=>state.stop,readModule:()=>({ok:true,id:'main.js',source:'module.exports=true;'})};
    if(backend)host.axRootProbe=target=>{calls.push(target);return {ok:true,value:{status:'root_elements_observed',treeAuthorized:false,nativeEvidence:{step:'complete',timeoutCode:0,rootCode:0,applicationAccessibilityEnabled:null,automationEnabled:false,switchesReadOnly:true}}};};
    vm.runInContext(boot,context)(context,host,prepare,vm.runInContext(loader,context),{},vm.runInContext(wait,context));
    state.stop=stop;
    return {runtime:context.device.runtime,calls,device:context.device};
}
const r=setup();
assert(r.runtime.capabilities().ok);assert.equal(r.calls.length,0);
const evaluated=r.runtime.probeAccessibility('com.apple.calculator');assert(evaluated.ok);assert.equal(evaluated.value.treeAuthorized,false);assert.equal(evaluated.value.nativeEvidence.rootCode,0);assert.equal(evaluated.value.nativeEvidence.applicationAccessibilityEnabled,null);
assert(r.runtime.probeAccessibility('com.apple.mobiletimer').ok);
assert.equal(r.device.ui,undefined);assert.deepEqual(r.calls,['com.apple.calculator','com.apple.mobiletimer']);
for(const invalid of [undefined,'com.apple.Preferences','com.apple.springboard',{},null]){
    assert.equal(r.runtime.probeAccessibility(invalid).code,'invalid_argument');
}
assert.equal(r.runtime.probeAccessibility('com.apple.calculator',{}).code,'invalid_argument');
assert.equal(r.calls.length,2);
for(const name of caps){
    for(const opts of [{omitted:name},{denied:name}]){
        const x=setup(opts);assert.equal(x.runtime.probeAccessibility('com.apple.calculator').code,'permission_denied');assert.equal(x.calls.length,0);
    }
}
const stopped=setup({stop:'cancelled'});assert.equal(stopped.runtime.probeAccessibility('com.apple.calculator').code,'cancelled');assert.equal(stopped.calls.length,0);
assert.equal(setup({backend:false}).runtime.probeAccessibility,undefined);
const native=await readSource('shared/jsruntime/TLinkJSAXProbeBindings.h');
assert.match(native,/RTLD_NOLOAD/);assert.doesNotMatch(native,/TLinkAXPrepare|_AXSSetAutomationEnabled|AXOverrideRequestingClientType|AXSetRequestingClient/);
assert.equal((native.match(/reinterpret_cast<Copy>/g)||[]).length,1);assert.match(native,/uintptr_t\)3015/);
assert.doesNotMatch(native,/CFArrayGet(?:Count|ValueAtIndex)|TLinkAXCopySnapshot|TLinkAXFindElement|TLinkAXElementAtPoint/);
assert.match(native,/@"treeAuthorized":@NO/);assert.match(native,/@"elementMetadataRead":@NO/);
// Actual Foundation/bootstrap wiring must preserve the cheap provider poll,
// full authority around AX request, and final publication recheck.
assert.match(native,/Guard guard\(stop,authority\)/);
assert.match(native,/provider->state\(id,poll\)/);
assert.equal((native.match(/provider->frontmost\(poll\)/g)||[]).length,2);
assert.match(native,/requestRoot\(id,checkpoint\)/);
assert.match(native,/published=guard\.checkpoint\(\)/);
assert.match(native,/reply\[@"phase"\]/);
const objc=await readSource('shared/jsruntime/TLinkJSSDKBootstrap.mm');
assert.match(objc,/AXProbe::invoke\(\[bundleId toString\],appProvider,\[pollStop\]\{/);
assert.match(objc,/\},\[appProvider\]\{\s*using namespace TLinkJSSDK;\s*const auto state=App::observationAvailability\(appProvider,Operation::AppState\)/);
assert.match(native,/dlopen\("\/usr\/lib\/libAccessibility\.dylib",RTLD_NOLOAD\|RTLD_LAZY\|RTLD_LOCAL\)/);
assert.match(native,/read\("_AXSApplicationAccessibilityEnabled"\)/);
assert.match(native,/read\("_AXSAutomationEnabled"\)/);
assert.doesNotMatch(native,/_AXSApplicationAccessibilitySetEnabled|_AXSSetAutomationEnabled/);
assert.match(native,/return readOnce\(report,valid/);
assert.match(native,/@\"timeoutCode\":result\.native\.timeoutAttempted/);
assert.match(native,/@\"rootCode\":result\.native\.copyAttempted/);
assert.match(native,/@\"switchesReadOnly\":@YES/);
console.log('AX probe JS: explicit capabilities, stock target, no implicit work or UI gate promotion PASS.');
