import assert from 'node:assert/strict';
import {readFile,mkdtemp,rm} from 'node:fs/promises';
import {basename,dirname,join,resolve} from 'node:path';
import {tmpdir} from 'node:os';
import {fileURLToPath} from 'node:url';
import {spawnSync} from 'node:child_process';
const root=resolve(dirname(fileURLToPath(import.meta.url)),'..');
const source=await readFile(join(root,'test-host/main.mm'),'utf8');
assert.doesNotMatch(source,/dlopen|dlsym|posix_spawn|CFMessagePort|socket\(|NSURLSession|AVFoundation|Photos\.h|entitlements/,
  'TestHost uses its own UIKit/AX state and public self-process metrics only');
const localPanel=await readFile(join(root,'test-host/THUIReadinessPanel.mm'),'utf8');
const localHeader=await readFile(join(root,'test-host/THUIReadinessPanel.h'),'utf8');
const builder=await readFile(join(root,'scripts/build_tlink_testhost.py'),'utf8');
const sdkChecker=await readFile(join(root,'scripts/check-js-sdk-runtime.mjs'),'utf8');
const rootWorkflow=await readFile(join(root,'.github/workflows/build.yml'),'utf8');
const trollWorkflow=await readFile(join(root,'.github/workflows/stream-app.yml'),'utf8');
for(const workflow of [rootWorkflow,trollWorkflow])assert.ok(workflow.includes('node scripts/check-js-sdk-runtime.mjs --require-apple'));
const syntaxCall="for(const sdk of ['iphoneos','iphonesimulator'])\n      run(process.env.PYTHON||'python3',['scripts/build_tlink_testhost.py','--sdk',sdk,'--syntax-only']);";
const seesSyntaxCall=source=>source.replace(/\r\n/g,'\n').includes(syntaxCall);
assert.ok(seesSyntaxCall(sdkChecker)&&seesSyntaxCall(sdkChecker.replace(/\r?\n/g,'\r\n')),
  'normal Apple SDK validation must compile-check both standalone UIKit targets on LF/CRLF checkouts');
assert.match(source,/THCreateUIReadinessPanel\s*\(/,'explicit local TestHost panel entry');
assert.match(localHeader,/THCreateUIReadinessPanel\s*\(/);
assert.match(localPanel,/TLinkJSUILocalHostCore\.h/,'real panel uses shared local admission/registered endpoint');
assert.match(localPanel,/OwnAppUIKit::withPublicControls\(/,'actual participating app consumer, not a synthetic JS flag');
assert.match(localPanel,/B::respondPublicControls\(/,'actual native responder shares app-owned read-only provider');
assert.match(localPanel,/embedded_js_reads=%d/);
assert.match(localPanel,/B::probeLocalPeerToken\(\)/,'explicit same-process kernel observation only');
assert.match(localPanel,/native_broker_reads=%d[\s\S]*local_peer_token=%@/);
assert.match(source,/button:@"UI readiness \(local lab\)"[\s\S]{0,100}@selector\(openUIReadiness\)/);
assert.match(localPanel,/@"Run local UI checks" action:@selector\(runChecks\)/);
assert.equal([...localPanel.matchAll(/\[self performChecks:/g)].length,1,'one explicitly invoked local self-test route');
assert.match(localPanel,/- \(void\)runChecks\s*\{[\s\S]*?\[self performChecks:result\]/);
for(const required of ['Local::Registry::create','registerView','endpoint(true)','U::capture','U::find','U::at','U::waitElement',
  'U::proveTap','U::InputVerifier{}','U::Classification::Secure','U::Classification::Private','U::Classification::Unknown',
  'protectedDataAvailable','UISceneActivationStateForegroundActive','window.isKeyWindow','UISceneDidDisconnectNotification',
  'fixtureButton.hidden=YES','fixtureButton.hidden=NO','nowMs()>=deadline','deviceQualified=false']){
  assert.ok(localPanel.includes(required),'owned panel must retain '+required);
}
assert.doesNotMatch(localPanel,/accessibilityLabel|accessibilityValue|accessibilityIdentifier|accessibilityElements|accessibilityElementAtIndex|snapshotJSON/);
for(const forbidden of [/\b(?:dlopen|dlsym|posix_spawn|CFMessagePort|NSURLSession|NSXPCConnection|AXUIElement|TLinkAXPrepare)\b/,
  /_AXS|AXOverrideRequestingClientType|__AXSetRequestingClient/,/\b(?:UIPasteboard|IOHIDEventSystemClient|IOHIDEventCreateDigitizerEvent)\b/,
  /\b(?:socket|connect|sendto|touchesBegan|touchesMoved|touchesEnded|sendActionsForControlEvents)\s*\(/]){
  assert.doesNotMatch(localPanel,forbidden,'local panel has no transport, global AX activation, clipboard or injected input path');
}
assert.match(builder,/TESTHOST_SOURCES = \(ROOT \/ "test-host\/main\.mm", ROOT \/ "test-host\/THUIReadinessPanel\.mm"\)/);
const tempRoot=resolve(tmpdir()),temp=await mkdtemp(join(tempRoot,'tlink-testhost-'));
function run(command,args){
  const result=spawnSync(command,args,{cwd:root,encoding:'utf8',timeout:120000});
  if(result.stdout)process.stdout.write(result.stdout);if(result.stderr)process.stderr.write(result.stderr);
  if(result.error)throw result.error;assert.equal(result.status,0,`${command} failed signal=${result.signal}`);
}
try{
  const windows=process.platform==='win32',compiler=process.env.CXX||(windows?'cl':'clang++');
  const binary=join(temp,windows?'state.exe':'state'),file=join(root,'test/testhost-state-test.cpp');
  run(compiler,/^(cl|cl\.exe)$/i.test(basename(compiler))?
    ['/nologo','/std:c++14','/W4','/WX','/EHsc',file,`/Fe${binary}`,`/Fo${join(temp,'state.obj')}`]:
    ['-std=c++14','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-fno-omit-frame-pointer',file,'-o',binary]);
  run(binary,[]);
  run(process.env.PYTHON||(windows?'python':'python3'),['-m','unittest','discover','-s','test','-p','test_testhost_qualification.py','-v']);
  run(process.env.PYTHON||(windows?'python':'python3'),['-m','unittest','discover','-s','test','-p','test_testhost_evidence.py','-v']);
  run(process.execPath,['test/testhost-smart-wait-test.mjs']);
  run(process.execPath,['test/js-sdk-v2-testhost-observations-test.mjs']);
  run(process.execPath,['test/js-sdk-v2-unavailable-capabilities-test.mjs']);
  if(process.platform==='darwin'){
    const python=process.env.PYTHON||'python3';
    for(const sdk of ['iphoneos','iphonesimulator'])run(python,['scripts/build_tlink_testhost.py','--sdk',sdk,'--syntax-only']);
  }else console.log('TestHost UIKit syntax NOT RUN: macOS/Xcode required.');
  console.log('TestHost portable Q0 passed. Standalone app linking/package, UIKit on-screen execution and all real-device qualification are NOT RUN by this checker.');
}finally{
  assert.equal(dirname(temp),tempRoot);assert.ok(basename(temp).startsWith('tlink-testhost-'));
  await rm(temp,{recursive:true,force:true,maxRetries:5,retryDelay:100});
}
