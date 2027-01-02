import {createHash} from 'node:crypto';
import {execFileSync} from 'node:child_process';
import {lstat,opendir,realpath} from 'node:fs/promises';
import {basename,dirname,join,resolve} from 'node:path';
import {root} from './js-sdk-v2-contract.mjs';
import {sourceInventory,verifySuite,suiteName,canonicalSource} from './js-sdk-v2-examples.mjs';
import {inventoryHeader,renderInventory} from './js-sdk-v2-example-inventory.mjs';
import {sourceFiles,sourceRoot,cases,readBounded,strictJSON} from './testhost-sdk-v2-observation-source.mjs';
import {discoverAppleChecks} from './apple-native-diagnostics.mjs';
import {verifyCanonical,verifyTessdata,inventory as tessdataInventory,modelCommit} from '../stage-tesseract-model-package.mjs';

export const helperCases=Object.freeze(['Runtime','StorageRead','StorageHandle','SystemInfo','Wait']);
// Pin P5a's actual typed JS/Foundation/native presentation chain as candidate
// Git blobs in addition to example bytes; this is identity, not execution.
export const toastProviderInputs=Object.freeze([
  'shared/jsruntime/TLinkJSFeedbackCore.h',
  'shared/jsruntime/TLinkJSFeedbackBindings.h',
  'shared/jsruntime/TLinkJSArguments.js',
  'shared/jsruntime/TLinkJSSDKBootstrap.h',
  'shared/jsruntime/TLinkJSSDKBootstrap.js',
  'shared/jsruntime/TLinkJSSDKBootstrap.mm',
  'shared/jsruntime/TLinkJSSources.h',
  'pccontrol/jsruntime/TLinkAppQueriesRoot.inc',
  'pccontrol/jsruntime/TLinkSDKToastRoot.inc',
  'pccontrol/ToastPresentation.inc'
]);
// P5b adds the owned modal provider and the existing Toast.xm compilation
// unit that includes its presentation seam; shared bootstrap and registry
// are already pinned by the previous source inventory.
export const modalProviderInputs=Object.freeze([
  'shared/jsruntime/TLinkJSModalCore.h',
  'shared/jsruntime/TLinkJSModalBindings.h',
  'pccontrol/ModalPresentation.inc',
  'pccontrol/jsruntime/TLinkSDKModalRoot.inc',
  'pccontrol/Toast.xm',
  'scripts/lib/js-sdk-v2-contract.mjs',
  'pccontrol/headers/CFUserNotification.h'
]);
// P2b binds the direct native read/authorization chain; Root registration
// and the shared bootstrap are already pinned above.
export const appObservationInputs=Object.freeze([
  'shared/jsruntime/TLinkJSAppCore.h',
  'shared/jsruntime/TLinkJSAppDarwin.h',
  'shared/jsruntime/TLinkJSAppBindings.h',
  'shared/jsruntime/TLinkJSWaitAppProbe.h',
  'shared/TLinkAppQueriesProfile.h',
  'shared/TLinkAppQueriesDarwin.h',
  'shared/TLinkAppQueriesDarwin.mm',
  'shared/TLinkLicenseVerifier.h',
  'shared/TLinkLicenseVerifier.mm',
  'shared/TLinkLicenseHotState.h',
  'shared/TLinkRootfullLicensePolicy.h',
  'shared/TLinkRootfullLicensePolicy.mm',
  'stream-app/streamd/TLinkAppQueriesTroll.inc',
  'shared/jsruntime/TLinkJSAppCachedAuthority.h',
  'shared/jsruntime/TLinkJSAppCachedAuthority.inc',
  'shared/jsruntime/TLinkJSAppRootCachedAuthority.inc',
  'pccontrol/Makefile',
  'stream-app/streamd/Makefile'
]);
export const appOpenInputs=Object.freeze([
  'shared/jsruntime/TLinkJSAppOpenCore.h',
  'shared/jsruntime/TLinkJSAppOpenBindings.h',
  'pccontrol/jsruntime/TLinkSDKAppOpenRoot.inc'
]);
export const zoomInputs=Object.freeze([
  'shared/jsruntime/TLinkJSZoomCore.h',
  'shared/jsruntime/TLinkJSZoomBindings.h',
  'shared/jsruntime/TLinkJSTouchCore.h',
  'shared/jsruntime/TLinkJSTouchNative.h',
  'shared/jsruntime/TLinkJSTouchBrokerDriver.h',
  'shared/jsruntime/TLinkJSTouchBindings.h'
]);
export const storageStatInputs=Object.freeze([
  'shared/jsruntime/TLinkJSManifest.h',
  'shared/jsruntime/TLinkJSManifest.mm',
  'shared/jsruntime/TLinkJSStorageCore.h',
  'shared/jsruntime/TLinkJSStorageBindings.h',
  'shared/jsruntime/TLinkJSStorageFileBindings.h',
  'shared/jsruntime/TLinkJSStorageStatCore.h',
  'shared/jsruntime/TLinkJSStorageStatDarwin.h',
  'shared/TLinkJSFileHandle.h',
  'shared/TLinkJSFileHandle.mm'
]);
export const p3bProviderInputs=Object.freeze([
  'shared/jsruntime/TLinkJSCoordinateBasisCore.h',
  'shared/jsruntime/TLinkJSCoordinateBasisDarwin.h',
  'shared/jsruntime/TLinkJSFrameCore.h',
  'shared/jsruntime/TLinkJSFrameGeometryBindings.h',
  'pccontrol/jsruntime/TLinkSDKFrameRoot.inc',
  'pccontrol/TLinkSDKFrameReadRoot.inc',
  'shared/jsruntime/TLinkJSStorageDigestCore.h',
  'shared/jsruntime/TLinkJSStorageDigestDarwin.h'
]);
export const managedExpansionInputs=Object.freeze([
  'shared/jsruntime/TLinkJSStorageListCore.h',
  'shared/jsruntime/TLinkJSStorageListDarwin.h',
  'shared/jsruntime/TLinkJSStorageListBindings.h',
  'shared/jsruntime/TLinkJSFileReadAtCore.h',
  'shared/jsruntime/TLinkJSAppURLCore.h',
  'shared/jsruntime/TLinkJSAppURLDarwin.h',
  'shared/jsruntime/TLinkJSAppURLBindings.h',
  'pccontrol/jsruntime/TLinkSDKAppURLRoot.inc'
]);
export const deferredReadinessInputs=Object.freeze([
  'shared/jsruntime/TLinkJSDeferredReadinessCore.h',
  'shared/jsruntime/TLinkJSDeferredReadinessBindings.h',
  'shared/jsruntime/TLinkJSAXProbeCore.h',
  'shared/jsruntime/TLinkJSAXProbeBindings.h',
  'shared/TLinkAccessibilityTree.h',
  'shared/TLinkAccessibilityTree.mm',
  'shared/TLinkAXExistingReadLane.h',
  'shared/TLinkAXV1ButtonBindings.h',
  'shared/TLinkNativeBudget.h',
  'shared/TLinkAXSnapshotOutput.h',
  'shared/jsruntime/TLinkJSAXPublicControlCore.h',
  'shared/jsruntime/TLinkJSAXPublicControlBindings.h',
  'shared/jsruntime/TLinkJSUIBatchCore.h',
  'shared/jsruntime/TLinkJSUIBatchBindings.h',
  'shared/jsruntime/TLinkJSUIForegroundDarwin.h',
  'shared/TLinkAXSelectorPlan.h',
  'shared/TLinkAXSelectorMode.h',
  'shared/TLinkAXSelectorPolicy.h',
  'shared/TLinkUTF8TailWindow.h',
  'shared/jsruntime/TLinkJSUISelectorCompatCore.h',
  'shared/jsruntime/TLinkJSUISelectorCompatBindings.h',
  'shared/jsruntime/TLinkJSUIReadinessCore.h',
  'shared/jsruntime/TLinkJSUIReadinessBindings.h',
  'shared/jsruntime/TLinkJSClipboardReadinessCore.h',
  'shared/jsruntime/TLinkJSStorageRemovalCore.h'
]);
// This local TestHost scope is intentionally separate from shipping SDK
// capability publication. Pin the actual executable sources, scene manifest
// and builder as candidate evidence; successful proof is not device evidence.
export const uiLocalHostInputs=Object.freeze([
  'shared/jsruntime/TLinkJSUILocalHostCore.h',
  'shared/jsruntime/TLinkJSOwnAppReadSession.h',
  'shared/jsruntime/TLinkJSOwnAppReadBindings.h',
  'shared/jsruntime/TLinkJSOwnAppUI.js',
  'shared/jsruntime/TLinkJSOwnAppUISource.h',
  'shared/jsruntime/TLinkJSOwnAppUIKit.h',
  'shared/jsruntime/TLinkJSUIBrokerCore.h',
  'shared/jsruntime/TLinkJSUIBrokerIO.h',
  'shared/jsruntime/TLinkJSUIBrokerDarwin.h',
  'shared/jsruntime/TLinkJSUIBrokerApp.h',
  'shared/jsruntime/TLinkJSUIBrokerUIKit.h',
  'shared/TLinkHelperSocketIO.h',
  'shared/TLinkSaturatedTime.h',
  'test-host/THUIReadinessPanel.h',
  'test-host/THUIReadinessPanel.mm',
  'test-host/main.mm',
  'test-host/Info.plist',
  'scripts/build_tlink_testhost.py'
]);
const packageTargets=new Set(['rootfull','rootless','roothide','trollstore']);
const hex=(v,len)=>typeof v==='string'&&v.length===len&&!/[^0-9a-f]/.test(v);
const integer=(v,min,max)=>typeof v==='number'&&Number.isSafeInteger(v)&&v>=min&&v<=max;
const sha256=bytes=>createHash('sha256').update(bytes).digest('hex');
const blobSHA=bytes=>createHash('sha1').update('blob '+bytes.length+'\0').update(bytes).digest('hex');
const normalizeText=bytes=>Buffer.from(new TextDecoder('utf-8',{fatal:true,ignoreBOM:true}).decode(bytes).replaceAll('\r\n','\n'),'utf8');
const own=(o,k)=>Object.hasOwn(o,k);
class Refusal extends Error{constructor(code){super(code);this.code=code;}}
const need=(ok,code)=>{if(!ok)throw new Refusal(code);};
const equalKeys=(o,keys)=>o&&typeof o==='object'&&!Array.isArray(o)&&
  Object.keys(o).length===keys.length&&keys.every(k=>own(o,k));
const dir=(s)=>s.isDirectory()&&!s.isSymbolicLink();
const regular=(s)=>s.isFile()&&!s.isSymbolicLink()&&s.nlink===1;
const same=(a,b)=>a.dev===b.dev&&a.ino===b.ino&&a.size===b.size&&a.nlink===b.nlink&&a.mtimeMs===b.mtimeMs&&a.ctimeMs===b.ctimeMs;
const fixedPath=p=>typeof p==='string'&&p.length>0&&p.length<=4096&&!p.startsWith('-')&&!/[\x00-\x1f\x7f]/.test(p);
const relativeKey=p=>typeof p==='string'&&p.length>0&&p.length<=512&&p.split('/').every(x=>x&&x!=='.'&&x!=='..'&&!/[^A-Za-z0-9._-]/.test(x));
const add=(map,key,bytes)=>{need(!map.has(key),'source_inventory_invalid');map.set(key,bytes);};

export function parseQualificationArgs(args){
  need(Array.isArray(args)&&args.length<=40,'usage');
  const out={packages:[]};
  for(let i=0;i<args.length;++i){
    const flag=args[i],value=args[++i];need(typeof value==='string','usage');
    if(flag==='--expected-sha'){need(!own(out,'expectedSHA')&&hex(value,40),'usage');out.expectedSHA=value;}
    else if(flag==='--lab-dir'){need(!own(out,'labDir')&&fixedPath(value),'usage');out.labDir=value;}
    else if(flag==='--helper-inputs'){need(!own(out,'helperInputs')&&fixedPath(value),'usage');out.helperInputs=value;}
    else if(flag==='--helper-summary'){need(!own(out,'helperSummary')&&fixedPath(value),'usage');out.helperSummary=value;}
    else if(flag==='--helper-repeat'){
      need(!own(out,'helperRepeat')&&integer(Number(value),1,20)&&String(Number(value))===value,'usage');
      out.helperRepeat=Number(value);
    }else if(flag==='--package'){
      const path=args[++i];need(packageTargets.has(value)&&fixedPath(path)&&!out.packages.some(x=>x.target===value),'usage');
      out.packages.push({target:value,path});
    }else need(false,'usage');
  }
  need(hex(out.expectedSHA,40)&&own(out,'helperSummary')===own(out,'helperRepeat'),'usage');
  return out;
}
// Read-only Git commands. Explicit cwd and sanitized Git selectors; avoid
// index refresh writes and fsmonitor hooks. No fetch, checkout or repo edits.
function git(repo,args,allowDetached=false){
  const env=Object.fromEntries(Object.entries(process.env).filter(([k])=>!/^GIT_/i.test(k)));
  env.GIT_OPTIONAL_LOCKS='0';env.GIT_TERMINAL_PROMPT='0';env.GIT_NO_REPLACE_OBJECTS='1';
  try{return execFileSync('git',['-c','core.fsmonitor=false','-c','core.untrackedCache=false',...args],
    {cwd:repo,env,timeout:20000,maxBuffer:16*1024*1024,stdio:['ignore','pipe','pipe']});}
  catch(error){if(allowDetached&&error.status===1)return null;throw new Refusal('git_identity_unavailable');}
}
const gitText=(repo,args)=>git(repo,args).toString('utf8').trim();
export async function checkoutSnapshot(repo=root){
  const actual=await realpath(repo);
  need(await realpath(gitText(actual,['rev-parse','--show-toplevel']))===actual,'checkout_root_mismatch');
  need(gitText(actual,['rev-parse','--show-object-format'])==='sha1','unsupported_git_object_format');
  const head=gitText(actual,['rev-parse','--verify','HEAD^{commit}']);
  need(hex(head,40),'git_identity_unavailable');
  const branchBytes=git(actual,['symbolic-ref','--quiet','--short','HEAD'],true);
  const branch=branchBytes===null?null:branchBytes.toString('utf8').trim();
  need(branch===null||(branch.length>0&&branch.length<=1024&&!/[\x00-\x1f\x7f]/.test(branch)),'git_identity_unavailable');
  const status=git(actual,['status','--porcelain=v1','-z','--untracked-files=all','--ignore-submodules=none','--no-renames']);
  const flags=git(actual,['ls-files','-v','-z']);
  const entries=flags.toString('latin1').split('\0').filter(Boolean);
  need(entries.length>0&&entries.every(x=>x.length>=3&&x[1]===' '),'git_identity_unavailable');
  const hidden=entries.some(x=>/^[a-zS] /.test(x));
  return {head,branch,dirty:status.length!==0,indexHiddenFlags:hidden,statusSHA256:sha256(status),indexFlagsSHA256:sha256(flags)};
}
export function candidateInputBlobs(repo,expectedSHA,files){
  need(hex(expectedSHA,40)&&files instanceof Map&&files.size>0&&files.size<=257&&
    [...files].every(([p,bytes])=>relativeKey(p)&&Buffer.isBuffer(bytes)),'candidate_input_invalid');
  const rows=git(repo,['ls-tree','-r','-z',expectedSHA,'--',...files.keys()]).toString('utf8').split('\0').filter(Boolean);
  const seen=new Set();let matched=0;
  for(const row of rows){
    const found=/^100644 blob ([0-9a-f]{40})\t(.+)$/.exec(row);
    if(!found||!files.has(found[2])||seen.has(found[2]))return {matches:false,matchedCount:matched,fileCount:files.size};
    seen.add(found[2]);if(blobSHA(files.get(found[2]))===found[1])++matched;
  }
  return {matches:matched===files.size&&seen.size===files.size,matchedCount:matched,fileCount:files.size};
}
function treePlan(expected){
  const plan=new Map([['',new Set()]]);
  for(const relative of expected.keys()){
    need(relativeKey(relative),'tree_invalid');
    let base='';const parts=relative.split('/');
    for(let i=0;i<parts.length;++i){
      plan.get(base).add(parts[i]);base=base?base+'/'+parts[i]:parts[i];
      if(i<parts.length-1&&!plan.has(base))plan.set(base,new Set());
    }
  }
  for(const file of expected.keys())need(!plan.has(file),'tree_invalid');
  return plan;
}
async function explicitDirectory(path){
  need(fixedPath(path),'tree_invalid');const named=resolve(path),first=await lstat(named);
  need(dir(first),'tree_invalid');
  const actual=await realpath(named),check=await lstat(actual);
  need(dir(check)&&same(first,check),'tree_invalid');
  return {named,actual,first};
}
async function rejoinDirectory(base){
  const named=await lstat(base.named),actual=await lstat(base.actual);
  need(dir(named)&&dir(actual)&&same(base.first,named)&&same(named,actual)&&await realpath(base.named)===base.actual,'tree_changed');
}
async function namesExact(path,wanted){
  const current=new Set(),handle=await opendir(path);
  // Bounded enumeration: refuse an extra/unknown entry before reading it.
  for await(const entry of handle){
    need(wanted.has(entry.name)&&!current.has(entry.name),'tree_invalid');current.add(entry.name);
  }
  need(current.size===wanted.size,'tree_invalid');
}
// Static trusted local copies, not a descriptor-pinned sandbox against a
// concurrent same-UID editor. Rejoin all observed directory/file stamps.
export async function verifyExactTree(path,expected){
  need(expected instanceof Map&&expected.size>0&&expected.size<=160,'tree_invalid');
  const base=await explicitDirectory(path),plan=treePlan(expected),stamps=new Map();
  async function walk(relative){
    const current=relative?join(base.actual,...relative.split('/')):base.actual;
    const before=await lstat(current),wanted=plan.get(relative);
    need(dir(before)&&before.dev===base.first.dev,'tree_invalid');
    await namesExact(current,wanted);
    for(const name of [...wanted].sort()){
      const key=relative?relative+'/'+name:name,child=join(current,name);
      if(plan.has(key)){await walk(key);continue;}
      const data=expected.get(key),first=await lstat(child);
      need(regular(first)&&first.dev===base.first.dev&&first.size>0&&first.size<=1024*1024,'tree_invalid');
      if(data!==null){
        need(Buffer.isBuffer(data)&&first.size===data.length,'tree_mismatch');
        const actual=await readBounded(child,data.length);
        need(actual.equals(data),'tree_mismatch');
      }
      need(same(first,await lstat(child)),'tree_changed');stamps.set(child,{stamp:first,directory:false});
    }
    await namesExact(current,wanted);
    need(same(before,await lstat(current)),'tree_changed');stamps.set(current,{stamp:before,directory:true});
  }
  await walk('');
  for(const [path,value] of stamps){
    const current=await lstat(path);
    need((value.directory?dir(current):regular(current))&&same(value.stamp,current),'tree_changed');
  }
  await rejoinDirectory(base);
}
function subFiles(files,name){
  const prefix=name+'.tl/',selected=new Map([...files].filter(([p])=>p.startsWith(prefix)).map(([p,b])=>[p.slice(prefix.length),b]));
  need(selected.has('main.js')&&selected.has('manifest.json'),'helper_inventory_invalid');
  return selected;
}
async function sourceSnapshots(){
  // Reject observed extra or linked lab source entries before invoking the
  // existing sourceFiles parser. All common and case inputs are fixed paths.
  const shape=new Map([['README.md',null],['common/observation.js',null],['common/storage-README.txt',null]]);
  for(const name of cases){shape.set(name+'/main.js',null);shape.set(name+'/manifest.json',null);}
  await verifyExactTree(sourceRoot,shape);
  const lab=await sourceFiles();
  const labInputs=new Map([['README.md',await readBounded(join(sourceRoot,'README.md'),65536)]]);
  for(const name of cases){
    for(const leaf of ['main.js','manifest.json'])add(labInputs,name+'/'+leaf,lab.files.get(name+'.tl/'+leaf));
  }
  const common=lab.files.get(cases[0]+'.tl/lib/observation.js'),readme=lab.files.get(cases[0]+'.tl/storage/qualification/README.txt');
  add(labInputs,'common/observation.js',common);add(labInputs,'common/storage-README.txt',readme);
  await verifyExactTree(sourceRoot,labInputs);
  const canonical=await sourceInventory();
  const header=await readBounded(inventoryHeader,256*1024);
  const rendered=await renderInventory(),normalHeader=normalizeText(header);
  need(normalHeader.equals(Buffer.from(rendered,'utf8'))&&rendered.includes('InventorySHA256[]="'+canonical.evidence.sha256+'"'),'compiled_inventory_mismatch');
  const helperHeader=normalizeText(await readBounded(join(root,'shared/jsruntime/TLinkJSHelperV2Qualification.h'),65536));
  const registry=normalizeText(await readBounded(join(root,'shared/jsruntime/TLinkJSContract.def'),65536));
  const helperNative=normalizeText(await readBounded(join(root,'tlinkauto-jsd/TLinkJSHelperV2QualificationNative.h'),256*1024));
  need(helperHeader.toString('utf8').includes('static constexpr const char *cases[]={'+helperCases.map(x=>'"'+x+'"').join(',')+'};')&&
    helperHeader.toString('utf8').includes('MaxRepeat=20')&&helperNative.toString('utf8').includes('@"local_helper_runtime_smoke_not_device_qualification"'),'helper_inventory_invalid');
  for(const name of helperCases){
    const manifest=strictJSON(subFiles(canonical.files,name).get('manifest.json'));
    need(manifest.execution==='auto'&&manifest.profile==='core'&&manifest.apiVersion===2,'helper_inventory_invalid');
  }
  const subsetEntries=canonical.evidence.entries.filter(e=>helperCases.some(name=>e.path.startsWith(name+'.tl/')));
  const bound=new Map();
  for(const [path,bytes] of canonical.files)add(bound,suiteName+'/'+path,bytes);
  for(const [path,bytes] of labInputs)if(path!=='README.md')add(bound,'Qualification-JavaScript-v2/'+path,bytes);
  // Header text may be checked out CRLF; compare the generated LF blob.
  add(bound,'shared/jsruntime/TLinkJSExamplesInventory.h',normalHeader);
  add(bound,'shared/jsruntime/TLinkJSHelperV2Qualification.h',helperHeader);
  add(bound,'shared/jsruntime/TLinkJSContract.def',registry);
  add(bound,'tlinkauto-jsd/TLinkJSHelperV2QualificationNative.h',helperNative);
  for(const path of [...toastProviderInputs,...modalProviderInputs,...appObservationInputs,...appOpenInputs,...zoomInputs,...storageStatInputs,...p3bProviderInputs,...managedExpansionInputs,...deferredReadinessInputs,...uiLocalHostInputs])add(bound,path,normalizeText(await readBounded(join(root,path),256*1024)));
  return {canonical,lab,bound,helper:{cases:[...helperCases],fileCount:subsetEntries.length,
    sha256:sha256(Buffer.from(JSON.stringify(subsetEntries),'utf8')),canonicalInventorySHA256:canonical.evidence.sha256}};
}
async function modelSnapshots(){
  const assets=await verifyCanonical(),bound=new Map();
  for(const [name,bytes] of assets)add(bound,'third_party/tessdata_fast/4.1.0/'+name,bytes);
  const headerPath='shared/TLinkManagedTessdataInventory.h';
  const header=normalizeText(await readBounded(join(root,headerPath),65536)),text=header.toString('utf8');
  need(text.includes('ModelCommit[]="'+modelCommit+'"'),'source_model_inventory_mismatch');
  const models=['eng','vie'].map(language=>{
    const filename=language+'.traineddata',expected=tessdataInventory[filename];
    return {language,filename,size:expected.size,sha256:expected.sha256};
  });
  const rows=[...text.matchAll(/\{"([a-z]+)","([a-z]+\.traineddata)",([0-9]+),"([a-f0-9]{64})"\}/g)]
    .map(m=>({language:m[1],filename:m[2],size:Number(m[3]),sha256:m[4]}));
  need(rows.length===models.length&&JSON.stringify(rows)===JSON.stringify(models),'source_model_inventory_mismatch');
  add(bound,headerPath,header);
  return {bound,evidence:{modelCommit,modelCount:models.length,fileCount:assets.size,compiledInventoryMatches:true}};
}
async function verifyHelperInputs(path,canonical){
  const base=await explicitDirectory(path);
  for(const name of helperCases){
    const child=join(base.actual,name+'.tl');need((await lstat(child)).dev===base.first.dev,'tree_invalid');
    await verifyExactTree(child,subFiles(canonical,name));
  }
  await rejoinDirectory(base);
}
const uuid=v=>typeof v==='string'&&v.length===36&&/^[0-9A-Fa-f]{8}-[0-9A-Fa-f]{4}-[0-9A-Fa-f]{4}-[0-9A-Fa-f]{4}-[0-9A-Fa-f]{12}$/.test(v);
const safeError=v=>typeof v==='string'&&v.length>0&&v.length<=1024&&!/[\x00-\x1f\x7f]/.test(v);
export function reviewHelperSummary(data,inventorySHA,expectedRepeat){
  need(hex(inventorySHA,64)&&integer(expectedRepeat,1,20),'helper_summary_invalid');
  need(data&&typeof data==='object'&&!Array.isArray(data),'helper_summary_invalid');
  if(!own(data,'suite')){
    const simple=equalKeys(data,['ok','error']);
    const missing=equalKeys(data,['ok','error','test','hint'])&&data.error==='canonical_fixture_unavailable_or_changed'&&
      helperCases.includes(data.test)&&data.hint==='Import current SDK v2 Examples into a fresh managed folder first. No scripts were started.';
    need((simple||missing)&&data.ok===false&&safeError(data.error),'helper_summary_invalid');
    return {status:'BLOCKED_BEFORE_SUITE',structuralValid:true,declaredRepeat:null,passed:0,runLogsReverified:false,runtimeSHAVerified:false};
  }
  need(equalKeys(data,['ok','suite','repeat','planned','attempted','passed','failed','notRun','results','evidence','fixtureInventorySHA256','deviceQualified'])&&
    typeof data.ok==='boolean'&&data.suite==='sdk-v2-readonly'&&data.repeat===expectedRepeat&&
    data.evidence==='local_helper_runtime_smoke_not_device_qualification'&&data.deviceQualified===false&&
    data.fixtureInventorySHA256===inventorySHA,'helper_summary_invalid');
  const planned=expectedRepeat*helperCases.length;
  need(data.planned===planned&&integer(data.attempted,1,planned)&&Array.isArray(data.results)&&data.results.length===data.attempted&&
    integer(data.passed,0,planned)&&integer(data.failed,0,1)&&data.notRun===planned-data.attempted&&data.passed+data.failed===data.attempted&&
    (data.ok?data.passed===planned&&data.failed===0:data.failed===1&&data.passed===data.attempted-1),'helper_summary_invalid');
  const sessions=new Set(),runs=new Set();let helper=null;
  for(let i=0;i<data.results.length;++i){
    const row=data.results[i],caseName=helperCases[i%helperCases.length],iteration=Math.floor(i/helperCases.length)+1;
    need(row&&row.test===caseName&&row.iteration===iteration,'helper_summary_invalid');
    if(i<data.passed){
      need(equalKeys(row,['ok','state','apiVersion','execution','helperInstanceId','sessionId','runId','runLogVerified','workerRetired','nativeRPCCount','test','iteration'])&&
        row.ok===true&&row.state==='completed'&&row.apiVersion===2&&row.execution==='helper'&&row.runLogVerified===true&&
        row.workerRetired===true&&row.nativeRPCCount===0&&uuid(row.helperInstanceId)&&uuid(row.sessionId)&&uuid(row.runId)&&
        (helper===null||row.helperInstanceId===helper)&&!sessions.has(row.sessionId.toLowerCase())&&!runs.has(row.runId.toLowerCase()),'helper_summary_invalid');
      helper=row.helperInstanceId;sessions.add(row.sessionId.toLowerCase());runs.add(row.runId.toLowerCase());
    }else{
      const simple=equalKeys(row,['ok','error','test','iteration']);
      const start=equalKeys(row,['ok','error','startRetried','startAcknowledged','test','iteration'])&&row.startRetried===false&&row.startAcknowledged===false;
      need((simple||start)&&row.ok===false&&safeError(row.error)&&i===data.results.length-1,'helper_summary_invalid');
    }
  }
  return {status:data.ok?'STRUCTURAL_SMOKE_COMPLETE':'BLOCKED_CASE_FAILED',structuralValid:true,declaredRepeat:expectedRepeat,
    planned,attempted:data.attempted,passed:data.passed,failed:data.failed,notRun:data.notRun,
    runLogsReverified:false,runtimeSHAVerified:false};
}
async function readHelperSummary(path,inventorySHA,repeat){
  const abs=resolve(path),base=await explicitDirectory(dirname(abs)),named=join(base.actual,basename(abs)),first=await lstat(named);
  need(regular(first)&&first.dev===base.first.dev,'helper_summary_invalid');
  const data=await readBounded(named,128*1024);
  need(same(first,await lstat(named)),'helper_summary_invalid');await rejoinDirectory(base);
  return {...reviewHelperSummary(strictJSON(data),inventorySHA,repeat),reportSHA256:sha256(data)};
}
const compact=e=>({bundleCount:e.bundleCount,fileCount:e.fileCount,sha256:e.sha256,...(own(e,'totalBytes')?{totalBytes:e.totalBytes}:{})});
export async function preflight(options){
  const result={schema:'ptios_sdk_v2_qualification_preflight_v1',status:'BLOCKED',reason:'not_evaluated',expectedSHA:options.expectedSHA,
    checkout:null,inventories:null,candidateInputs:null,checkers:null,
    checks:{lab:'NOT_PROVIDED',helperInputs:'NOT_PROVIDED',packages:[],helperSummary:'NOT_PROVIDED'},
    evidence:{q0:'not_run_by_preflight',appleQ1:'not_run_by_preflight',runtimeQ2:'not_run_by_preflight',testHostQ2:'not_run_by_preflight',
      deviceQ3:'not_run_by_preflight',runtimeSHAVerified:false,artifactAuthenticityVerified:false,device_verified:false,
      qualification_complete:false,eligible_for_production:false}};
  let phase='git_identity_unavailable';
  try{
    const first=await checkoutSnapshot();result.checkout=first;
    if(first.head!==options.expectedSHA){result.reason='candidate_sha_mismatch';return result;}
    phase='source_inventory_invalid';
    const source=await sourceSnapshots();
    phase='source_model_inventory_mismatch';
    const models=await modelSnapshots();for(const [path,bytes] of models.bound)add(source.bound,path,bytes);
    result.inventories={canonical:compact(source.canonical.evidence),lab:compact(source.lab.evidence),helper:source.helper,compiledInventoryMatches:true,
      ocrModels:models.evidence};
    phase='candidate_input_mismatch';
    result.candidateInputs=candidateInputBlobs(root,options.expectedSHA,source.bound);
    phase='qualification_checker_manifest_invalid';
    const plan=await discoverAppleChecks(root);
    need(plan.checks.length>0&&plan.unsupported.length===0&&!plan.checks.some(x=>x.discoveryIssue),'qualification_checker_manifest_invalid');
    result.checkers={independent:plan.checks.length,unsupported:plan.unsupported.length,executed:false};
    if(options.labDir){phase='lab_input_mismatch';await verifyExactTree(options.labDir,source.lab.files);result.checks.lab='BYTE_MATCH';}
    if(options.helperInputs){phase='helper_input_mismatch';await verifyHelperInputs(options.helperInputs,source.canonical.files);result.checks.helperInputs='SELECTED_FIVE_BYTE_MATCH';}
    for(const item of options.packages){phase='package_inventory_mismatch';const e=await verifySuite(item.path,item.target);
      need(e.sha256===source.canonical.evidence.sha256,'package_inventory_mismatch');
      phase='package_model_inventory_mismatch';const modelFiles=await verifyTessdata(item.path,item.target);
      need(modelFiles.size===models.evidence.fileCount,'package_model_inventory_mismatch');
      result.checks.packages.push({target:item.target,status:'BYTE_MATCH',inventory:compact(e),
        ocrModels:{status:'BYTE_MATCH',modelCommit,modelCount:models.evidence.modelCount,fileCount:modelFiles.size}});}
    if(options.helperSummary){phase='helper_summary_invalid';result.checks.helperSummary=await readHelperSummary(options.helperSummary,source.canonical.evidence.sha256,options.helperRepeat);}
    phase='checkout_changed';const last=await checkoutSnapshot();
    need(first.head===last.head&&first.branch===last.branch&&first.statusSHA256===last.statusSHA256&&first.indexFlagsSHA256===last.indexFlagsSHA256,'checkout_changed');
    if(first.indexHiddenFlags){result.reason='checkout_hidden_index_flags';return result;}
    if(first.dirty){result.reason='checkout_dirty';return result;}
    if(!result.candidateInputs.matches){result.reason='candidate_input_mismatch';return result;}
    if(options.helperSummary&&result.checks.helperSummary.status!=='STRUCTURAL_SMOKE_COMPLETE'){result.reason='helper_smoke_not_complete';return result;}
    result.status='READY_FOR_MANUAL_QUALIFICATION';result.reason='local_structural_preflight_only';return result;
  }catch(error){
    // No supplied path, raw report contents, Git command stderr or IDs are
    // emitted. The stage label is sufficient to guide offline rechecks.
    result.status='FAIL';result.reason=phase;return result;
  }
}
