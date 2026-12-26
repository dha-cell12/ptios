import assert from 'node:assert/strict';
import {mkdtemp,readFile,rm,mkdir} from 'node:fs/promises';
import {join,resolve,dirname,basename} from 'node:path';
import {tmpdir} from 'node:os';
import {fileURLToPath} from 'node:url';
import {performance} from 'node:perf_hooks';
import {discoverAppleChecks,runDiagnosticBatch,diagnosticSummary,writeDiagnosticSummary} from '../scripts/lib/apple-native-diagnostics.mjs';

const root=resolve(dirname(fileURLToPath(import.meta.url)),'..');
const plan=await discoverAppleChecks(root);
const names=plan.checks.map(x=>x.name);
assert.equal(new Set(names).size,names.length);assert.equal(plan.unsupported.length,0);assert.ok(plan.checks.every(c=>!c.discoveryIssue));
for(const name of ['check-setting-mutation-safety.mjs','check-device-settings-safety.mjs','check-screen-geometry-safety.mjs','check-diagnostic-log-query-safety.mjs','check-diagnostic-log-stream-safety.mjs','check-clipboard-metadata-safety.mjs','check-testhost-qualification.mjs'])assert.ok(names.includes(name),name);
assert.ok(!names.includes('check-license-public-key.mjs'),'external endpoint/public-key arguments are not part of this batch');
assert.equal(plan.checks.find(c=>c.name==='check-clipboard-metadata-safety.mjs').args.at(-1),'--require-apple');
const workflow=(await readFile(join(root,'.github/workflows/stream-app.yml'),'utf8')).replaceAll('\r\n','\n');
const collect=workflow.slice(workflow.indexOf('      - name: Collect Apple checker failures after validation fails'),workflow.indexOf('      - name: Write Apple diagnostic summary'));
assert.ok(collect.includes("if: ${{ failure() && steps.streamcontrol_validation.outcome == 'failure' && vars.PTIOS_APPLE_NATIVE_DIAGNOSTICS != 'false' }}"));
assert.match(collect,/timeout-minutes: 25/);assert.match(collect,/--timeout-seconds 360 --total-timeout-seconds 1200/);
assert.doesNotMatch(collect,/continue-on-error/);assert.match(workflow,/\n  build:\n    needs: validate/);
const collects=(failed,sanity,value='')=>failed&&sanity==='failure'&&value.toLowerCase()!=='false';
assert.equal(collects(true,'failure'),true);assert.equal(collects(true,'failure','true'),true);
assert.equal(collects(true,'failure','false'),false);assert.equal(collects(true,'failure','FALSE'),false);
assert.equal(collects(false,'success'),false);assert.equal(collects(true,'skipped'),false);assert.equal(collects(false,'failure'),false);
const tempRoot=resolve(tmpdir()),out=await mkdtemp(join(tempRoot,'ptios-diagnostics-runner-test-'));
try{
 const logs=join(out,'logs');await mkdir(logs);
 const task=(name,code,appleExpected=false)=>({name,args:['-e',code],appleExpected});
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
 console.log(`Apple diagnostic runner unit cases passed: ${names.length} declared checker names, continuation after failure, individual/overall time budgets, skip/launch errors, default-on-failure/opt-out, logs and aggregate exit. Synthetic runner test only; no Apple checker executed.`);
}finally{assert.equal(dirname(out),tempRoot);assert.ok(basename(out).startsWith('ptios-diagnostics-runner-test-'));await rm(out,{recursive:true,force:true,maxRetries:5,retryDelay:100});}
