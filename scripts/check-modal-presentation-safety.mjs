import assert from 'node:assert/strict';
import {readFile,mkdtemp,rm} from 'node:fs/promises';
import {dirname,basename,join,resolve} from 'node:path';
import {tmpdir} from 'node:os';
import {fileURLToPath} from 'node:url';
import {spawnSync} from 'node:child_process';
const root=resolve(dirname(fileURLToPath(import.meta.url)),'..');
const read=async path=>(await readFile(join(root,path),'utf8')).replaceAll('\r\n','\n');
const presenter=await read('pccontrol/ModalPresentation.inc'),adapter=await read('pccontrol/jsruntime/TLinkSDKModalRoot.inc');
const runtimeFixture=await read('test/modal-presentation-runtime-test.mm');
for(const target of [presenter,adapter,runtimeFixture])
    assert.doesNotMatch(target,/using\s+namespace\s+TLinkJSSDK::Modal\b/,'Native Apple TUs must qualify SDK modal types');

assert.match(presenter,/alertControllerWithTitle:@"PTIOS Script"/);
assert.match(presenter,/actionWithTitle:@"Cancel"/);
assert.match(presenter,/stringWithFormat:@"%lu\. %@"/);
assert.match(presenter,/\[NSThread isMainThread\][\s\S]*Code::Busy/);
assert.match(presenter,/sSDKModalInFlight\.compare_exchange_strong/);
assert.match(presenter,/SDKModalRequest::Aborted/);
assert.match(presenter,/window\.hidden=YES/);
assert.match(presenter,/window\.rootViewController=nil/);
assert.match(presenter,/windowLevel=UIWindowLevelNormal\+1/);
assert.match(presenter,/if\(!request->signal\)/);
assert.match(presenter,/scene\.coordinateSpace\.bounds/);
assert.match(presenter,/current!=scene\|\|scene\.activationState!=UISceneActivationStateForegroundActive/);
assert.match(presenter,/50\*NSEC_PER_MSEC/);
assert.doesNotMatch(presenter,/CFUserNotification|addTextField|makeKeyAndVisible|clearDialog|showAlertBox/);
assert.match(adapter,/TLinkRootfullLicenseTaskAllowed\(19,&denial\)&&TLinkRootfullLicenseTaskAllowed\(task,&denial\)/);
assert.match(adapter,/kind==ModalSDK::Kind::Alert\?12:42/);
assert.match(await read('pccontrol/Toast.xm'),/#if TARGET_OS_IPHONE\n#include "ModalPresentation.inc"\n#endif/);
assert.match(await read('pccontrol/jsruntime/TLinkAppQueriesRoot.inc'),/#include "TLinkSDKModalRoot.inc"/);
if(process.platform==='darwin'){
    const tempRoot=resolve(tmpdir()),temp=await mkdtemp(join(tempRoot,'tlink-modal-ui-'));
    try{
        const compiler=process.env.CXX||'clang++',binary=join(temp,'modal-ui-runtime');
        function run(command,args){const result=spawnSync(command,args,{cwd:root,encoding:'utf8',timeout:120000});
            if(result.stdout)process.stdout.write(result.stdout);if(result.stderr)process.stderr.write(result.stderr);
            if(result.error)throw result.error;assert.equal(result.status,0,command+' failed signal='+result.signal);}
        run(compiler,['-std=c++14','-Wall','-Wextra','-Werror','-fobjc-arc','-fsanitize=address,undefined','-framework','Foundation','-framework','CoreGraphics',join(root,'test/modal-presentation-runtime-test.mm'),'-o',binary]);
        run(binary,[]);
    }finally{assert.equal(dirname(temp),tempRoot);assert.ok(basename(temp).startsWith('tlink-modal-ui-'));await rm(temp,{recursive:true,force:true});}
}else console.log('Root modal source invariants passed; Apple controlled native presenter fixture not run on this host.');
