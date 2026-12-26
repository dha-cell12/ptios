import assert from 'node:assert/strict';
import {mkdtemp,readFile,rm,mkdir} from 'node:fs/promises';
import {join,resolve,dirname,basename} from 'node:path';
import {tmpdir} from 'node:os';
import {fileURLToPath} from 'node:url';
import {performance} from 'node:perf_hooks';
import {discoverAppleChecks,prepareAppleDiagnosticHost,runDiagnosticBatch,diagnosticSummary,writeDiagnosticSummary} from '../scripts/lib/apple-native-diagnostics.mjs';

const root=resolve(dirname(fileURLToPath(import.meta.url)),'..');
const plan=await discoverAppleChecks(root);
const names=plan.checks.map(x=>x.name);
assert.equal(new Set(names).size,names.length);assert.equal(plan.unsupported.length,0);assert.ok(plan.checks.every(c=>!c.discoveryIssue));
for(const name of ['check-setting-mutation-safety.mjs','check-device-settings-safety.mjs','check-screen-geometry-safety.mjs','check-diagnostic-log-query-safety.mjs','check-diagnostic-log-stream-safety.mjs','check-clipboard-metadata-safety.mjs','check-testhost-qualification.mjs','check-managed-service-diagnostics-safety.mjs','check-project-diagnostics-safety.mjs'])assert.ok(names.includes(name),name);
assert.ok(!names.includes('check-license-public-key.mjs'),'external endpoint/public-key arguments are not part of this batch');
assert.equal(plan.checks.find(c=>c.name==='check-clipboard-metadata-safety.mjs').args.at(-1),'--require-apple');
assert.equal(plan.checks.find(c=>c.name==='check-js-sdk-runtime.mjs').args.at(-1),'--require-apple');
assert.ok(names.includes('check-js-sdk-contract.mjs'));
const workflow=(await readFile(join(root,'.github/workflows/stream-app.yml'),'utf8')).replaceAll('\r\n','\n');
const collect=workflow.slice(workflow.indexOf('      - name: Collect Apple checker failures after validation fails'),workflow.indexOf('      - name: Write Apple diagnostic summary'));
assert.ok(collect.includes("if: ${{ failure() && (steps.streamcontrol_validation.outcome == 'failure' || steps.sdk_v2_validation.outcome == 'failure') && vars.PTIOS_APPLE_NATIVE_DIAGNOSTICS != 'false' }}"));
assert.match(collect,/timeout-minutes: 25/);assert.match(collect,/--timeout-seconds 360 --total-timeout-seconds 1200/);
assert.doesNotMatch(collect,/continue-on-error/);assert.match(workflow,/\n  build:\n    needs: validate/);
const collects=(failed,sanity,value='',sdk='success')=>failed&&(sanity==='failure'||sdk==='failure')&&value.toLowerCase()!=='false';
assert.equal(collects(true,'skipped','','failure'),true);assert.equal(collects(true,'skipped','false','failure'),false);
assert.equal(collects(true,'failure'),true);assert.equal(collects(true,'failure','true'),true);
assert.equal(collects(true,'failure','false'),false);assert.equal(collects(true,'failure','FALSE'),false);
assert.equal(collects(false,'success'),false);assert.equal(collects(true,'skipped'),false);assert.equal(collects(false,'failure'),false);
// Exercise the actual preflight orchestrator with a recorded command double.
// No fake macOS PASS: this test runs on Windows/Linux too and the real entry
// point remains Darwin-only, with both compile-and-execute probes mandatory.
const syntheticSDK='/Applications/Xcode Test.app/Contents/Developer/Platforms/MacOSX.platform/Developer/SDKs/MacOSX26.5.sdk';
const syntheticCompiler='/Applications/Xcode Test.app/Contents/Developer/Toolchains/XcodeDefault.xctoolchain/usr/bin/clang++';
const syntheticProbe='/tmp/ptios-sdk-probe';
const syntheticBase={...process.env,SDKROOT:'/wrong/iPhoneOS.sdk',IPHONEOS_DEPLOYMENT_TARGET:'17.0',
 TVOS_DEPLOYMENT_TARGET:'17.0',WATCHOS_DEPLOYMENT_TARGET:'10.0',MACOSX_DEPLOYMENT_TARGET:'13.0'};
const calls=[];
const commandDouble=(name,args,input,env)=>{
 calls.push({name,args:[...args],input,env:{...env}});
 if(name==='git')return args[0]==='rev-parse'?'synthetic-head':'';
 if(name==='sw_vers')return 'synthetic macOS';
 if(name==='xcrun'){
  assert.equal(args[0],'--sdk');assert.equal(args[1],'macosx');
  assert.equal(env.SDKROOT,undefined);assert.equal(env.IPHONEOS_DEPLOYMENT_TARGET,undefined);
  if(args[2]==='--show-sdk-version')return '26.5';
  if(args[2]==='--show-sdk-path')return syntheticSDK;
  if(args[2]==='--find'&&args[3]==='clang++')return syntheticCompiler;
 }
 if(name===syntheticCompiler)return args[0]==='--version'?'synthetic clang':'';
 if(name==='python3')return 'synthetic Python';
 if(name===syntheticProbe)return '';
 throw new Error('Unexpected preflight command '+name);
};
const platformMetadata={};
const sdkEnv=prepareAppleDiagnosticHost({command:commandDouble,probe:syntheticProbe,metadata:platformMetadata,baseEnv:syntheticBase});
assert.equal(platformMetadata.sdkPath,syntheticSDK);assert.equal(platformMetadata.compiler,syntheticCompiler);
assert.equal(sdkEnv.SDKROOT,syntheticSDK);assert.equal(sdkEnv.CXX,syntheticCompiler);
assert.equal(sdkEnv.IPHONEOS_DEPLOYMENT_TARGET,undefined);assert.equal(sdkEnv.TVOS_DEPLOYMENT_TARGET,undefined);
assert.equal(sdkEnv.WATCHOS_DEPLOYMENT_TARGET,undefined);assert.equal(sdkEnv.MACOSX_DEPLOYMENT_TARGET,'13.0');
assert.equal(syntheticBase.SDKROOT,'/wrong/iPhoneOS.sdk','input environment not mutated');
assert.equal(calls.filter(c=>c.name==='xcrun').length,3);
const compilations=calls.filter(c=>c.name===syntheticCompiler&&c.args.includes('-framework'));
assert.equal(compilations.length,2);
assert.deepEqual(compilations[0].args.slice(0,2),['-isysroot',syntheticSDK]);
assert.deepEqual(compilations[0].args.slice(2),compilations[1].args);
assert.ok(!compilations[1].args.includes('-isysroot'));
for(const c of compilations){
 assert.equal(c.env.SDKROOT,syntheticSDK);assert.equal(c.env.CXX,syntheticCompiler);
 assert.ok(c.args.includes('-fobjc-arc')&&c.args.includes('-fsanitize=address,undefined'));
 assert.ok(c.args.includes('Foundation')&&c.args.includes('JavaScriptCore'));
 assert.match(c.input,/Foundation\/Foundation.h/);assert.match(c.input,/JavaScriptCore\/JavaScriptCore.h/);assert.match(c.input,/evaluateScript/);
}
assert.equal(calls.filter(c=>c.name===syntheticProbe).length,2);
for(const c of calls.filter(c=>c.name===syntheticProbe))assert.equal(c.env.SDKROOT,syntheticSDK);
assert.deepEqual(calls.slice(-4).map(c=>c.name),[syntheticCompiler,syntheticProbe,syntheticCompiler,syntheticProbe]);
let executedAfterFailure=false;
assert.throws(()=>prepareAppleDiagnosticHost({probe:syntheticProbe,metadata:{},baseEnv:syntheticBase,
 command(name,args,input,env){
  if(name===syntheticCompiler&&args.includes('-isysroot'))throw new Error('synthetic SDK compile failed');
  if(name===syntheticProbe)executedAfterFailure=true;
  return commandDouble(name,args,input,env);
 }}),/synthetic SDK compile failed/);
assert.equal(executedAfterFailure,false);
const tempRoot=resolve(tmpdir()),out=await mkdtemp(join(tempRoot,'ptios-diagnostics-runner-test-'));
try{
 const logs=join(out,'logs');await mkdir(logs);
 const task=(name,code,appleExpected=false)=>({name,args:['-e',code],appleExpected});
 // Spawn a real process through the same batch runner to prove the selected
 // SDK/CXX environment (including removal of a stale iOS target) is forwarded.
 const sdkChild=await runDiagnosticBatch([task('sdk-env',`if(process.env.SDKROOT!==${JSON.stringify(syntheticSDK)}||process.env.CXX!==${JSON.stringify(syntheticCompiler)}||process.env.IPHONEOS_DEPLOYMENT_TARGET)process.exit(9);console.log("selected SDK forwarded");`)],
  {directory:logs,cwd:root,env:sdkEnv,jobs:1,timeoutMs:2500});
 assert.equal(sdkChild[0].status,'OK');assert.match(await readFile(join(logs,'sdk-env.log'),'utf8'),/selected SDK forwarded/);
 const tasks=[task('good','console.log("synthetic success")'),task('bad','console.error("synthetic failure");process.exit(7)'),
  task('slow','setInterval(()=>{},1000)'),task('host-skip','console.log("Apple native Foundation NOT RUN on this host")',true),
  {name:'missing-tool',command:join(out,'does-not-exist'),args:[]},task('last','console.log("ran after failures")')];
 const results=await runDiagnosticBatch(tasks,{directory:logs,cwd:root,env:process.env,jobs:2,timeoutMs:2500});
 assert.deepEqual(results.map(r=>r.status),['OK','FAIL','TIMEOUT','NOT_RUN','NOT_RUN','OK']);assert.equal(results[1].code,7);
 const result=diagnosticSummary(results);assert.equal(result.exitCode,1);assert.deepEqual(result.counts,{OK:2,FAIL:1,TIMEOUT:1,NOT_RUN:2});
 assert.equal(diagnosticSummary([results[0]]).exitCode,0);assert.equal(diagnosticSummary([]).exitCode,1);
 assert.match(await readFile(join(logs,'last.log'),'utf8'),/ran after failures/);
 await writeDiagnosticSummary(out,{sha:'synthetic',dirty:false},results);
 assert.match(await readFile(join(out,'summary.md'),'utf8'),/TIMEOUT: 1; NOT RUN: 2/);
 assert.equal(JSON.parse(await readFile(join(out,'summary.json'),'utf8')).exitCode,1);
 const overallLogs=join(out,'overall');await mkdir(overallLogs);
 const bounded=await runDiagnosticBatch([task('overall-slow','setInterval(()=>{},1000)'),task('unstarted','console.log("must not run")')],
  {directory:overallLogs,cwd:root,env:process.env,jobs:1,timeoutMs:5000,deadlineMs:performance.now()+1000});
 assert.deepEqual(bounded.map(r=>r.status),['TIMEOUT','NOT_RUN']);
 assert.match(bounded[0].reason,/overall diagnostic/);assert.match(bounded[1].reason,/before checker start/);
 assert.equal(bounded[1].log,undefined);assert.equal(diagnosticSummary(bounded).exitCode,1);
 await writeDiagnosticSummary(overallLogs,{sha:'synthetic-total',dirty:false},bounded);
 assert.equal(JSON.parse(await readFile(join(overallLogs,'summary.json'),'utf8')).counts.NOT_RUN,1);
 console.log(`Apple diagnostic runner unit cases passed: ${names.length} declared checker names, explicit/SDKROOT-only preflight command and environment propagation, continuation after failure, individual/overall time budgets, skip/launch errors, default-on-failure/opt-out, logs and aggregate exit. Synthetic runner test only; no Apple checker executed.`);
}finally{assert.equal(dirname(out),tempRoot);assert.ok(basename(out).startsWith('ptios-diagnostics-runner-test-'));await rm(out,{recursive:true,force:true,maxRetries:5,retryDelay:100});}
