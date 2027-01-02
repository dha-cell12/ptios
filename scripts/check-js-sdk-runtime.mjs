import {spawnSync} from 'node:child_process';
import {mkdtemp, rm, readFile, writeFile} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {basename, join, resolve, sep} from 'node:path';
import {root} from './lib/js-sdk-v2-contract.mjs';

function run(command, args, allowMissing = false) {
  const result = spawnSync(command, args, {cwd: root, encoding: 'utf8', timeout: 120000});
  if (allowMissing && result.error?.code === 'ENOENT') return false;
  if (result.stdout) process.stdout.write(result.stdout);
  if (result.stderr) process.stderr.write(result.stderr);
  if (result.error) throw result.error;
  if (result.status !== 0) throw new Error(`${command} failed (${result.status ?? result.signal})`);
  return true;
}
run(process.execPath, ['scripts/generate-js-sdk-v2-sources.mjs', '--check']);
run(process.execPath, ['scripts/generate-js-sdk-v2-example-inventory.mjs', '--check']);
run(process.execPath, ['test/js-sdk-v2-contract-test.mjs']);
run(process.execPath, ['test/js-sdk-v2-module-test.mjs']);
run(process.execPath, ['test/js-sdk-v2-bootstrap-test.mjs']);
run(process.execPath, ['test/js-sdk-v2-own-app-read-api-test.mjs']);
run(process.platform==='win32'?'python':'python3',['-B','test/test_own_app_ui_sdk_package.py']);
run(process.execPath, ['test/js-sdk-v2-wait-test.mjs']);
run(process.execPath, ['test/js-sdk-v2-wait-color-test.mjs']);
run(process.execPath, ['test/js-sdk-v2-wait-image-test.mjs']);
run(process.execPath, ['test/js-sdk-v2-wait-text-test.mjs']);
run(process.execPath, ['test/js-sdk-v2-visual-controls-test.mjs']);
run(process.execPath, ['test/js-sdk-v2-ax-probe-test.mjs']);
run(process.execPath, ['test/js-sdk-v2-ui-batch-test.mjs']);
run(process.execPath, ['test/js-sdk-v2-feedback-toast-test.mjs']);
run(process.execPath, ['test/js-sdk-v2-feedback-modal-test.mjs']);
run(process.execPath, ['test/js-sdk-v2-app-open-test.mjs']);
run(process.execPath, ['test/js-sdk-v2-zoom-stat-test.mjs']);
run(process.execPath, ['test/js-sdk-v2-p3b-test.mjs']);
run(process.execPath, ['test/js-sdk-v2-expanded-batch-test.mjs']);
run(process.execPath, ['test/js-sdk-v2-adoption-test.mjs']);
run(process.execPath, ['test/js-sdk-v2-examples-package-test.mjs']);
run(process.execPath, ['test/js-sdk-v2-examples-import-source-test.mjs']);
run(process.execPath, ['test/js-sdk-v2-examples-migration-test.mjs']);
run(process.execPath, ['test/root-script-log-reader-test.mjs']);
run(process.execPath, ['test/js-sdk-v2-examples-legacy-retirement-test.mjs']);
run(process.execPath, ['test/sdk-v2-qualification-test.mjs']);
run(process.execPath, ['test/js-sdk-v2-helper-qualification-source-test.mjs']);
run(process.execPath, ['test/js-sdk-v2-testhost-observations-test.mjs']);
run(process.execPath, ['test/js-sdk-v2-unavailable-capabilities-test.mjs']);
run(process.execPath, ['test/js-sdk-v2-qualification-preflight-test.mjs']);
run(process.execPath, ['test/recorded-replay-source-test.mjs']);
run(process.execPath, ['test/js-sdk-v2-input-broker-test.mjs']);
run(process.execPath, ['test/js-sdk-v2-native-touch-test.mjs']);
run(process.execPath, ['test/js-sdk-v2-touch-rpc-test.mjs']);
run(process.execPath, ['test/js-sdk-v2-frame-test.mjs']);
run(process.execPath, ['test/js-sdk-v2-frame-color-test.mjs']);
run(process.execPath, ['test/js-sdk-v2-frame-scan-test.mjs']);
run(process.execPath, ['test/js-sdk-v2-frame-multi-test.mjs']);
run(process.execPath, ['test/js-sdk-v2-image-test.mjs']);
run(process.execPath, ['test/js-sdk-v2-frame-match-test.mjs']);
run(process.execPath, ['test/js-sdk-v2-frame-crop-test.mjs']);
run(process.execPath, ['test/js-sdk-v2-frame-ocr-test.mjs']);
run(process.execPath, ['test/js-sdk-v2-screenshot-test.mjs']);
run(process.execPath, ['test/js-sdk-v2-describe-test.mjs']);
run(process.execPath, ['test/js-sdk-v2-describe-context-test.mjs']);
run(process.execPath, ['test/js-sdk-v2-frontmost-test.mjs']);
run(process.execPath, ['test/js-sdk-v2-wait-foreground-test.mjs']);
const requireApple=process.argv.includes('--require-apple');
const requireNative=process.argv.includes('--require-native');
if(process.argv.slice(2).some(arg=>!['--require-apple','--require-native'].includes(arg)))throw new Error('Usage: check-js-sdk-runtime.mjs [--require-apple] [--require-native]');
if(requireApple && process.platform!=='darwin')throw new Error('SDK v2 Q1 NOT RUN: --require-apple requires macOS/Foundation/JavaScriptCore');
const temp = await mkdtemp(join(tmpdir(), 'ptios-js-sdk-v2-'));
try {
  const apple=process.platform==='darwin', windows=process.platform==='win32';
  const compiler=process.env.CXX || (apple?'xcrun':windows?'cl':'clang++');
  const msvc=/^(cl|cl\.exe)$/i.test(basename(compiler));
  const touchCore=join(temp,windows?'touch-core.exe':'touch-core');
  function compileCore(fixture,binary,allowMissing){
    const sources=[resolve(root,fixture)];
    if(['test/js-sdk-v2-touch-broker-test.cpp','test/js-sdk-v2-touch-native-test.cpp'].includes(fixture))sources.push(resolve(root,'test/js-sdk-v2-touch-broker-other.cpp'));
    if(['test/js-sdk-v2-app-test.cpp','test/js-sdk-v2-frontmost-core-test.cpp'].includes(fixture))sources.push(resolve(root,'test/js-sdk-v2-app-other.cpp'));
    if(fixture==='test/js-sdk-v2-feedback-core-test.cpp')sources.push(resolve(root,'test/js-sdk-v2-feedback-core-other.cpp'));
    if(fixture==='test/js-sdk-v2-modal-core-test.cpp')sources.push(resolve(root,'test/js-sdk-v2-modal-core-other.cpp'));
    if(['test/js-sdk-v2-device-test.cpp','test/js-sdk-v2-screen-test.cpp','test/js-sdk-v2-status-test.cpp','test/js-sdk-v2-settings-test.cpp','test/js-sdk-v2-geometry-test.cpp'].includes(fixture))sources.push(resolve(root,'test/js-sdk-v2-device-other.cpp'));
    const args=msvc?['/nologo','/std:c++14','/W4','/WX','/EHsc',...sources,`/Fe${binary}`,`/Fo${temp}${sep}`]:
      [...(apple&&!process.env.CXX?['clang++']:[]),'-std=c++14','-Wall','-Wextra','-Werror','-Wmisleading-indentation','-pthread',
        '-fsanitize=address,undefined','-fno-omit-frame-pointer',...sources,'-o',binary];
    return run(compiler,args,allowMissing);
  }
  const compiled=compileCore('test/js-sdk-v2-touch-core-test.cpp',touchCore,!apple&&!requireNative&&!process.env.CXX);
  if(compiled){
    run(touchCore,[]);
    const coordinate=join(temp,windows?'coordinate.exe':'coordinate');
    compileCore('test/js-sdk-v2-coordinate-test.cpp',coordinate,false);run(coordinate,[]);
    const broker=join(temp,windows?'touch-broker.exe':'touch-broker');
    compileCore('test/js-sdk-v2-touch-broker-test.cpp',broker,false);run(broker,[]);
    const native=join(temp,windows?'touch-native.exe':'touch-native');
    compileCore('test/js-sdk-v2-touch-native-test.cpp',native,false);run(native,[]);
    const rpc=join(temp,windows?'touch-rpc.exe':'touch-rpc');
    compileCore('test/js-sdk-v2-touch-rpc-test.cpp',rpc,false);run(rpc,[]);
    const systemInfo=join(temp,windows?'system-info.exe':'system-info');
    compileCore('test/js-sdk-v2-system-info-test.cpp',systemInfo,false);run(systemInfo,[]);
    const feedback=join(temp,windows?'feedback-core.exe':'feedback-core');
    compileCore('test/js-sdk-v2-feedback-core-test.cpp',feedback,false);run(feedback,[]);
    const modal=join(temp,windows?'modal-core.exe':'modal-core');
    compileCore('test/js-sdk-v2-modal-core-test.cpp',modal,false);run(modal,[]);
    const appOpen=join(temp,windows?'app-open-core.exe':'app-open-core');
    compileCore('test/js-sdk-v2-app-open-core-test.cpp',appOpen,false);run(appOpen,[]);
    const zoom=join(temp,windows?'zoom-core.exe':'zoom-core');
    compileCore('test/js-sdk-v2-zoom-core-test.cpp',zoom,false);run(zoom,[]);
    const zoomNative=join(temp,windows?'zoom-native.exe':'zoom-native');
    compileCore('test/js-sdk-v2-zoom-native-test.cpp',zoomNative,false);run(zoomNative,[]);
    const storageStat=join(temp,windows?'storage-stat-core.exe':'storage-stat-core');
    compileCore('test/js-sdk-v2-storage-stat-core-test.cpp',storageStat,false);run(storageStat,[]);
    for(const name of ['coordinate-basis','frame-geometry','storage-digest','storage-list','file-read-at','app-url','deferred-readiness','ui-readiness','ui-batch','clipboard-readiness','storage-removal','ui-local-host','own-app-read','ui-broker','ax-probe']){
      const binary=join(temp,windows?name+'-core.exe':name+'-core');
      compileCore('test/js-sdk-v2-'+name+'-core-test.cpp',binary,false);run(binary,[]);
    }
    const app=join(temp,windows?'app.exe':'app');
    compileCore('test/js-sdk-v2-app-test.cpp',app,false);run(app,[]);
    const appInfo=join(temp,windows?'app-info.exe':'app-info');
    compileCore('test/js-sdk-v2-app-info-test.cpp',appInfo,false);run(appInfo,[]);
    const appState=join(temp,windows?'app-state.exe':'app-state');
    compileCore('test/js-sdk-v2-app-state-test.cpp',appState,false);run(appState,[]);
    const appList=join(temp,windows?'app-list.exe':'app-list');
    compileCore('test/js-sdk-v2-app-list-test.cpp',appList,false);run(appList,[]);
    const frontmostCore=join(temp,windows?'frontmost-core.exe':'frontmost-core');
    compileCore('test/js-sdk-v2-frontmost-core-test.cpp',frontmostCore,false);run(frontmostCore,[]);
    const waitAppCore=join(temp,windows?'wait-app-core.exe':'wait-app-core');
    compileCore('test/js-sdk-v2-wait-app-core-test.cpp',waitAppCore,false);run(waitAppCore,[]);
    const device=join(temp,windows?'device.exe':'device');
    compileCore('test/js-sdk-v2-device-test.cpp',device,false);run(device,[]);
    const screen=join(temp,windows?'screen.exe':'screen');
    compileCore('test/js-sdk-v2-screen-test.cpp',screen,false);run(screen,[]);
    const geometry=join(temp,windows?'geometry.exe':'geometry');
    compileCore('test/js-sdk-v2-geometry-test.cpp',geometry,false);run(geometry,[]);
    const status=join(temp,windows?'status.exe':'status');
    compileCore('test/js-sdk-v2-status-test.cpp',status,false);run(status,[]);
    const settings=join(temp,windows?'settings.exe':'settings');
    compileCore('test/js-sdk-v2-settings-test.cpp',settings,false);run(settings,[]);
    const fileSlots=join(temp,windows?'file-slots.exe':'file-slots');
    compileCore('test/js-sdk-v2-file-slots-test.cpp',fileSlots,false);run(fileSlots,[]);
    const createCore=join(temp,windows?'storage-create-core.exe':'storage-create-core');
    compileCore('test/js-sdk-v2-storage-create-core-test.cpp',createCore,false);run(createCore,[]);
    const frameCore=join(temp,windows?'frame-core.exe':'frame-core');
    compileCore('test/js-sdk-v2-frame-core-test.cpp',frameCore,false);run(frameCore,[]);
    const colorCore=join(temp,windows?'frame-color-core.exe':'frame-color-core');
    compileCore('test/js-sdk-v2-frame-color-core-test.cpp',colorCore,false);run(colorCore,[]);
    const scanCore=join(temp,windows?'frame-scan-core.exe':'frame-scan-core');
    compileCore('test/js-sdk-v2-frame-scan-core-test.cpp',scanCore,false);run(scanCore,[]);
    const multiCore=join(temp,windows?'frame-multi-core.exe':'frame-multi-core');
    compileCore('test/js-sdk-v2-frame-multi-core-test.cpp',multiCore,false);run(multiCore,[]);
    const imageCore=join(temp,windows?'image-core.exe':'image-core');
    compileCore('test/js-sdk-v2-image-core-test.cpp',imageCore,false);run(imageCore,[]);
    const matchCore=join(temp,windows?'match-core.exe':'match-core');
    compileCore('test/js-sdk-v2-frame-match-core-test.cpp',matchCore,false);run(matchCore,[]);
    const cropCore=join(temp,windows?'crop-core.exe':'crop-core');
    compileCore('test/js-sdk-v2-frame-crop-core-test.cpp',cropCore,false);run(cropCore,[]);
    const waitImageCore=join(temp,windows?'wait-image-core.exe':'wait-image-core');
    compileCore('test/js-sdk-v2-wait-image-core-test.cpp',waitImageCore,false);run(waitImageCore,[]);
    const ocrCore=join(temp,windows?'frame-ocr-core.exe':'frame-ocr-core');
    compileCore('test/js-sdk-v2-frame-ocr-core-test.cpp',ocrCore,false);run(ocrCore,[]);
    const waitTextCore=join(temp,windows?'wait-text-core.exe':'wait-text-core');
    compileCore('test/js-sdk-v2-wait-text-core-test.cpp',waitTextCore,false);run(waitTextCore,[]);
    const screenshotCore=join(temp,windows?'screenshot-core.exe':'screenshot-core');
    compileCore('test/js-sdk-v2-screenshot-core-test.cpp',screenshotCore,false);run(screenshotCore,[]);
    const describeCore=join(temp,windows?'describe-core.exe':'describe-core');
    compileCore('test/js-sdk-v2-describe-core-test.cpp',describeCore,false);run(describeCore,[]);
    const describeContextCore=join(temp,windows?'describe-context-core.exe':'describe-context-core');
    compileCore('test/js-sdk-v2-describe-context-core-test.cpp',describeContextCore,false);run(describeContextCore,[]);
    const importPolicy=join(temp,windows?'examples-import-policy.exe':'examples-import-policy');
    compileCore('test/js-sdk-v2-examples-import-policy-test.cpp',importPolicy,false);run(importPolicy,[]);
    const helperQualification=join(temp,windows?'helper-qualification.exe':'helper-qualification');
    compileCore('test/js-sdk-v2-helper-qualification-core-test.cpp',helperQualification,false);run(helperQualification,[]);
    const recordedReplay=join(temp,windows?'recorded-replay-core.exe':'recorded-replay-core');
    compileCore('test/recorded-replay-core-test.cpp',recordedReplay,false);run(recordedReplay,[]);
  }else console.log(`SDK v2 native C++ touch/system/app fixtures SKIP: ${compiler} not found. Use CXX or --require-native to require compilation; no native PASS claimed.`);
  if(!apple){
    console.log('SDK v2 JavaScript/source Q0 PASS. Q1 Foundation/JSCore fixtures SKIP: require macOS/Xcode.');
  }else{
    // Test both link configurations before running the other Apple fixtures.
    // The enabled variant supplies a controlled same-image symbol, not AX.
    for(const linked of [false,true]){
      const binary=join(temp,linked?'ui-local-host-linked':'ui-local-host-unlinked');
      run('xcrun',['clang++','-std=c++14','-fobjc-arc','-fobjc-arc-exceptions','-Wall','-Wextra','-Werror',
        '-Wno-nullability-completeness','-fsanitize=address,undefined','-fno-omit-frame-pointer',
        ...(linked?['-DTLINK_SDK_AX_EXISTING_READ_LANE=1']:[]),'-framework','Foundation','-framework','JavaScriptCore',
        resolve(root,'test/js-sdk-v2-ui-local-host-runtime-test.mm'),'-o',binary]);
      run(binary,[]);
      console.log('SDK UI diagnostic '+(linked?'strong-linked fixture':'unlinked fixture')+' PASS; no device authority.');
    }
    // Root and TrollStore CI invoke this Apple checker, not the standalone
    // TestHost package workflow. Syntax-check the same owned UIKit app sources
    // for both SDKs here; no link, package, signing, launch or device access.
    for(const sdk of ['iphoneos','iphonesimulator'])
      run(process.env.PYTHON||'python3',['scripts/build_tlink_testhost.py','--sdk',sdk,'--syntax-only']);
    const importPOSIX=join(temp,'examples-import-posix');
    run('xcrun',['clang++','-std=c++14','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-fno-omit-frame-pointer',
      resolve(root,'test/js-sdk-v2-examples-import-posix-test.cpp'),'-o',importPOSIX]);
    run(importPOSIX,[resolve(root,'Examples-JavaScript-v2')]);
    const importAdapter=join(temp,'examples-import-adapter');
    run('xcrun',['clang++','-std=c++14','-fobjc-arc','-fobjc-arc-exceptions','-Wall','-Wextra','-Werror',
      '-Wno-nullability-completeness','-fsanitize=address,undefined','-fno-omit-frame-pointer','-framework','Foundation',
      resolve(root,'shared/jsruntime/TLinkJSExamplesImport.mm'),resolve(root,'test/js-sdk-v2-examples-import-adapter-test.mm'),'-o',importAdapter]);
    run(importAdapter,[]);
    const recordedArtifact=join(temp,'recorded-artifact');
    run('xcrun',['clang++','-std=c++14','-fobjc-arc','-fobjc-arc-exceptions','-Wall','-Wextra','-Werror','-Wno-nullability-completeness',
      '-fsanitize=address,undefined','-fno-omit-frame-pointer','-framework','Foundation','-framework','CoreFoundation',
      resolve(root,'test/recorded-artifact-runtime-test.mm'),'-o',recordedArtifact]);
    run(recordedArtifact,[]);
    const recordedAdapter=join(temp,'recorded-replay-troll');
    run('xcrun',['clang++','-std=c++14','-fobjc-arc','-fobjc-arc-exceptions','-Wall','-Wextra','-Werror','-Wno-nullability-completeness',
      '-fsanitize=address,undefined','-fno-omit-frame-pointer','-framework','Foundation','-framework','CoreFoundation',
      resolve(root,'test/recorded-replay-troll-runtime-test.mm'),'-o',recordedAdapter]);
    run(recordedAdapter,[]);
    const helperQualificationRuntime=join(temp,'helper-qualification-runtime');
    run('xcrun',['clang++','-std=c++14','-fobjc-arc','-fobjc-arc-exceptions','-Wall','-Wextra','-Werror','-Wno-nullability-completeness',
      '-fsanitize=address,undefined','-fno-omit-frame-pointer','-framework','Foundation','-framework','CoreFoundation','-framework','JavaScriptCore',
      resolve(root,'shared/jsruntime/TLinkJSManifest.mm'),resolve(root,'shared/jsruntime/TLinkJSSDKBootstrap.mm'),resolve(root,'shared/TLinkJSFileHandle.mm'),
      resolve(root,'pccontrol/jsruntime/TLinkJSHelperProtocol.mm'),resolve(root,'test/js-sdk-v2-helper-qualification-runtime-test.mm'),'-o',helperQualificationRuntime]);
    run(helperQualificationRuntime,[resolve(root,'Examples-JavaScript-v2')]);
    const binary = join(temp, 'bundle-test');
    run('xcrun', ['clang++', '-std=c++14', '-fobjc-arc', '-fobjc-arc-exceptions', '-Wall', '-Wextra', '-Werror',
      '-Wno-nullability-completeness', '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
      '-framework', 'Foundation', '-framework', 'CoreFoundation', '-framework', 'JavaScriptCore',
      resolve(root, 'shared/jsruntime/TLinkJSManifest.mm'), resolve(root, 'shared/jsruntime/TLinkJSSDKBootstrap.mm'),resolve(root,'shared/TLinkJSFileHandle.mm'),
      resolve(root, 'test/js-sdk-v2-bundle-test.mm'), '-o', binary]);
    run(binary, []);
    const blockedRuntime=join(temp,'unavailable-capabilities-runtime');
    run('xcrun',['clang++','-std=c++14','-fobjc-arc','-fobjc-arc-exceptions','-Wall','-Wextra','-Werror','-Wno-nullability-completeness',
      '-fsanitize=address,undefined','-fno-omit-frame-pointer','-framework','Foundation','-framework','CoreFoundation','-framework','JavaScriptCore',
      resolve(root,'shared/jsruntime/TLinkJSManifest.mm'),resolve(root,'shared/jsruntime/TLinkJSSDKBootstrap.mm'),resolve(root,'shared/TLinkJSFileHandle.mm'),
      resolve(root,'test/js-sdk-v2-unavailable-capabilities-runtime-test.mm'),'-o',blockedRuntime]);
    run(blockedRuntime,[resolve(root,'test/fixtures/js-sdk-v2-unavailable-probe.js'),resolve(root,'test/fixtures/js-sdk-v2-unavailable-capabilities.json')]);
    // The closed production gate above is tested through the actual bootstrap.
    // These independent native prerequisites use only controlled fixtures;
    // neither executable can register or activate a shipping provider.
    for(const [name,frameworks] of [['ui-readiness',['Foundation','JavaScriptCore']],['prepared-button',['Foundation','CoreFoundation','CoreGraphics']],['ui-batch',['Foundation','CoreFoundation','CoreGraphics']],['clipboard-readiness',['Foundation','CoreFoundation']],['own-app-read',['Foundation','JavaScriptCore']],['ui-broker',['Foundation','JavaScriptCore']]]){
      const binary=join(temp,name+'-runtime');
      run('xcrun',['clang++','-std=c++14','-fobjc-arc','-fobjc-arc-exceptions','-Wall','-Wextra','-Werror',
        '-Wno-nullability-completeness','-fsanitize=address,undefined','-fno-omit-frame-pointer',
        ...frameworks.flatMap(framework=>['-framework',framework]),resolve(root,'test/js-sdk-v2-'+name+'-runtime-test.mm'),'-o',binary]);
      run(binary,[]);
    }
    run('xcrun',['--sdk','iphoneos','clang++','-std=c++14','-arch','arm64','-miphoneos-version-min=15.0',
      '-fobjc-arc','-fobjc-arc-exceptions','-Wall','-Wextra','-Werror','-Wno-nullability-completeness',
      '-fsyntax-only',resolve(root,'test/js-sdk-v2-ui-foreground-syntax.mm')]);
    // Match shipping Root/TrollStore macro and include order, not just isolated headers.
    run('xcrun',['--sdk','iphoneos','clang++','-std=c++14','-arch','arm64','-miphoneos-version-min=15.0',
      '-fobjc-arc','-fobjc-arc-exceptions','-Wno-error','-Wno-nullability-completeness',
      '-DTLINK_SDK_AX_EXISTING_READ_LANE=1','-fsyntax-only',resolve(root,'shared/jsruntime/TLinkJSSDKBootstrap.mm')]);
    const feedbackRuntime=join(temp,'feedback-toast-runtime');
    run('xcrun',['clang++','-std=c++14','-fobjc-arc','-fobjc-arc-exceptions','-Wall','-Wextra','-Werror','-Wno-nullability-completeness',
      '-fsanitize=address,undefined','-fno-omit-frame-pointer','-framework','Foundation','-framework','CoreFoundation','-framework','JavaScriptCore',
      resolve(root,'shared/jsruntime/TLinkJSManifest.mm'),resolve(root,'shared/jsruntime/TLinkJSSDKBootstrap.mm'),resolve(root,'shared/TLinkJSFileHandle.mm'),
      resolve(root,'test/js-sdk-v2-feedback-runtime-test.mm'),'-o',feedbackRuntime]);
    run(feedbackRuntime,[]);
    const modalRuntime=join(temp,'feedback-modal-runtime');
    run('xcrun',['clang++','-std=c++14','-fobjc-arc','-fobjc-arc-exceptions','-Wall','-Wextra','-Werror','-Wno-nullability-completeness',
      '-fsanitize=address,undefined','-fno-omit-frame-pointer','-framework','Foundation','-framework','CoreFoundation','-framework','JavaScriptCore',
      resolve(root,'shared/jsruntime/TLinkJSManifest.mm'),resolve(root,'shared/jsruntime/TLinkJSSDKBootstrap.mm'),resolve(root,'shared/TLinkJSFileHandle.mm'),
      resolve(root,'test/js-sdk-v2-modal-runtime-test.mm'),'-o',modalRuntime]);
    run(modalRuntime,[]);
    const appOpenRuntime=join(temp,'app-open-runtime');
    run('xcrun',['clang++','-std=c++14','-fobjc-arc','-fobjc-arc-exceptions','-Wall','-Wextra','-Werror','-Wno-nullability-completeness',
      '-fsanitize=address,undefined','-fno-omit-frame-pointer','-framework','Foundation','-framework','CoreFoundation','-framework','JavaScriptCore',
      resolve(root,'shared/jsruntime/TLinkJSManifest.mm'),resolve(root,'shared/jsruntime/TLinkJSSDKBootstrap.mm'),resolve(root,'shared/TLinkJSFileHandle.mm'),
      resolve(root,'test/js-sdk-v2-app-open-runtime-test.mm'),'-o',appOpenRuntime]);
    run(appOpenRuntime,[]);
    const appOpenRootRuntime=join(temp,'app-open-root-runtime');
    run('xcrun',['clang++','-std=c++14','-fobjc-arc','-fobjc-arc-exceptions','-Wall','-Wextra','-Werror','-Wno-nullability-completeness',
      '-fsanitize=address,undefined','-fno-omit-frame-pointer','-framework','Foundation','-framework','CoreFoundation',
      resolve(root,'test/js-sdk-v2-app-open-root-runtime-test.mm'),'-o',appOpenRootRuntime]);
    run(appOpenRootRuntime,[]);
    const zoomRuntime=join(temp,'zoom-runtime');
    run('xcrun',['clang++','-std=c++14','-fobjc-arc','-fobjc-arc-exceptions','-Wall','-Wextra','-Werror','-Wno-nullability-completeness',
      '-fsanitize=address,undefined','-fno-omit-frame-pointer','-framework','Foundation','-framework','CoreFoundation','-framework','JavaScriptCore',
      resolve(root,'shared/jsruntime/TLinkJSManifest.mm'),resolve(root,'shared/jsruntime/TLinkJSSDKBootstrap.mm'),resolve(root,'shared/TLinkJSFileHandle.mm'),
      resolve(root,'test/js-sdk-v2-zoom-runtime-test.mm'),'-o',zoomRuntime]);
    run(zoomRuntime,[]);
    const storageRuntime=join(temp,'storage-runtime');
    run('xcrun',['clang++','-std=c++14','-fobjc-arc','-fobjc-arc-exceptions','-Wall','-Wextra','-Werror',
      '-Wno-nullability-completeness','-fsanitize=address,undefined','-fno-omit-frame-pointer',
      '-framework','Foundation','-framework','CoreFoundation','-framework','JavaScriptCore',
      resolve(root,'shared/jsruntime/TLinkJSManifest.mm'),resolve(root,'shared/jsruntime/TLinkJSSDKBootstrap.mm'),resolve(root,'shared/TLinkJSFileHandle.mm'),
      resolve(root,'test/js-sdk-v2-storage-runtime-test.mm'),'-o',storageRuntime]);
    run(storageRuntime,[]);
    for(const name of ['storage-list','app-url']){
      const executable=join(temp,name+'-runtime');
      run('xcrun',['clang++','-std=c++14','-fobjc-arc','-fobjc-arc-exceptions','-Wall','-Wextra','-Werror',
        '-Wno-nullability-completeness','-fsanitize=address,undefined','-fno-omit-frame-pointer',
        '-framework','Foundation','-framework','CoreFoundation','-framework','JavaScriptCore',
        resolve(root,'shared/jsruntime/TLinkJSManifest.mm'),resolve(root,'shared/jsruntime/TLinkJSSDKBootstrap.mm'),resolve(root,'shared/TLinkJSFileHandle.mm'),
        resolve(root,'test/js-sdk-v2-'+name+'-runtime-test.mm'),'-o',executable]);
      run(executable,[]);
    }
    const coordinateBasisRuntime=join(temp,'coordinate-basis-runtime');
    run('xcrun',['clang++','-std=c++14','-fobjc-arc','-fobjc-arc-exceptions','-Wall','-Wextra','-Werror','-Wno-nullability-completeness',
      '-fsanitize=address,undefined','-fno-omit-frame-pointer','-framework','Foundation','-framework','CoreFoundation','-framework','CoreGraphics','-framework','JavaScriptCore',
      resolve(root,'shared/jsruntime/TLinkJSManifest.mm'),resolve(root,'shared/jsruntime/TLinkJSSDKBootstrap.mm'),resolve(root,'shared/TLinkJSFileHandle.mm'),
      resolve(root,'test/js-sdk-v2-coordinate-basis-runtime-test.mm'),'-o',coordinateBasisRuntime]);
    run(coordinateBasisRuntime,[]);
    const digestRuntime=join(temp,'storage-digest-runtime');
    run('xcrun',['clang++','-std=c++14','-fobjc-arc','-fobjc-arc-exceptions','-Wall','-Wextra','-Werror','-Wno-nullability-completeness',
      '-fsanitize=address,undefined','-fno-omit-frame-pointer','-framework','Foundation',
      resolve(root,'test/js-sdk-v2-storage-digest-runtime-test.mm'),'-o',digestRuntime]);
    run(digestRuntime,[]);
    const frameGeometryRuntime=join(temp,'frame-geometry-runtime');
    run('xcrun',['clang++','-std=c++14','-fobjc-arc','-fobjc-arc-exceptions','-Wall','-Wextra','-Werror','-Wno-nullability-completeness',
      '-fsanitize=address,undefined','-fno-omit-frame-pointer','-framework','Foundation','-framework','CoreFoundation','-framework','CoreGraphics','-framework','JavaScriptCore',
      resolve(root,'shared/jsruntime/TLinkJSManifest.mm'),resolve(root,'shared/jsruntime/TLinkJSSDKBootstrap.mm'),resolve(root,'shared/TLinkJSFileHandle.mm'),
      resolve(root,'test/js-sdk-v2-frame-geometry-runtime-test.mm'),'-o',frameGeometryRuntime]);
    run(frameGeometryRuntime,[]);
    const fileRuntime=join(temp,'file-runtime');
    run('xcrun',['clang++','-std=c++14','-fobjc-arc','-fobjc-arc-exceptions','-Wall','-Wextra','-Werror',
      '-Wno-nullability-completeness','-fsanitize=address,undefined','-fno-omit-frame-pointer',
      '-framework','Foundation','-framework','CoreFoundation','-framework','JavaScriptCore',
      resolve(root,'shared/jsruntime/TLinkJSManifest.mm'),resolve(root,'shared/jsruntime/TLinkJSSDKBootstrap.mm'),resolve(root,'shared/TLinkJSFileHandle.mm'),
      resolve(root,'test/js-sdk-v2-file-runtime-test.mm'),'-o',fileRuntime]);
    run(fileRuntime,[]);
    const createRuntime=join(temp,'storage-create-runtime');
    run('xcrun',['clang++','-std=c++14','-fobjc-arc','-fobjc-arc-exceptions','-Wall','-Wextra','-Werror',
      '-Wno-nullability-completeness','-fsanitize=address,undefined','-fno-omit-frame-pointer',
      '-framework','Foundation','-framework','CoreFoundation','-framework','JavaScriptCore',
      resolve(root,'shared/jsruntime/TLinkJSManifest.mm'),resolve(root,'shared/jsruntime/TLinkJSSDKBootstrap.mm'),resolve(root,'shared/TLinkJSFileHandle.mm'),
      resolve(root,'test/js-sdk-v2-storage-create-runtime-test.mm'),'-o',createRuntime]);
    run(createRuntime,[]);
    const frameRuntime=join(temp,'frame-sdk-runtime');
    run('xcrun',['clang++','-std=c++14','-fobjc-arc','-fobjc-arc-exceptions','-Wall','-Wextra','-Werror',
      '-Wno-nullability-completeness','-fsanitize=address,undefined','-fno-omit-frame-pointer',
      '-framework','Foundation','-framework','CoreFoundation','-framework','JavaScriptCore',
      resolve(root,'shared/jsruntime/TLinkJSManifest.mm'),resolve(root,'shared/jsruntime/TLinkJSSDKBootstrap.mm'),resolve(root,'shared/TLinkJSFileHandle.mm'),
      resolve(root,'test/js-sdk-v2-frame-runtime-test.mm'),'-o',frameRuntime]);
    run(frameRuntime,[]);
    const ocrRuntime=join(temp,'frame-ocr-sdk-runtime');
    run('xcrun',['clang++','-std=c++14','-fobjc-arc','-fobjc-arc-exceptions','-Wall','-Wextra','-Werror',
      '-Wno-nullability-completeness','-fsanitize=address,undefined','-fno-omit-frame-pointer',
      '-framework','Foundation','-framework','CoreFoundation','-framework','JavaScriptCore',
      resolve(root,'shared/jsruntime/TLinkJSManifest.mm'),resolve(root,'shared/jsruntime/TLinkJSSDKBootstrap.mm'),resolve(root,'shared/TLinkJSFileHandle.mm'),
      resolve(root,'test/js-sdk-v2-frame-ocr-runtime-test.mm'),'-o',ocrRuntime]);
    run(ocrRuntime,[]);
    const imageRuntime=join(temp,'image-sdk-runtime');
    run('xcrun',['clang++','-std=c++14','-fobjc-arc','-fobjc-arc-exceptions','-Wall','-Wextra','-Werror',
      '-Wno-nullability-completeness','-fsanitize=address,undefined','-fno-omit-frame-pointer',
      '-framework','Foundation','-framework','CoreFoundation','-framework','JavaScriptCore','-framework','CoreGraphics','-framework','ImageIO',
      resolve(root,'shared/jsruntime/TLinkJSManifest.mm'),resolve(root,'shared/jsruntime/TLinkJSSDKBootstrap.mm'),resolve(root,'shared/TLinkJSFileHandle.mm'),
      resolve(root,'test/js-sdk-v2-image-runtime-test.mm'),'-o',imageRuntime]);
    run(imageRuntime,[]);
    const screenshotRuntime=join(temp,'screenshot-sdk-runtime');
    run('xcrun',['clang++','-std=c++14','-fobjc-arc','-fobjc-arc-exceptions','-Wall','-Wextra','-Werror',
      '-Wno-nullability-completeness','-fsanitize=address,undefined','-fno-omit-frame-pointer',
      '-framework','Foundation','-framework','CoreFoundation','-framework','JavaScriptCore','-framework','CoreGraphics','-framework','ImageIO',
      resolve(root,'shared/jsruntime/TLinkJSManifest.mm'),resolve(root,'shared/jsruntime/TLinkJSSDKBootstrap.mm'),resolve(root,'shared/TLinkJSFileHandle.mm'),
      resolve(root,'test/js-sdk-v2-screenshot-runtime-test.mm'),'-o',screenshotRuntime]);
    run(screenshotRuntime,[]);
    const describeRuntime=join(temp,'describe-sdk-runtime');
    run('xcrun',['clang++','-std=c++14','-fobjc-arc','-fobjc-arc-exceptions','-Wall','-Wextra','-Werror',
      '-Wno-nullability-completeness','-fsanitize=address,undefined','-fno-omit-frame-pointer',
      '-framework','Foundation','-framework','CoreFoundation','-framework','JavaScriptCore',
      resolve(root,'shared/jsruntime/TLinkJSManifest.mm'),resolve(root,'shared/jsruntime/TLinkJSSDKBootstrap.mm'),resolve(root,'shared/TLinkJSFileHandle.mm'),
      resolve(root,'test/js-sdk-v2-describe-runtime-test.mm'),'-o',describeRuntime]);
    run(describeRuntime,[]);
    const describeContextRuntime=join(temp,'describe-context-sdk-runtime');
    run('xcrun',['clang++','-std=c++14','-fobjc-arc','-fobjc-arc-exceptions','-Wall','-Wextra','-Werror',
      '-Wno-nullability-completeness','-fsanitize=address,undefined','-fno-omit-frame-pointer',
      '-framework','Foundation','-framework','CoreFoundation','-framework','JavaScriptCore',
      resolve(root,'shared/jsruntime/TLinkJSManifest.mm'),resolve(root,'shared/jsruntime/TLinkJSSDKBootstrap.mm'),resolve(root,'shared/TLinkJSFileHandle.mm'),
      resolve(root,'test/js-sdk-v2-describe-context-runtime-test.mm'),'-o',describeContextRuntime]);
    run(describeContextRuntime,[]);
    const touchRuntime=join(temp,'touch-runtime');
    run('xcrun',['clang++','-std=c++14','-fobjc-arc','-fobjc-arc-exceptions','-Wall','-Wextra','-Werror',
      '-Wno-nullability-completeness','-fsanitize=address,undefined','-fno-omit-frame-pointer',
      '-framework','Foundation','-framework','CoreFoundation','-framework','JavaScriptCore',
      resolve(root,'shared/jsruntime/TLinkJSManifest.mm'),resolve(root,'shared/jsruntime/TLinkJSSDKBootstrap.mm'),resolve(root,'shared/TLinkJSFileHandle.mm'),
      resolve(root,'test/js-sdk-v2-touch-runtime-test.mm'),'-o',touchRuntime]);
    run(touchRuntime,[]);
    for(const [path,label,target] of [
      ['pccontrol/jsruntime/TLinkAppQueriesRoot.inc','Root','SDKAppRootRegistration.inc'],
      ['stream-app/streamd/TLinkAppQueriesTroll.inc','TrollStore','SDKAppTrollRegistration.inc']]){
      const source=(await readFile(resolve(root,path),'utf8')).replaceAll('\r\n','\n');
      const begin=`// BEGIN SDK v2 ${label} app observation registration.`,end=`// END SDK v2 ${label} app observation registration.`;
      const start=source.indexOf(begin),finish=source.indexOf(end,start+begin.length);
      if(start<0||finish<0||source.indexOf(begin,start+1)>=0)throw new Error(`Missing/ambiguous current app registration: ${path}`);
      await writeFile(join(temp,target),source.slice(start,finish),'utf8');
    }
    const appRuntime=join(temp,'app-runtime');
    run('xcrun',['clang++','-std=c++14','-fobjc-arc','-fobjc-arc-exceptions','-Wall','-Wextra','-Werror',
      '-Wno-nullability-completeness','-fsanitize=address,undefined','-fno-omit-frame-pointer',
      '-framework','Foundation','-framework','CoreFoundation','-framework','JavaScriptCore','-framework','CoreGraphics','-I',temp,
      resolve(root,'shared/jsruntime/TLinkJSManifest.mm'),resolve(root,'shared/jsruntime/TLinkJSSDKBootstrap.mm'),resolve(root,'shared/TLinkJSFileHandle.mm'),
      resolve(root,'test/js-sdk-v2-app-runtime-test.mm'),'-o',appRuntime]);
    run(appRuntime,[]);
    const frontmostRuntime=join(temp,'frontmost-jsc-runtime');
    run('xcrun',['clang++','-std=c++14','-fobjc-arc','-fobjc-arc-exceptions','-Wall','-Wextra','-Werror',
      '-Wno-nullability-completeness','-fsanitize=address,undefined','-fno-omit-frame-pointer',
      '-framework','Foundation','-framework','CoreFoundation','-framework','JavaScriptCore',
      resolve(root,'shared/jsruntime/TLinkJSManifest.mm'),resolve(root,'shared/jsruntime/TLinkJSSDKBootstrap.mm'),resolve(root,'shared/TLinkJSFileHandle.mm'),
      resolve(root,'test/js-sdk-v2-frontmost-jsc-runtime-test.mm'),'-o',frontmostRuntime]);
    run(frontmostRuntime,[]);
    const waitAppRuntime=join(temp,'wait-app-runtime');
    run('xcrun',['clang++','-std=c++14','-fobjc-arc','-fobjc-arc-exceptions','-Wall','-Wextra','-Werror',
      '-Wno-nullability-completeness','-fsanitize=address,undefined','-fno-omit-frame-pointer',
      '-framework','Foundation','-framework','CoreFoundation',resolve(root,'test/js-sdk-v2-wait-app-runtime-test.mm'),'-o',waitAppRuntime]);
    run(waitAppRuntime,[]);
    const waitForegroundRuntime=join(temp,'wait-foreground-jsc');
    run('xcrun',['clang++','-std=c++14','-fobjc-arc','-fobjc-arc-exceptions','-Wall','-Wextra','-Werror',
      '-Wno-nullability-completeness','-fsanitize=address,undefined','-fno-omit-frame-pointer',
      '-framework','Foundation','-framework','CoreFoundation','-framework','JavaScriptCore',
      resolve(root,'shared/jsruntime/TLinkJSManifest.mm'),resolve(root,'shared/jsruntime/TLinkJSSDKBootstrap.mm'),resolve(root,'shared/TLinkJSFileHandle.mm'),
      resolve(root,'test/js-sdk-v2-wait-foreground-jsc-test.mm'),'-o',waitForegroundRuntime]);
    run(waitForegroundRuntime,[]);
    const appInfoDarwin=join(temp,'app-info-darwin');
    run('xcrun',['clang++','-std=c++14','-fobjc-arc','-fobjc-arc-exceptions','-Wall','-Wextra','-Werror',
      '-fsanitize=address,undefined','-fno-omit-frame-pointer','-framework','Foundation','-framework','CoreFoundation',
      resolve(root,'shared/TLinkAppQueriesDarwin.mm'),resolve(root,'test/js-sdk-v2-app-info-darwin-test.mm'),'-o',appInfoDarwin]);
    run(appInfoDarwin,[]);
    const observationProjects=join(temp,'testhost-v2-observation-projects');
    run(process.execPath,['scripts/prepare-testhost-sdk-v2-observations.mjs',observationProjects]);
    const testhostObservationRuntime=join(temp,'testhost-observations-runtime');
    run('xcrun',['clang++','-std=c++14','-fobjc-arc','-fobjc-arc-exceptions','-Wall','-Wextra','-Werror','-Wno-nullability-completeness',
      '-fsanitize=address,undefined','-fno-omit-frame-pointer','-framework','Foundation','-framework','CoreFoundation','-framework','JavaScriptCore','-framework','CoreGraphics',
      resolve(root,'shared/jsruntime/TLinkJSManifest.mm'),resolve(root,'shared/jsruntime/TLinkJSSDKBootstrap.mm'),resolve(root,'shared/TLinkJSFileHandle.mm'),
      resolve(root,'shared/TLinkAppQueriesDarwin.mm'),resolve(root,'test/js-sdk-v2-testhost-observations-runtime-test.mm'),'-o',testhostObservationRuntime]);
    run(testhostObservationRuntime,[observationProjects]);
    const deviceRuntime=join(temp,'device-runtime');
    run('xcrun',['clang++','-std=c++14','-fobjc-arc','-fobjc-arc-exceptions','-Wall','-Wextra','-Werror',
      '-Wno-nullability-completeness','-fsanitize=address,undefined','-fno-omit-frame-pointer',
      '-framework','Foundation','-framework','CoreFoundation','-framework','JavaScriptCore','-framework','CoreGraphics','-I',temp,
      resolve(root,'shared/jsruntime/TLinkJSManifest.mm'),resolve(root,'shared/jsruntime/TLinkJSSDKBootstrap.mm'),resolve(root,'shared/TLinkJSFileHandle.mm'),
      resolve(root,'shared/TLinkAppQueriesDarwin.mm'),resolve(root,'test/js-sdk-v2-device-runtime-test.mm'),'-o',deviceRuntime]);
    run(deviceRuntime,[]);
  }
} finally { await rm(temp, {recursive: true, force: true, maxRetries: 5, retryDelay: 100}); }
console.log('S2/S3 typed providers (including private image open/close, frame.matchImage, frame.crop, wait.image, frame.ocr, wait.text, screen.screenshot and partial screen.describe) and S4a/b/c/d/e/f partial status/read-only settings/live geometry/direct foreground/app wait/describe context are source-wired. Apple/device evidence, remaining S3 vision/storage, Rich providers and S5 remain outstanding; no physical qualification is claimed.');
