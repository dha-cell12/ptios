import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {readFile,mkdtemp,rm} from 'node:fs/promises';
import {dirname,basename,join,resolve} from 'node:path';
import {fileURLToPath} from 'node:url';
import {tmpdir} from 'node:os';
import {spawnSync} from 'node:child_process';
const root=resolve(dirname(fileURLToPath(import.meta.url)),'..'),read=async p=>(await readFile(join(root,p),'utf8')).replaceAll('\r\n','\n');
const [ui,policy,files,native]=await Promise.all(['stream-app/app/ScriptsViewController.mm','shared/TLinkProjectDiagnostics.h','shared/TLinkProjectDiagnosticsFiles.h','shared/TLinkProjectDiagnosticsNative.h'].map(read));
const a=ui.indexOf('- (void)showProjectDiagnosticsForSelection:'),b=ui.indexOf('- (UISwipeActionsConfiguration *)tableView:(UITableView *)tableView trailingSwipeActionsConfigurationForRowAtIndexPath:',a);
assert.ok(a>=0&&b>a);
const inserted=ui.slice(a,b),include='#include "../../shared/TLinkProjectDiagnosticsNative.h"\n';
assert.equal(ui.split(include).length,2);
assert.equal(createHash('sha256').update((ui.slice(0,a)+ui.slice(b)).replace(include,'')).digest('hex'),'33b796ff1b8c1980b05b4bb6849a3bab8b6d3acf11b54e7df5349f63cbbdd2be','complete previous scripts UI preserved');
assert.match(inserted,/leadingSwipeActionsConfigurationForRowAtIndexPath/);
assert.match(inserted,/!entry\.directory\|\|!entry\.scriptBundle\|\|!SCProjectDiagnosticSelection\(entry\.path,selection\)/);
assert.match(inserted,/NSString \*selectedPath=\[entry\.path copy\]/);
assert.match(inserted,/SCProjectDiagnosticSubmit\(selectedPath,/);
assert.match(inserted,/owner\.navigationController\.topViewController!=owner/);
assert.match(inserted,/configuration\.performsFirstActionWithFullSwipe=NO/);
assert.doesNotMatch(inserted,/TLinkSocketClient|ensureScriptsPathWritable|reloadScripts|NSFileManager|appendLine|writeToFile|playScript|stopScript|realpath|standardizingPath|resolvingSymlinks/);
const slash=String.fromCharCode(92);assert.ok(inserted.includes(slash+'nFiles / directories')&&!inserted.includes(slash+slash+'n'));
assert.match(policy,/MaxPathBytes=1024,MaxNameBytes=255,MaxComponents=8,MaxEntries=256,MaxDepth=4,MaxPlistBytes=16384/);
assert.match(policy,/\/var\/mobile\/Library\/TLinkauto\/scripts\//);
assert.match(policy,/\/private\/var\/mobile\/Library\/TLinkauto\/scripts\//);
assert.match(policy,/key=="Entry"/);assert.match(policy,/key=="Orientation"/);assert.doesNotMatch(policy,/key=="FrontApp"/);
assert.match(files,/const char \*const parts\[\]=\{"private","var","mobile","Library","TLinkauto","scripts"\}/);
assert.match(files,/if\(::geteuid\(\)!=mobile.uid\)return failure\(Error::UnsafeRoot\)/);
assert.match(files,/O_RDONLY\|O_DIRECTORY\|O_NOFOLLOW\|O_NONBLOCK\|O_CLOEXEC/);
assert.match(files,/S_ISREG\(s\.st_mode\)&&s\.st_nlink==1&&s\.st_dev==device/);
assert.match(files,/s\.st_uid==owner\.uid&&\!\(s\.st_mode&S_IWOTH\)/);
assert.equal((files.match(/::open\(/g)||[]).length,1,'one fixed absolute root open');
assert.equal((files.match(/::openat\(/g)||[]).length,3,'chain, child directory and fixed plist only');
assert.equal((files.match(/::read\(/g)||[]).length,1,'only fixed plist bytes read');
assert.match(files,/static const char \*const name="info\.plist"/);
assert.match(files,/chain\.recheck\(stop\)\|\|!verifyPlist\(chain\.current\(\),record\)\|\|!chain\.recheck\(stop\)/);
assert.doesNotMatch(files,/O_WRONLY|O_RDWR|O_CREAT|\b(?:renameat|unlinkat|mkdirat|chown|chmod|fchmod|fchown|symlink|link|realpath|system|posix_spawn|socket|connect)\s*\(/);
assert.doesNotMatch(native,/NSFileManager|dataWithContentsOfFile|dictionaryWithContentsOfFile|NSPropertyListSerialization|NSLog|TLinkSocketClient|realpath|resolvingSymlinks/);
assert.match(native,/::geteuid\(\)!=501\|\|!\[\[NSBundle mainBundle\]\.bundleIdentifier isEqual:@"com\.tlinkauto\.streamcontrol"\]/);
assert.match(native,/TLinkNativeDeadline\(\.75\)/);assert.match(native,/wire\.length>4096/);
assert.match(native,/budget->outputAllowed\(wire\.length\)/);assert.match(native,/admission->release\(\);\s*dispatch_async\(dispatch_get_main_queue\(\)/);
assert.match(policy,/while\(n<2\)/);
for(const cap of ['remoteSupported','pathsReturned','fileContentsReturned','atomic'])assert.ok(native.includes('@"'+cap+'":@NO'),cap);
for(const p of ['.github/workflows/build.yml','.github/workflows/stream-app.yml'])assert.match(await read(p),/node scripts\/check-project-diagnostics-safety\.mjs/);
const tempRoot=resolve(tmpdir()),temp=await mkdtemp(join(tempRoot,'tlink-project-diagnostics-'));
function run(command,args){const r=spawnSync(command,args,{cwd:root,encoding:'utf8',timeout:120000});if(r.stdout)process.stdout.write(r.stdout);if(r.stderr)process.stderr.write(r.stderr);if(r.error)throw r.error;assert.equal(r.status,0,`${command} failed (signal=${r.signal})`);}
try{
 const windows=process.platform==='win32',compiler=process.env.CXX||(windows?'cl':'clang++'),msvc=/^(cl|cl\.exe)$/i.test(basename(compiler));
 const file=join(root,'test/project-diagnostics-safety-test.cpp'),binary=join(temp,windows?'core.exe':'core');
 const flags=['-std=c++14','-Wall','-Wextra','-Werror','-UNDEBUG','-fsanitize=address,undefined','-fno-sanitize-recover=all','-fno-omit-frame-pointer','-pthread'];
 run(compiler,msvc?['/nologo','/std:c++14','/W4','/WX','/EHsc','/utf-8',file,`/Fe${binary}`,`/Fo${join(temp,'core.obj')}`]:[...flags,file,'-o',binary]);run(binary,[]);
 if(!windows){
  const posix=join(temp,'posix');run(compiler,[...flags,join(root,'test/project-diagnostics-posix-test.cpp'),'-o',posix]);run(posix,[]);
 }else console.log('M1b actual POSIX descriptor/filesystem fixture NOT RUN on Windows.');
 if(process.platform==='darwin'){
  const runtime=join(temp,'runtime');run(compiler,[...flags,'-fobjc-arc','-fobjc-arc-exceptions','-framework','Foundation','-framework','CoreFoundation',join(root,'test/project-diagnostics-runtime-test.mm'),'-o',runtime]);run(runtime,[]);
 }else console.log('M1b Foundation/GCD native runtime NOT RUN on this host; UIKit package and real-device qualification outstanding.');
}finally{assert.equal(dirname(temp),tempRoot);assert.ok(basename(temp).startsWith('tlink-project-diagnostics-'));await rm(temp,{recursive:true,force:true,maxRetries:5,retryDelay:100});}
