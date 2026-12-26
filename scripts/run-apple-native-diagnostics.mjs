import assert from 'node:assert/strict';
import {mkdir,writeFile,unlink,readFile} from 'node:fs/promises';
import {join,resolve,dirname} from 'node:path';
import {tmpdir} from 'node:os';
import {fileURLToPath} from 'node:url';
import {spawnSync} from 'node:child_process';
import {performance} from 'node:perf_hooks';
import {discoverAppleChecks,runDiagnosticBatch,writeDiagnosticSummary} from './lib/apple-native-diagnostics.mjs';

const root=resolve(dirname(fileURLToPath(import.meta.url)),'..');
const started=performance.now(),args=process.argv.slice(2),options={jobs:2,timeoutSeconds:360,totalTimeoutSeconds:null,out:null};
const manifest=await discoverAppleChecks(root);
if(args.length===1&&args[0]==='--list'){
 for(const c of manifest.checks)console.log(`${c.name}\t${c.discoveryIssue?'NOT RUN: '+c.discoveryIssue:c.appleExpected?'APPLE PATH':'PORTABLE/STATIC'}\t${c.origins.join(',')}`);
 console.log(`Discovered ${manifest.checks.length} independent checkers; unsupported declarations: ${manifest.unsupported.length}. No checker was executed.`);
 if(manifest.unsupported.length||manifest.checks.some(c=>c.discoveryIssue))process.exitCode=1;
}else{
 for(let i=0;i<args.length;++i){
  const flag=args[i],value=args[++i];assert.ok(value,`Missing value for ${flag}`);
  if(flag==='--jobs'){options.jobs=Number(value);assert.ok(Number.isInteger(options.jobs)&&options.jobs>=1&&options.jobs<=4);}
  else if(flag==='--timeout-seconds'){options.timeoutSeconds=Number(value);assert.ok(Number.isInteger(options.timeoutSeconds)&&options.timeoutSeconds>=60&&options.timeoutSeconds<=1800);}
  else if(flag==='--total-timeout-seconds'){assert.equal(options.totalTimeoutSeconds,null);options.totalTimeoutSeconds=Number(value);assert.ok(Number.isInteger(options.totalTimeoutSeconds)&&options.totalTimeoutSeconds>=60&&options.totalTimeoutSeconds<=21600);}
  else if(flag==='--out'){assert.equal(options.out,null);options.out=resolve(value);}
  else throw new Error('Usage: --list or [--jobs 1..4] [--timeout-seconds 60..1800] [--total-timeout-seconds 60..21600] [--out new-directory]');
 }
 if(process.platform!=='darwin'){
  console.error('Apple checker diagnostics NOT RUN: macOS/Xcode is required; refusing portable-only success.');
  process.exitCode=1;
 }else{
  const out=options.out||join(tmpdir(),`ptios-apple-native-diagnostics-${Date.now()}-${process.pid}`);
  await mkdir(out); // Never overwrite an existing diagnostic directory.
  const deadlineMs=options.totalTimeoutSeconds==null?null:started+options.totalTimeoutSeconds*1000;
  const metadata={platform:process.platform,arch:process.arch,node:process.version,startedAt:new Date().toISOString(),jobs:options.jobs,
   timeoutSeconds:options.timeoutSeconds,totalTimeoutSeconds:options.totalTimeoutSeconds};
  const preflightLog=[];
  function command(name,argv,input){
   const remaining=deadlineMs==null?120000:Math.floor(deadlineMs-performance.now());
   if(remaining<=0)throw new Error('Preflight: overall diagnostic time budget exhausted');
   const r=spawnSync(name,argv,{cwd:root,encoding:'utf8',timeout:Math.min(120000,remaining),input,maxBuffer:4*1024*1024});
   preflightLog.push(`$ ${name} ${argv.join(' ')}\n${r.stdout||''}${r.stderr||''}${r.error||''}`);
   if(r.error||r.status!==0)throw new Error(`Preflight failed: ${name} ${argv[0]||''} (status=${r.status}, signal=${r.signal})`);
   return (r.stdout||'').trim();
  }
  let prerequisiteFailure,env=process.env;
  const probe=join(out,'sdk-probe');
  try{
   metadata.sha=command('git',['rev-parse','HEAD']);metadata.dirty=!!command('git',['status','--porcelain']);
   metadata.os=command('sw_vers',[]);
   metadata.sdk=command('xcrun',['--sdk','macosx','--show-sdk-version']);
   metadata.sdkPath=command('xcrun',['--sdk','macosx','--show-sdk-path']);
   const compiler=command('xcrun',['--sdk','macosx','--find','clang++']);assert.ok(compiler);
   metadata.clang=command(compiler,['--version']);
   metadata.python=command('python3',['--version']);
   // A real SDK/ARC/ASan/UBSan/Foundation/JSCore link and execution, not a
   // platform-string override or portable-only success.
   command(compiler,['-x','objective-c++','-std=c++14','-Wall','-Wextra','-Werror','-fobjc-arc','-fobjc-arc-exceptions','-fsanitize=address,undefined','-fno-sanitize-recover=all','-framework','Foundation','-framework','JavaScriptCore','-o',probe,'-'],
    '#import <Foundation/Foundation.h>\n#import <JavaScriptCore/JavaScriptCore.h>\nint main(){@autoreleasepool{JSContext *context=[JSContext new];return [[context evaluateScript:@"1+1"] toInt32]==2?0:1;}}\n');
   command(probe,[]);
   env={...process.env,CXX:compiler,PYTHON:'python3',PYTHONDONTWRITEBYTECODE:'1'};
  }catch(error){prerequisiteFailure=String(error);preflightLog.push(prerequisiteFailure);}
  finally{try{await unlink(probe);}catch(error){if(error.code!=='ENOENT')throw error;}}
  await writeFile(join(out,'preflight.log'),preflightLog.join('\n')+'\n',{flag:'wx'});
  const logs=join(out,'logs');await mkdir(logs);
  console.log(`Apple checker diagnostics: ${manifest.checks.length} declared checkers on ${metadata.sha||'unverified SHA'}; output: ${out}`);
  const results=prerequisiteFailure
   ?manifest.checks.map(c=>({name:c.name,origins:c.origins,appleExpected:c.appleExpected,status:'NOT_RUN',durationMs:0,reason:prerequisiteFailure}))
   :await runDiagnosticBatch(manifest.checks,{directory:logs,cwd:root,env,jobs:options.jobs,timeoutMs:options.timeoutSeconds*1000,deadlineMs,report:console.log});
  for(const pending of manifest.unsupported)results.push({name:pending.name,appleExpected:false,status:'NOT_RUN',durationMs:0,reason:pending.reason+' '+pending.command});
  const summary=await writeDiagnosticSummary(out,metadata,results,manifest.unsupported);
  console.log(`TOTAL ${summary.total}; OK ${summary.counts.OK}; FAIL ${summary.counts.FAIL}; TIMEOUT ${summary.counts.TIMEOUT}; NOT RUN ${summary.counts.NOT_RUN}`);
  for(const r of results.filter(x=>x.status!=='OK')){
   console.log(`FAILURE ${r.name}: ${r.status} ${r.reason||''} ${r.signal||''}; log=${r.log?'logs/'+r.log:'none'}`);
   if(r.log){
    try{const text=await readFile(join(logs,r.log),'utf8');console.log(text.slice(-6000));}catch(error){console.log(`Log unavailable: ${error}`);}
   }
  }
  console.log(`Full reports: ${join(out,'summary.json')} / ${join(out,'summary.md')}`);
  process.exitCode=summary.exitCode;
 }
}
