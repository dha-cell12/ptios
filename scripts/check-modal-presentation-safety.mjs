import assert from 'node:assert/strict';
import {readFile,mkdtemp,rm,writeFile} from 'node:fs/promises';
import {dirname,basename,join,resolve} from 'node:path';
import {tmpdir} from 'node:os';
import {fileURLToPath} from 'node:url';
import {spawnSync} from 'node:child_process';
const root=resolve(dirname(fileURLToPath(import.meta.url)),'..');
const read=async path=>(await readFile(join(root,path),'utf8')).replaceAll('\r\n','\n');
const presenter=await read('pccontrol/ModalPresentation.inc'),adapter=await read('pccontrol/jsruntime/TLinkSDKModalRoot.inc');
const runtimeFixture=await read('test/modal-presentation-runtime-test.mm');
const core=await read('shared/jsruntime/TLinkJSModalCore.h'),binding=await read('shared/jsruntime/TLinkJSModalBindings.h');
for(const target of [presenter,adapter,runtimeFixture])
    assert.doesNotMatch(target,/using\s+namespace\s+TLinkJSSDK::Modal\b/,'Native Apple TUs must qualify SDK modal types');

assert.match(presenter,/kCFUserNotificationAlertHeaderKey:@"PTIOS Script"/);
assert.match(presenter,/kCFUserNotificationDefaultButtonTitleKey\]=@"OK"/);
assert.match(presenter,/kCFUserNotificationOtherButtonTitleKey\]=@"Cancel"/);
assert.match(presenter,/stringWithFormat:@"1\. %@"/);
assert.match(presenter,/stringWithFormat:@"2\. %@"/);
assert.deepEqual([...new Set(presenter.match(/kCFUserNotification\w+Key/g))].sort(),[
    'kCFUserNotificationAlertHeaderKey','kCFUserNotificationAlertMessageKey',
    'kCFUserNotificationAlternateButtonTitleKey','kCFUserNotificationDefaultButtonTitleKey',
    'kCFUserNotificationOtherButtonTitleKey']);
assert.match(presenter,/\[NSThread isMainThread\][\s\S]*Code::Busy/);
assert.match(presenter,/sSDKModalInFlight\.compare_exchange_strong/);
assert.match(presenter,/SDKModalRequest::Aborted/);
assert.match(presenter,/deadlineNs=std::min\(deadlineNs,budget->deadline\(\)\)/);
assert.match(presenter,/if\(!request->signal\)/);
assert.match(presenter,/dispatch_async\(dispatch_get_global_queue\(QOS_CLASS_UTILITY,0\),work\)/);
assert.match(presenter,/CFUserNotificationCreate\(nullptr,double\(ttlSeconds\),kCFUserNotificationPlainAlertLevel,/);
assert.match(presenter,/if\(code==ModalSDK::Code::OK&&ttlSeconds\)/);
assert.match(core,/remainingNs\/ServiceSecondNs/);
assert.match(core,/remainingNs\/ServiceMillisecondNs/);
assert.match(presenter,/CFUserNotificationReceiveResponse\(notification,double\(waitMs\)\/1000\.0,&flags\)/);
assert.match(presenter,/if\(!waitMs\)break/);
assert.equal([...presenter.matchAll(/CFUserNotificationCreate\(/g)].length,1,'exactly one presentation effect site');
assert.match(presenter,/status==0&&flags!=SDKModalNoFlags/);
assert.match(presenter,/status==MACH_RCV_TIMED_OUT\)continue/);
assert.match(presenter,/CFUserNotificationCancel\(notification\)/);
assert.match(presenter,/sdkModalCancelAndDrain\(notification,[\s\S]*?CFRelease\(notification\)/);
assert.match(presenter,/sdkModalFinish\(request,result,!attempted\|\|terminal\)/);
assert.match(presenter,/result=ModalSDK::serviceReceipt\(kind,choiceCount,uint64_t\(flags\),code\)/);
assert.match(core,/if\(stop!=Code::OK\)return \{stop,true,Decision::None,0,true\}/);
assert.match(core,/if\(flags==3&&[\s\S]*?return \{Code::Timeout,true,Decision::None,0,true\}/);
assert.match(core,/source\.accepted&&source\.closed/);
assert.match(core,/Retirement::Receipt:return reply\.accepted&&reply\.closed/);
assert.match(presenter,/std::max\(deadline,TLinkNativeClock::now\(\)\)\+std::chrono::milliseconds\(SDKModalCleanupGraceMs\)/);
assert.match(presenter,/responseFlagClass=flags<3\?0:flags==3\?3:4/);
assert.match(binding,/feedback_modal_transport_v1/);
assert.match(binding,/\[PTIOS_MODAL_TRANSPORT_V1\]/);
assert.match(binding,/encoded\.length<=ModalReplyLimit/);
assert.match(presenter,/SDKModalReceiveLimit=602,SDKModalCleanupReceiveLimit=606/);
assert.match(presenter,/50\*NSEC_PER_MSEC/);
assert.match(presenter,/250\*NSEC_PER_MSEC/);
assert.doesNotMatch(presenter,/UIWindow|UIAlertController|makeKeyAndVisible|CFUserNotificationDisplayAlert|CFUserNotificationGetResponse|clearDialog|showAlertBox|SecureTextField|dispatch_get_main_queue/);
assert.match(adapter,/TLinkRootfullLicenseTaskAllowed\(19,&denial\)&&TLinkRootfullLicenseTaskAllowed\(task,&denial\)/);
assert.match(adapter,/kind==ModalSDK::Kind::Alert\?12:42/);
assert.match(await read('pccontrol/Toast.xm'),/#if TARGET_OS_IPHONE\n#include "ModalPresentation.inc"\n#endif/);
assert.match(await read('pccontrol/jsruntime/TLinkAppQueriesRoot.inc'),/#include "TLinkSDKModalRoot.inc"/);
// Check the actual publication statements on every host, not a rewritten
// model. Finishing after an exact terminal receipt must make the admission slot reusable
// before the waiting caller can observe completion. Unknown closure retains it.
const sourcePublication=[...presenter.matchAll(/^    r->result=result;[\s\S]*?    dispatch_semaphore_signal\(r->signal\);$/gm)];
assert.equal(sourcePublication.length,1,'Missing or ambiguous modal completion publication');
assert.match(runtimeFixture,/--cancel-unack/);
assert.match(runtimeFixture,/--create-null/);
assert.match(runtimeFixture,/--consumed-sentinel/);
assert.match(runtimeFixture,/Service expiry at integer TTL/);
assert.match(runtimeFixture,/Clipped subsecond parent budget/);
assert.match(runtimeFixture,/Late exact terminal after the caller/);
assert.match(runtimeFixture,/blocked create committed/);
assert.match(runtimeFixture,/late button racing stop/i);
assert.match(runtimeFixture,/late button receive entered/);
assert.match(runtimeFixture,/nominal receive success with unchanged output flags/);
assert.match(runtimeFixture,/Parent deadline is included in the service TTL/);
assert.match(runtimeFixture,/reference!=service.legacy/);
assert.match(runtimeFixture,/kCFUserNotificationOtherResponse,M::Decision::Cancelled/);
const tempRoot=resolve(tmpdir()),temp=await mkdtemp(join(tempRoot,'tlink-modal-ui-'));
try{
    const windows=process.platform==='win32',compiler=process.env.CXX||(windows?'cl':'clang++'),msvc=/^(cl|cl\.exe)$/i.test(basename(compiler));
    function run(command,args){const result=spawnSync(command,args,{cwd:root,encoding:'utf8',timeout:120000});
        if(result.stdout)process.stdout.write(result.stdout);if(result.stderr)process.stderr.write(result.stderr);
        if(result.error)throw result.error;assert.equal(result.status,0,command+' failed signal='+result.signal);}
    const publicationFile=join(temp,'modal-publication.cpp'),publicationBinary=join(temp,windows?'modal-publication.exe':'modal-publication');
    await writeFile(publicationFile,[
        '#include <atomic>',
        '#include <cassert>',
        '#include <cstddef>',
        '#include <cstdio>',
        'enum Event {Result,Slot,Finished,Signal};',
        'static Event events[4]; static std::size_t count=0;',
        'static void record(Event e){assert(count<4);events[count++]=e;}',
        'struct ResultValue { int value=0; ResultValue &operator=(const ResultValue &other){record(Result);value=other.value;return *this;} };',
        'struct Flag {std::atomic<bool> value; Event event;',
        'Flag(bool initial,Event e):value(initial),event(e){}',
        'void store(bool v,std::memory_order order){assert(order==std::memory_order_release);record(event);value.store(v,order);}};',
        'struct Request {ResultValue result; Flag finished{false,Finished}; int signal=7;};',
        'static Flag sSDKModalInFlight(true,Slot);',
        'static void dispatch_semaphore_signal(int signal){assert(signal==7);record(Signal);}',
        'static void publish(Request *r, const ResultValue &result, bool closed){',
        sourcePublication[0][0],
        '}',
        'int main(){const ResultValue result{9};Request closed;',
        'publish(&closed,result,true);assert(count==4&&events[0]==Result&&events[1]==Slot&&events[2]==Finished&&events[3]==Signal);',
        'assert(closed.finished.value.load(std::memory_order_acquire)&&closed.result.value==9&&!sSDKModalInFlight.value.load());',
        'count=0;sSDKModalInFlight.value.store(true);Request unclear;publish(&unclear,result,false);',
        'assert(count==3&&events[0]==Result&&events[1]==Finished&&events[2]==Signal);',
        'assert(unclear.finished.value.load(std::memory_order_acquire)&&unclear.result.value==9&&sSDKModalInFlight.value.load());',
        'puts("Actual modal publication ordering passed: reusable slot before finished on terminal receipt, fail-closed reservation on unknown closure.");}'
    ].join('\n')+'\n','utf8');
    run(compiler,msvc?['/nologo','/std:c++14','/W4','/WX','/EHsc',publicationFile,`/Fe${publicationBinary}`,`/Fo${join(temp,'publication.obj')}`]:
        ['-std=c++14','-Wall','-Wextra','-Werror','-Wmisleading-indentation','-fsanitize=address,undefined',publicationFile,'-o',publicationBinary]);
    run(publicationBinary,[]);
    if(process.platform==='darwin'){
        const binary=join(temp,'modal-ui-runtime');
        run(compiler,['-std=c++14','-Wall','-Wextra','-Werror','-fobjc-arc','-fobjc-arc-exceptions','-fsanitize=address,undefined','-framework','Foundation','-framework','CoreFoundation',join(root,'test/modal-presentation-runtime-test.mm'),'-o',binary]);
        run(binary,[]);run(binary,['--cancel-unack']);run(binary,['--create-null']);run(binary,['--consumed-sentinel']);
    }else console.log('Root modal source and publication invariants passed; Apple controlled native presenter fixture not run on this host.');
}finally{assert.equal(dirname(temp),tempRoot);assert.ok(basename(temp).startsWith('tlink-modal-ui-'));await rm(temp,{recursive:true,force:true});}
