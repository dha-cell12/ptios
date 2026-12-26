import assert from 'node:assert/strict';
import {readFile,open,writeFile} from 'node:fs/promises';
import {join,posix} from 'node:path';
import {spawn} from 'node:child_process';
import {performance} from 'node:perf_hooks';

const declarations=[
 ['.github/workflows/build.yml','validate'],
 ['.github/workflows/stream-app.yml','validate'],
 ['.github/workflows/test-host.yml','portable']
];

function jobLines(source,job,file){
 const lines=source.replaceAll('\r\n','\n').split('\n');
 const start=lines.findIndex(line=>line.trimEnd()==='  '+job+':');
 assert.ok(start>=0,`${file}: missing ${job} job`);
 const end=lines.findIndex((line,index)=>index>start&&/^  [\w-]+:\s*$/.test(line));
 return lines.slice(start+1,end<0?lines.length:end);
}

export async function discoverAppleChecks(root){
 const checks=new Map(),unsupported=[];
 for(const [workflow,job] of declarations){
  const lines=jobLines(await readFile(join(root,workflow),'utf8'),job,workflow);
  let found=0;
  for(const line of lines){
   const command=line.trim();
   if(!/^node\s+scripts\/check-/.test(command))continue;
   ++found;
   // Review exact strict argument form; no general argument execution/discovery.
   const match=/^node scripts\/(check-[\w-]+\.mjs)( --require-apple)?$/.exec(command);
   if(!match||(match[2]&&match[1]!=='check-js-sdk-runtime.mjs')){unsupported.push({name:`${workflow}:${job}:${found}`,command,reason:'non-bare checker command needs explicit prerequisite/argument review'});continue;}
   const name=match[1],existing=checks.get(name);
   const strict=name==='check-clipboard-metadata-safety.mjs'||name==='check-js-sdk-runtime.mjs';
   if(existing){existing.origins.push(`${workflow}#${job}`);continue;}
   let source='',discoveryIssue;
   try{source=await readFile(join(root,'scripts',name),'utf8');}
   catch(error){discoveryIssue=`checker source unavailable: ${error.code||error}`;}
   checks.set(name,{name,origins:[`${workflow}#${job}`],discoveryIssue,
    appleExpected:/['"]darwin['"]/.test(source)&&/(?:Foundation|JavaScriptCore|\.mm['"]|['"]-framework['"])/.test(source),
    args:[join(root,'scripts',name),...(strict?['--require-apple']:[])]});
  }
  assert.ok(found>0,`${workflow}:${job}: no checker declarations found`);
 }
 return {checks:[...checks.values()].sort((a,b)=>a.name.localeCompare(b.name)),unsupported};
}

// The absolute Xcode clang++ is not the /usr/bin shim: on some runners the
// executable will not select a macOS SDK by itself. Use xcrun's exact path
// for discovery, explicit probe, and inherited SDKROOT for every checker.
const otherDeploymentTargets=['IPHONEOS_DEPLOYMENT_TARGET','IPHONESIMULATOR_DEPLOYMENT_TARGET','TVOS_DEPLOYMENT_TARGET',
 'WATCHOS_DEPLOYMENT_TARGET','XROS_DEPLOYMENT_TARGET','DRIVERKIT_DEPLOYMENT_TARGET'];
export function prepareAppleDiagnosticHost({command,probe,metadata,baseEnv=process.env}){
 const discoveryEnv={...baseEnv};
 delete discoveryEnv.SDKROOT;
 for(const key of otherDeploymentTargets)delete discoveryEnv[key];
 metadata.sha=command('git',['rev-parse','HEAD'],undefined,discoveryEnv);
 metadata.dirty=!!command('git',['status','--porcelain'],undefined,discoveryEnv);
 metadata.os=command('sw_vers',[],undefined,discoveryEnv);
 metadata.sdk=command('xcrun',['--sdk','macosx','--show-sdk-version'],undefined,discoveryEnv);
 metadata.sdkPath=command('xcrun',['--sdk','macosx','--show-sdk-path'],undefined,discoveryEnv);
 assert.ok(posix.isAbsolute(metadata.sdkPath)&&/^MacOSX(?:\d+(?:\.\d+)*)?\.sdk$/.test(posix.basename(metadata.sdkPath)),
  `xcrun did not select an absolute macOS SDK path: ${metadata.sdkPath}`);
 const compiler=command('xcrun',['--sdk','macosx','--find','clang++'],undefined,discoveryEnv);
 assert.ok(posix.isAbsolute(compiler)&&posix.basename(compiler)==='clang++',`xcrun did not select an absolute clang++ path: ${compiler}`);
 metadata.compiler=compiler;
 const env={...discoveryEnv,SDKROOT:metadata.sdkPath,CXX:compiler,PYTHON:'python3',PYTHONDONTWRITEBYTECODE:'1'};
 metadata.clang=command(compiler,['--version'],undefined,env);
 metadata.python=command('python3',['--version'],undefined,env);
 const args=['-x','objective-c++','-std=c++14','-Wall','-Wextra','-Werror','-fobjc-arc','-fobjc-arc-exceptions',
  '-fsanitize=address,undefined','-fno-sanitize-recover=all','-framework','Foundation','-framework','JavaScriptCore','-o',probe,'-'];
 const source='#import <Foundation/Foundation.h>\n#import <JavaScriptCore/JavaScriptCore.h>\nint main(){@autoreleasepool{JSContext *context=[JSContext new];return [[context evaluateScript:@"1+1"] toInt32]==2?0:1;}}\n';
 // First prove the selected SDK is usable, then prove the environment-only
 // invocation used by existing checker scripts. Both link AND execute.
 command(compiler,['-isysroot',metadata.sdkPath,...args],source,env);command(probe,[],undefined,env);
 command(compiler,args,source,env);command(probe,[],undefined,env);
 return env;
}

const hostSkip=/\b(?:Foundation|JavaScriptCore|JSCore|Objective-C\+\+|Apple native|macOS actual|macOS complete)\b[^\r\n]*\b(?:not run|skipped)\b[^\r\n]*(?:on Windows|on this host|non-macOS|requires macOS|(?:SDK|compiler) (?:missing|unavailable))/i;
function stopGroup(child,signal){
 try{
  if(child.pid&&process.platform!=='win32')process.kill(-child.pid,signal);
  else if(child.pid)child.kill(signal);
 }catch(error){if(error.code!=='ESRCH')try{child.kill(signal);}catch{}}
}
export async function runDiagnosticTask(task,{directory,cwd,env,timeoutMs,timeoutReason}){
 const log=join(directory,task.name+'.log'),started=Date.now();
 if(task.discoveryIssue)return {name:task.name,origins:task.origins||[],appleExpected:!!task.appleExpected,status:'NOT_RUN',durationMs:0,reason:task.discoveryIssue};
 let handle;
 try{
  assert.match(task.name,/^[\w.-]+$/);
  handle=await open(log,'wx');
  const result=await new Promise(resolve=>{
   let child,launchError=null,timedOut=false,timer,killTimer;
   try{child=spawn(task.command||process.execPath,task.args,{cwd,env,stdio:['ignore',handle.fd,handle.fd],detached:process.platform!=='win32'});}
   catch(error){resolve({status:'NOT_RUN',reason:String(error)});return;}
   child.once('error',error=>{launchError=String(error);});
   child.once('close',(code,signal)=>{
    clearTimeout(timer);clearTimeout(killTimer);
    if(timedOut)stopGroup(child,'SIGKILL');
    resolve({status:timedOut?'TIMEOUT':launchError?'NOT_RUN':code===0?'OK':'FAIL',code,signal,
     reason:timedOut?(timeoutReason||`per-check timeout after ${timeoutMs}ms`):launchError||undefined});
   });
   timer=setTimeout(()=>{
    timedOut=true;stopGroup(child,'SIGTERM');killTimer=setTimeout(()=>stopGroup(child,'SIGKILL'),2000);
   },timeoutMs);
  });
  await handle.close();handle=undefined;
  if(result.status==='OK'&&task.appleExpected&&hostSkip.test(await readFile(log,'utf8'))){
   result.status='NOT_RUN';result.reason='checker reported its Apple fixture was skipped on this host';
  }
  return {name:task.name,appleExpected:!!task.appleExpected,origins:task.origins||[],log:task.name+'.log',durationMs:Date.now()-started,...result};
 }catch(error){
  return {name:task.name,appleExpected:!!task.appleExpected,origins:task.origins||[],log:task.name+'.log',durationMs:Date.now()-started,status:'NOT_RUN',reason:String(error)};
 }finally{if(handle)await handle.close();}
}

export async function runDiagnosticBatch(tasks,options){
 assert.ok(Number.isInteger(options.jobs)&&options.jobs>0);
 assert.ok(Number.isInteger(options.timeoutMs)&&options.timeoutMs>0);
 assert.ok(options.deadlineMs==null||Number.isFinite(options.deadlineMs));
 const results=new Array(tasks.length);let next=0;
 const worker=async()=>{
  while(next<tasks.length){
   const index=next++,task=tasks[index];
   const remaining=options.deadlineMs==null?options.timeoutMs:Math.floor(options.deadlineMs-performance.now());
   let result;
   if(remaining<=0){
    result={name:task.name,origins:task.origins||[],appleExpected:!!task.appleExpected,status:'NOT_RUN',durationMs:0,
     reason:'overall diagnostic time budget exhausted before checker start'};
   }else{
    options.report?.(`[${index+1}/${tasks.length}] RUN ${task.name}`);
    const limited=remaining<options.timeoutMs;
    result=await runDiagnosticTask(task,{...options,timeoutMs:Math.min(options.timeoutMs,remaining),
     timeoutReason:limited?'overall diagnostic time budget exhausted while checker was running':undefined});
   }
   results[index]=result;
   options.report?.(`[${index+1}/${tasks.length}] ${result.status} ${task.name} (${result.durationMs}ms)${result.reason?' - '+result.reason:''}${result.signal?' signal='+result.signal:''}${result.code!=null?' exit='+result.code:''}`);
  }
 };
 await Promise.all(Array.from({length:Math.min(options.jobs,tasks.length)},worker));
 return results;
}

export function diagnosticSummary(results){
 const counts={OK:0,FAIL:0,TIMEOUT:0,NOT_RUN:0};
 for(const result of results){assert.ok(Object.hasOwn(counts,result.status));++counts[result.status];}
 return {total:results.length,counts,exitCode:results.length>0&&counts.OK===results.length?0:1};
}
const escapeMd=value=>String(value??'').replaceAll('|','\\|').replaceAll('\n',' ');
export async function writeDiagnosticSummary(directory,metadata,results,unsupported=[]){
 const summary=diagnosticSummary(results);
 const record={...metadata,...summary,results,unsupported};
 await writeFile(join(directory,'summary.json'),JSON.stringify(record,null,2)+'\n',{flag:'wx'});
 const lines=['# Apple checker diagnostics',`Candidate: ${metadata.sha||'unverified'} (${metadata.dirty===true?'working tree modified':metadata.dirty===false?'tracked commit':'source state unknown'})`,
  `Checker exit OK: ${summary.counts.OK}/${summary.total}; FAIL: ${summary.counts.FAIL}; TIMEOUT: ${summary.counts.TIMEOUT}; NOT RUN: ${summary.counts.NOT_RUN}.`,
  'OK means the declared checker exited successfully on this host, not a device/package qualification. The Apple-path label is a source-based hint; no standalone Q1/Q2/Q3 gate is certified by this batch.','',
  '| Checker | Apple path detected | Status | Exit / signal | Duration | Note |','|---|---:|---|---|---:|---|'];
 for(const result of results)lines.push(`| ${escapeMd(result.name)} | ${result.appleExpected?'Apple path':'portable/static'} | ${result.status} | ${escapeMd(result.code??result.signal??'')} | ${result.durationMs??0} ms | ${escapeMd(result.reason??'')} |`);
 await writeFile(join(directory,'summary.md'),lines.join('\n')+'\n',{flag:'wx'});
 return record;
}
