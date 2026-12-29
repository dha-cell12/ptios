import assert from 'node:assert/strict';
import {readFile,mkdtemp,rm,writeFile} from 'node:fs/promises';
import {dirname,basename,join,resolve} from 'node:path';
import {tmpdir} from 'node:os';
import {fileURLToPath} from 'node:url';
import {spawnSync} from 'node:child_process';
const root=resolve(dirname(fileURLToPath(import.meta.url)),'..');
const read=async path=>(await readFile(join(root,path),'utf8')).replaceAll('\r\n','\n');
const source=await read('pccontrol/Toast.xm'),presenter=await read('pccontrol/ToastPresentation.inc');
assert.ok(source.includes('#include "ToastPresentation.inc"'));
assert.doesNotMatch(presenter,/Screen getScreenWidth|Screen getScreenHeight|sleepForTimeInterval|makeKeyAndVisible|dispatch_get_global_queue/);
assert.match(presenter,/initWithWindowScene:scene/);assert.match(presenter,/rootViewController=controller[\s\S]*window.hidden=NO/);
assert.match(presenter,/window.hidden=NO[\s\S]*dispatch_after/);
assert.match(presenter,/sTLinkToastGeneration.current\(generation\)/);
assert.match(presenter,/safeAreaInsets/);assert.match(presenter,/scene.coordinateSpace.bounds/);
assert.match(presenter,/hitTest:[\s\S]*return nil/);assert.match(presenter,/userInteractionEnabled=NO/);
const start=source.indexOf('// BEGIN toast task core.'),end=source.indexOf('// END toast task core.');
assert.ok(start>=0&&end>start);
const tempRoot=resolve(tmpdir()),temp=await mkdtemp(join(tempRoot,'tlink-toast-ui-'));
function run(command,args){const result=spawnSync(command,args,{cwd:root,encoding:'utf8',timeout:120000});
    if(result.stdout)process.stdout.write(result.stdout);if(result.stderr)process.stderr.write(result.stderr);
    if(result.error)throw result.error;assert.equal(result.status,0,`${command} failed signal=${result.signal}`);}
try{
    const windows=process.platform==='win32',compiler=process.env.CXX||(windows?'cl':'clang++'),msvc=/^(cl|cl\.exe)$/i.test(basename(compiler));
    const binary=join(temp,windows?'toast-ui.exe':'toast-ui'),file=join(root,'test/toast-presentation-safety-test.cpp');
    run(compiler,msvc?['/nologo','/std:c++14','/W4','/WX','/EHsc',file,`/Fe${binary}`,`/Fo${join(temp,'core.obj')}`]:['-std=c++14','-Wall','-Wextra','-Werror','-fsanitize=address,undefined',file,'-o',binary]);run(binary,[]);
    if(process.platform==='darwin'){
        const native=join(temp,'toast-ui-runtime');
        await writeFile(join(temp,'ToastPresentationUnderTest.inc'),presenter.replace('#include "../shared/TLinkToastPresentation.h"','')
            .replace('#include "../shared/jsruntime/TLinkJSFeedbackCore.h"','').replaceAll('NSStringFromCGRect','ToastFixtureRectString').replaceAll('NSLineBreakByTruncatingTail','ToastFixtureTruncatingTail'));
        run(compiler,['-std=c++14','-Wall','-Wextra','-Werror','-fobjc-arc','-fsanitize=address,undefined','-framework','Foundation','-framework','CoreGraphics','-I',temp,join(root,'test/toast-presentation-runtime-test.mm'),'-o',native]);run(native,[]);
    }else console.log('Actual toast presenter with controlled UIKit/queues is included in macOS CI; real iOS rendering needs device verification.');
}finally{assert.equal(dirname(temp),tempRoot);assert.ok(basename(temp).startsWith('tlink-toast-ui-'));await rm(temp,{recursive:true,force:true,maxRetries:5,retryDelay:100});}
