import assert from 'node:assert/strict';
import vm from 'node:vm';
import {readSource,root} from '../scripts/lib/js-sdk-v2-contract.mjs';
import {mkdtemp,rm,realpath} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {join,dirname,basename} from 'node:path';
import {spawnSync} from 'node:child_process';
const [args,bootstrap,loader,wait]=await Promise.all(['shared/jsruntime/TLinkJSArguments.js','shared/jsruntime/TLinkJSSDKBootstrap.js','shared/jsruntime/TLinkJSModuleLoader.js','shared/jsruntime/TLinkJSWait.js'].map(readSource));
const base='Examples-JavaScript-v2/FrontmostApp.tl/',manifest=JSON.parse(await readSource(base+'manifest.json')),source=await readSource(base+'main.js');
function boot(platform,{execution='native',required=manifest.requiredCapabilities,optional=[],denied=false,unsupported=false,unknown=false,changed=false}={}){
    const context=vm.createContext({}),prepare=vm.runInContext('(function(){var module={exports:{}};'+args+';return module.exports;})()',context);
    const factory=vm.runInContext(bootstrap,context),load=vm.runInContext(loader,context),waitFactory=vm.runInContext(wait,context),sourceName=platform==='rootfull'?'springboard_in_process':'sbs_direct_display_identifier';
    const available=execution==='native'&&!unsupported;
    const features={'module.require':{apiAvailable:true,backendAvailable:true,authorized:true},
        'app.frontmost':{apiAvailable:true,backendAvailable:available,authorized:available&&!denied&&[...required,...optional].includes('app.frontmost'),
            authorizationCode:denied?'license_required':'permission_denied',qualification:'not_run'}};
    let calls=0,reads=0,stopped=null;
    const host={info:{manifest:{...manifest,requiredCapabilities:required,optionalCapabilities:optional},runtime:platform,execution},capabilities:{features},stopCode:()=>stopped,
        readModule:path=>{reads++;return {ok:true,code:'ok',id:path,source};},
        appFrontmost:options=>{assert.equal(options.length,0);calls++;if(changed)return {ok:false,code:'context_changed',retryable:false};
            return {ok:true,code:'ok',value:{schema:'app_frontmost_v2',status:'partial',atomic:false,verified:false,deviceQualified:false,source:sourceName,
                bundleId:unknown?null:'test.foreground',state:unknown?'unknown':'foreground_observed',consistency:unknown?'unknown':'endpoint_samples_equal_unverified',
                startedMonoMs:10,firstObservedMonoMs:11,observedMonoMs:12,completedMonoMs:13}};}};
    return {context,install:()=>factory(context,host,prepare,load,{},waitFactory),stop:code=>{stopped=code;},stats:()=>({calls,reads})};
}
for(const platform of ['rootfull','trollstore']){
    let b=boot(platform);const observed=b.install().run();assert(observed.ok&&observed.value.bundleId==='test.foreground'&&!observed.value.atomic&&!observed.value.deviceQualified&&b.stats().calls===1);
    for(const key of ['pid','path','raw','name','frame','pixels'])assert.equal(observed.value[key],undefined,key);
    const d=b.context.device;assert(Object.isFrozen(d.app));let getters=0;const count=b.stats().calls;
    for(const arg of [undefined,null,[],{},'test.app',{get bundleId(){getters++;return 'test.app';}}])assert.equal(d.app.frontmost(arg).code,'invalid_argument');
    assert.equal(d.app.frontmost({},{}).code,'invalid_argument');assert.equal(getters,0);assert.equal(b.stats().calls,count);
    b.stop('cancelled');assert.equal(d.app.frontmost().code,'cancelled');assert.equal(b.stats().calls,count);
    b=boot(platform,{unknown:true});const absent=b.install().run();assert(absent.ok&&absent.value.bundleId===null&&absent.value.state==='unknown');
    b=boot(platform,{changed:true});assert.equal(b.install().run().code,'context_changed');
    b=boot(platform,{required:['module.require'],optional:['app.frontmost']});assert(b.install().run().ok);
    b=boot(platform,{required:['module.require']});assert.equal(b.install().run().code,'permission_denied');assert.equal(b.stats().calls,0);
    b=boot(platform,{denied:true});assert.throws(()=>b.install(),/license_required/);assert.equal(b.stats().reads,0);
    b=boot(platform,{unsupported:true});assert.throws(()=>b.install(),/unsupported/);assert.equal(b.stats().reads,0);
}
const helper=boot('rootfull',{execution:'helper'});assert.throws(()=>helper.install(),/unsupported/);assert.equal(helper.stats().reads,0);
const [core,binding,native,provider,rootReg,trollReg]=await Promise.all(['shared/jsruntime/TLinkJSAppCore.h','shared/jsruntime/TLinkJSAppBindings.h','shared/jsruntime/TLinkJSSDKBootstrap.mm','shared/jsruntime/TLinkJSAppFrontmostDarwin.h','pccontrol/jsruntime/TLinkAppQueriesRoot.inc','stream-app/streamd/TLinkAppQueriesTroll.inc'].map(readSource));
assert.match(core,/Operation::AppFrontmost[\s\S]*frontmost\(first,stopped\)[\s\S]*frontmost\(last,stopped\)[\s\S]*equalFrontmost/);
assert.match(binding,/invokeFrontmost[\s\S]*frontmostUnderBinding[\s\S]*app_frontmost_v2[\s\S]*1024/);
assert.match(native,/host\[@"appFrontmost"\][\s\S]*app.frontmost[\s\S]*invokeFrontmost/);
assert.match(rootReg,/TLinkRootfullLicenseTaskAllowed\(34/);assert.match(trollReg,/TLinkLicenseFeatureAllowed\(@"automation"/);
assert.match(provider,/_accessibilityFrontMostApplication[\s\S]*bundleIdentifier[\s\S]*SBSCopyFrontmostApplicationDisplayIdentifier/);
assert(!/TLinkRememberFrontmost|TLinkHandleFrontmostAppId|TLinkFBSCurrentFrontmostBundleId|TLinkResolvePidForBundleId|executeRawPayload|SBSLaunchApplicationWithIdentifier|proc_pidpath|objc_msgSend.*launch/.test(provider));
assert.match(provider,/dispatch_async\(dispatch_get_main_queue\(\),read\)/);
assert.match(provider,/abandoned\.store/);assert.match(provider,/milliseconds\(500\)/);
assert.doesNotMatch(provider,/TLinkNativeDispatchSync\(/);
if(process.platform==='darwin'){
    const temp=await mkdtemp(join(tmpdir(),'ptios-frontmost-bounded-'));
    try{
        const binary=join(temp,'frontmost-darwin');
        let r=spawnSync('xcrun',['clang++','-std=c++14','-fobjc-arc','-fobjc-arc-exceptions','-Wall','-Wextra','-Werror',
            '-Wno-nullability-completeness','-fsanitize=address,undefined','-fno-omit-frame-pointer','-framework','Foundation','-framework','CoreFoundation',
            join(root,'test/js-sdk-v2-frontmost-darwin-test.mm'),'-o',binary],{cwd:root,encoding:'utf8',timeout:120000});
        assert.equal(r.status,0,(r.stdout||'')+(r.stderr||'')+(r.error?.message||''));
        r=spawnSync(binary,[],{cwd:root,encoding:'utf8',timeout:20000});
        assert.equal(r.status,0,(r.stdout||'')+(r.stderr||''));process.stdout.write(r.stdout);
    }finally{assert.equal(await realpath(dirname(temp)),await realpath(tmpdir()));assert.ok(basename(temp).startsWith('ptios-frontmost-bounded-'));await rm(temp,{recursive:true,force:true});}
}
console.log('SDK v2 app.frontmost noargs, explicit manifest, shared example, partial direct source, helper/permission/unknown/context guards PASS.');
