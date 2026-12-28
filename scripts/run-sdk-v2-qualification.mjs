import assert from 'node:assert/strict';
import {mkdir,lstat,realpath,writeFile} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {basename,dirname,join,relative,resolve,sep} from 'node:path';
import {root} from './lib/js-sdk-v2-contract.mjs';
import {checkoutSnapshot} from './lib/js-sdk-v2-qualification-preflight.mjs';
import {readBounded,strictJSON} from './lib/testhost-sdk-v2-observation-source.mjs';
import {discoverAppleChecks,runDiagnosticBatch,diagnosticSummary} from './lib/apple-native-diagnostics.mjs';
import {createPlan,resultTemplate,reviewResults,renderChecklist} from './lib/sdk-v2-qualification.mjs';

const usage='--phase plan|pc|apple|review [--out NEW_DIRECTORY] [--jobs 1..4] [--timeout-seconds 60..1800] [--plan PLAN_JSON --results RESULTS_JSON]';
const options={phase:null,out:null,jobs:2,timeout:360,plan:null,results:null},seen=new Set();
try{
  const args=process.argv.slice(2);
  for(let i=0;i<args.length;i+=2){
    const flag=args[i],value=args[i+1];assert.ok(value&&!seen.has(flag),'Missing/duplicate option');seen.add(flag);
    if(flag==='--phase')options.phase=value;
    else if(flag==='--out')options.out=resolve(value);
    else if(flag==='--jobs'){assert.match(value,/^[1-4]$/);options.jobs=Number(value);}
    else if(flag==='--timeout-seconds'){assert.match(value,/^[1-9][0-9]*$/);options.timeout=Number(value);assert.ok(options.timeout>=60&&options.timeout<=1800);}
    else if(flag==='--plan')options.plan=resolve(value);
    else if(flag==='--results')options.results=resolve(value);
    else throw Error('Unknown option');
  }
  assert.ok(['plan','pc','apple','review'].includes(options.phase),'Select a phase');
  assert.ok(options.phase==='review'?options.plan&&options.results:!options.plan&&!options.results,'Review requires plan/results only');
  const candidate=await checkoutSnapshot(root);
  const plan=await createPlan(candidate);
  const output=options.out||join(tmpdir(),'ptios-sdk-v2-qualification-'+Date.now()+'-'+process.pid);
  const parent=dirname(output),info=await lstat(parent);assert.ok(info.isDirectory()&&!info.isSymbolicLink(),'Real existing output parent required');
  const destination=join(await realpath(parent),basename(output));
  const rel=relative(root,destination);assert.ok(rel==='..'||rel.startsWith('..'+sep)||resolve(destination).split(sep)[0]!==resolve(root).split(sep)[0],
    'Write reports outside the source checkout to preserve candidate identity');
  await mkdir(destination,{mode:0o700}); // Exclusive; never replace/merge prior reports.
  const save=(name,value)=>writeFile(join(destination,name),JSON.stringify(value,null,2)+'\n',{flag:'wx',mode:0o600});
  await save('test-plan.json',plan);await save('device-results.template.json',resultTemplate(plan));
  await writeFile(join(destination,'checklist.md'),renderChecklist(plan),{flag:'wx',mode:0o600});
  let report;
  if(options.phase==='review'){
    const supplied=strictJSON(await readBounded(options.plan,2*1024*1024));
    assert.ok(supplied.planSHA256===plan.planSHA256,'Plan differs from the current candidate/source matrix');
    report=reviewResults(supplied,strictJSON(await readBounded(options.results,2*1024*1024)));
    process.exitCode=report.status==='OPERATOR_EVIDENCE_COMPLETE'?0:report.status==='FAIL'?1:2;
  }else if(options.phase==='plan'){
    report={phase:'plan',status:'PLANNED',candidateSHA:plan.candidate.head,sourceDirty:plan.candidate.dirty,
      examples:33,artifacts:8,deviceCases:plan.cases.length,deviceQualified:false};
  }else if(options.phase==='apple'&&process.platform!=='darwin'){
    report={phase:'apple',status:'BLOCKED_ENV',reason:'macOS/Xcode/Foundation/JavaScriptCore required',deviceQualified:false};process.exitCode=2;
  }else{
    const logs=join(destination,'logs');await mkdir(logs);
    let tasks;
    if(options.phase==='apple')tasks=[{name:'apple-native-diagnostics',args:[join(root,'scripts/run-apple-native-diagnostics.mjs'),
      '--jobs',String(options.jobs),'--timeout-seconds',String(options.timeout),'--out',join(destination,'apple-native')]}];
    else {
      const discovered=await discoverAppleChecks(root);assert.equal(discovered.unsupported.length,0,'Unreviewed checker declaration');
      tasks=discovered.checks.map(c=>({...c,appleExpected:false,args:[join(root,'scripts',c.name),
        ...(c.name==='check-js-sdk-runtime.mjs'?['--require-native']:[])]}));
    }
    const results=await runDiagnosticBatch(tasks,{directory:logs,cwd:root,env:process.env,jobs:options.jobs,
      timeoutMs:options.phase==='apple'?21600000:options.timeout*1000,report:console.log});
    const summary=diagnosticSummary(results),after=await checkoutSnapshot(root);
    const stable=after.head===candidate.head&&after.dirty===candidate.dirty&&after.statusSHA256===candidate.statusSHA256&&
      after.indexFlagsSHA256===candidate.indexFlagsSHA256&&!after.indexHiddenFlags;
    report={phase:options.phase,status:summary.exitCode===0&&stable?'PASS':'FAIL',candidateSHA:candidate.head,
      sourceDirty:candidate.dirty,checkoutMetadataStable:stable,candidateStable:stable&&!candidate.dirty,...summary,results,deviceQualified:false,
      packageBuilds:'NOT_RUN',realRunnerSmoke:'NOT_RUN',deviceGroundTruth:'NOT_RUN',soak:'NOT_RUN'};
    process.exitCode=report.status==='PASS'?0:1;
  }
  await save('summary.json',report);
  console.log(JSON.stringify({reportDirectory:destination,...report,results:report.results?report.results.length:undefined}));
}catch(error){
  console.error('SDK v2 qualification refused: '+String(error.message).split('\n')[0]+'; usage: '+usage);process.exitCode=1;
}
