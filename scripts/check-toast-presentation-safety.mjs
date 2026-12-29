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
const adapter=await read('pccontrol/jsruntime/TLinkSDKToastRoot.inc');
const runtimeFixture=await read('test/toast-presentation-runtime-test.mm');
for(const target of [presenter,adapter,runtimeFixture])
    assert.doesNotMatch(target,/using\s+namespace\s+TLinkJSSDK::Feedback\b/,'Native Apple TUs must qualify SDK feedback types, including MacTypes.h Style');
const mapping=[...presenter.matchAll(/^    const int type=[^\n]+;\n    const int position=[^\n]+;$/gm)];
assert.equal(mapping.length,1,'Expected the exact production SDK toast style and placement mapping');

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
    const collisionFile=join(temp,'toast-sdk-type-collision.cpp'),collisionBinary=join(temp,windows?'toast-sdk-type-collision.exe':'toast-sdk-type-collision');
    // The competing global Style exactly models MacTypes.h; Placement also
    // guards future SDK lookup drift. Compile the actual source expressions,
    // not reimplemented mapping, on every host and assert all eight mappings.
    await writeFile(collisionFile,[
        'typedef unsigned char Style; struct Placement {};',
        '#include "shared/jsruntime/TLinkJSFeedbackCore.h"',
        '#include <cassert>',
        'struct NativeMapping {int type,position;};',
        'static NativeMapping map(const TLinkJSSDK::Feedback::Plan &plan){',
        mapping[0][0],
        'return {type,position};}',
        'int main(){namespace F=TLinkJSSDK::Feedback;F::Plan p;',
        'const F::Style styles[]={F::Style::Message,F::Style::Success,F::Style::Warning,F::Style::Error};',
        'const int expected[]={3,4,2,1};',
        'for(unsigned i=0;i<4;++i){p.style=styles[i];p.placement=F::Placement::Top;auto t=map(p);assert(t.type==expected[i]&&t.position==0);',
        'p.placement=F::Placement::Bottom;auto b=map(p);assert(b.type==expected[i]&&b.position==1);}',
        'return 0;}'
    ].join('\n')+'\n','utf8');
    run(compiler,msvc?['/nologo','/std:c++14','/W4','/WX','/EHsc',`/I${root}`,collisionFile,`/Fe${collisionBinary}`,`/Fo${join(temp,'collision.obj')}`]:
        ['-std=c++14','-Wall','-Wextra','-Werror','-Wmisleading-indentation','-fsanitize=address,undefined','-I',root,collisionFile,'-o',collisionBinary]);
    run(collisionBinary,[]);
    console.log('Native SDK Toast actual mapping passed all eight combinations with conflicting Apple-style global type names.');
    if(process.platform==='darwin'){
        const native=join(temp,'toast-ui-runtime');
        await writeFile(join(temp,'ToastPresentationUnderTest.inc'),presenter.replace('#include "../shared/TLinkToastPresentation.h"','')
            .replace('#include "../shared/jsruntime/TLinkJSFeedbackCore.h"','').replaceAll('NSStringFromCGRect','ToastFixtureRectString').replaceAll('NSLineBreakByTruncatingTail','ToastFixtureTruncatingTail'));
        run(compiler,['-std=c++14','-Wall','-Wextra','-Werror','-fobjc-arc','-fsanitize=address,undefined','-framework','Foundation','-framework','CoreGraphics','-I',temp,join(root,'test/toast-presentation-runtime-test.mm'),'-o',native]);run(native,[]);
    }else console.log('Actual toast presenter with controlled UIKit/queues is included in macOS CI; real iOS rendering needs device verification.');
}finally{assert.equal(dirname(temp),tempRoot);assert.ok(basename(temp).startsWith('tlink-toast-ui-'));await rm(temp,{recursive:true,force:true,maxRetries:5,retryDelay:100});}
