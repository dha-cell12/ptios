import assert from 'node:assert/strict';
import { mkdtemp, readFile, writeFile, rm } from 'node:fs/promises';
import { tmpdir } from 'node:os';
import { basename, dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { spawnSync } from 'node:child_process';
import {restoreBitmap} from './lib/bitmap-resources-baseline.mjs';
import {restoreImageStoreOps,checkImageStoreOpsFixture} from './lib/image-store-ops-baseline.mjs';
const root = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const source = (await readFile(join(root, 'pccontrol/Image.xm'), 'utf8')).replaceAll('\r\n', '\n');
const storePolicy=(await readFile(join(root,'shared/TLinkTemplatePolicy.h'),'utf8')).replaceAll('\r\n','\n');
const storeOracle=(await readFile(join(root,'test/fixtures/image-store-ops-before-consolidation.inc'),'utf8')).replaceAll('\r\n','\n');
checkImageStoreOpsFixture(storeOracle);
for(const [text,kind] of [[source,'image'],[storePolicy,'policy']]){
  const previous=restoreImageStoreOps(text,kind);assert.notEqual(previous,text,'complete preceding store operations '+kind);
  assert.equal(restoreImageStoreOps(previous,kind),previous);
  assert.throws(()=>restoreImageStoreOps(text+'\n// unrelated edit\n',kind),/complete shared (image store operations|scoped slot)/);
}
restoreBitmap(source,'image');
const section = (begin, end) => {
  const a = source.indexOf(begin), b = source.indexOf(end, a);
  assert.ok(a >= 0 && b > a, `Missing fixture section: ${begin}`); return source.slice(a, b);
};
function bodyAfter(start, text = source) {
  const a = text.indexOf('{', start); assert.ok(a >= 0);
  // Strings/comments in these queue blocks have no unmatched braces.
  let depth = 1, b = a + 1;
  for (; b < text.length && depth; ++b) { if (text[b] === '{') ++depth; if (text[b] === '}') --depth; }
  assert.equal(depth, 0); return text.slice(a + 1, b - 1);
}
for (const match of source.matchAll(/TLinkNativeDispatchSync\(zx_imageQueue\(\), \^/g)) {
  const queueBody = bodyAfter(match.index);
  assert.doesNotMatch(queueBody, /zx_findTemplateSAD|cvtColor|\.clone\(|resize\(|zx_readBGRA|zx_parsePointTable|zx_renderBGRA|imdecode|imread/,
    'Store critical sections must only manage metadata/references');
}
assert.doesNotMatch(source, /dispatch_sync\(zx_imageQueue\(|\.released|gNext(?:Frame|Image)Id\+\+|\bimread\(/);
assert.equal([...source.matchAll(/CFAbsoluteTimeGetCurrent\(/g)].length, 1, 'Only legacy published wall timestamp remains');
assert.match(source, /frame\.capturedAtMs = \(uint64_t\)\(CFAbsoluteTimeGetCurrent/);
assert.match(source, /dispatch_source_set_timer[\s\S]*gFrameStore\.empty\(\) \? DISPATCH_TIME_FOREVER[\s\S]*DISPATCH_TIME_FOREVER, NSEC_PER_MSEC/);
assert.match(source, /TLinkImagePixels\(CGImageGetWidth\(screen\)[\s\S]*zx_reservePayload\(TLinkImageKind::Frame[\s\S]*zx_renderBGRAFromCGImage\(screen/);
const decoder = section('static cv::Mat zx_decodeBoundedImage(', '// BEGIN structured image open.');
assert.doesNotMatch(decoder,/openStoredImage|zx_openImage/);
assert.match(decoder, /readDataOfLength:maxEncodedBytes \+ 1/);
assert.match(decoder, /CGImageSourceCopyPropertiesAtIndex[\s\S]*TLinkImagePixels[\s\S]*zx_reservePayload[\s\S]*cv::imdecode/);
assert.match(decoder, /gray\.cols == \(int\)height && gray\.rows == \(int\)width/);
assert.match(await readFile(join(root, 'pccontrol/Makefile'), 'utf8'), /pccontrol_FRAMEWORKS = [^\n]*ImageIO/);
for (const name of ['handleFrameCaptureTaskFromRawData', 'handleFindImageTaskFromRawData', 'matchImageInFrame',
  'handleColorInFrameTaskFromRawData', 'handleFrameBatchTaskFromRawData', 'zx_copyFrameGrayRegionForOCR']) {
  assert.match(bodyAfter(source.indexOf(name + '(')), /TLinkImageWork work\(gImageCompute\)/, `${name} needs compute admission`);
}
// Inspect each function's own __block locals: C++ lambdas cannot capture them.
// The portable core alone cannot diagnose this Objective-C++ language restriction.
const admissionFixtures = {};
for (const [label, name] of [['Find', 'matchImageInFrame'], ['Batch', 'handleFrameBatchTaskFromRawData']]) {
  const body = bodyAfter(source.indexOf(name + '('));
  const blockLocals = [...body.matchAll(/__block\s+[^;]+?\b(\w+)\s*;/g)].map(match => match[1]);
  for (const lambda of body.matchAll(/\[&\]\s*\{/g)) {
    const computeBody = bodyAfter(lambda.index, body);
    for (const local of blockLocals) assert.doesNotMatch(computeBody, new RegExp(`\\b${local}\\b`),
      `${name}: C++ lambda must not capture __block local ${local}`);
  }
  const first = body.indexOf(label==='Find'?'    bool ok=false;':'    NSString *ret = nil;'), compute = body.indexOf('    [&] {', first);
  assert.ok(first >= 0 && compute > first);
  admissionFixtures[`Image${label}AdmissionUnderTest.inc`] = body.slice(first, compute);
  const lookup = body.slice(compute).match(/^\s*auto iit = \w+\.find\(imageId\);/m);
  assert.ok(lookup, `${name}: missing production compute lookup`);
  admissionFixtures[`Image${label}LookupUnderTest.inc`] = lookup[0];
}
// This fixture needs only the error constructor. Wire validators belong to the
// modern-image handler fixture and would be unused under macOS -Werror here.
const frameErrorHelper = section('static NSError *zx_frameError(', '// BEGIN typed frame/image wire admission.');
assert.doesNotMatch(frameErrorHelper, /\bstatic\s+bool\s+zx_/, 'Storage error fixture must not import wire validators');
const numericRelease=section('// BEGIN numeric frame release.','// END numeric frame release.');
assert.match(numericRelease,/__block size_t removed=0/);assert.match(numericRelease,/TLinkNativeDispatchSync\(zx_imageQueue\(\), \^\{/);
const portableRelease=numericRelease.replace('__block ','').replace('TLinkNativeDispatchSync(zx_imageQueue(), ^{','[&]{').replace('    });','    }();');
assert.doesNotMatch(portableRelease,/__block|TLinkNativeDispatchSync|\^\{/);
const numericImageRelease=section('// BEGIN numeric image release.','// END numeric image release.');
assert.match(numericImageRelease,/__block size_t removed=0/);assert.match(numericImageRelease,/TLinkNativeDispatchSync\(zx_imageQueue\(\), \^\{/);
const portableImageRelease=numericImageRelease.replace('__block ','').replace('TLinkNativeDispatchSync(zx_imageQueue(), ^{','[&]{').replace('    });','    }();');
assert.doesNotMatch(portableImageRelease,/__block|TLinkNativeDispatchSync|\^\{|gFrameStore|zx_rearmFrameExpiry|TLinkImageWork/);
// The owner predicate is prepared outside the Objective-C block, so no C++
// lambda captures its __block result variable. Portable and Foundation targets
// compile the same release bodies; only dispatch is synchronous on this host.
for(const release of [numericRelease,numericImageRelease]){
  assert.ok(release.indexOf('const auto matches=')<release.indexOf('TLinkNativeDispatchSync('));
  assert.match(release,/\[&request\]/);assert.match(release,/TLinkImageStoreRelease\(/);
}
const portableStore=text=>text.replaceAll('__block ','').replaceAll('TLinkNativeDispatchSync(zx_imageQueue(), ^{','[&]{').replaceAll('    });','    }();')
  .replaceAll('zx_ownerMatchesFrame(','frameMatches(').replaceAll('zx_ownerMatchesImage(','imageMatches(');
const currentStoreOps='namespace CurrentStoreOps {\n'+numericRelease+numericImageRelease+
  'static void zx_cleanupFramesLocked(uint64_t nowMs) {'+bodyAfter(source.indexOf('static void zx_cleanupFramesLocked(uint64_t nowMs)\n{'))+'}\n'+
  'static void zx_trimFramesLocked(void) {'+bodyAfter(source.indexOf('static void zx_trimFramesLocked(void)\n{'))+'}\n}\n';
const beforeStoreOps=portableStore(storeOracle),currentStoreOpsPortable=portableStore(currentStoreOps);
assert.doesNotMatch(beforeStoreOps+currentStoreOpsPortable,/__block|TLinkNativeDispatchSync|\^\{/);
const objectBody=bodyAfter(source.indexOf('NSString* handleImageObjectTaskFromRawData('));
const parserEnd=objectBody.indexOf('    if (action == 1) {');assert.ok(parserEnd>0);
const imageReleaseAction='NSString *imageReleaseActionUnderTest(UInt8 *eventData,NSError **error){'+objectBody.slice(0,parserEnd)+
  section('// BEGIN raw image release action.','// END raw image release action.').replace('    else if','    if')+'return nil;\n}\n';
const imageOpen=section('// BEGIN structured image open.','// END structured image open.');
const rawImageOpen=section('    else if (action == 2) {','    // BEGIN raw image release action.');
assert.match(imageOpen,/TLinkImageWork work\(gImageCompute\)/);
assert.match(imageOpen,/zx_decodeBoundedImage[\s\S]*zx_storeImageLocked[\s\S]*publishedId=imageId[\s\S]*value\.id=imageId/);
assert.doesNotMatch(imageOpen,/stringWithFormat:@"%u;;%d;;%d"|componentsSeparatedByString/);
assert.match(rawImageOpen,/TLinkNativeImageBody\(value\)/);
const imageOpenAction='NSString *imageOpenActionUnderTest(UInt8 *eventData,NSError **error){'+objectBody.slice(0,parserEnd)+rawImageOpen.replace('    else if','    if')+'return nil;\n}\n';
const imageCapture=section('// BEGIN structured image capture.','// END structured image capture.');
const rawImageCapture=objectBody.slice(parserEnd,objectBody.indexOf('    else if (action == 2) {',parserEnd));
assert.match(imageCapture,/TLinkNativeImageCaptureCrop[\s\S]*@finally\{CGImageRelease\(screen\);\}[\s\S]*@finally\{CGImageRelease\(cropped\);\}/);
assert.match(imageCapture,/publishedId=imageId[\s\S]*value\.id=imageId/);
assert.match(rawImageCapture,/TLinkImageWork work[\s\S]*zx_captureImage[\s\S]*TLinkNativeImageBody/);
const imageCaptureAction='NSString *imageCaptureActionUnderTest(UInt8 *eventData,NSError **error){'+objectBody.slice(0,parserEnd)+rawImageCapture+'return nil;\n}\n';
const frameCapture=section('// BEGIN numeric frame capture.','// END numeric frame capture.');
const rawCapture=section('NSString* handleFrameCaptureTaskFromRawData(', '// BEGIN numeric frame release.');
assert.match(frameCapture,/TLinkImageWork work\(gImageCompute\)/);
assert.doesNotMatch(frameCapture,/stringWithFormat|componentsSeparatedByString/);
assert.match(frameCapture,/publishedId=frameId[\s\S]*value\.id=frameId/);
assert.match(rawCapture,/TLinkNativeFrameCaptureBody\(value\)/);
const captureParser=section('static NSArray<NSString *> *zx_splitEventData(UInt8 *eventData)\n{','static bool zx_stringIsPointCoord(');
const fixtures = {
  ...admissionFixtures,
  'ImageCaptureUnderTest.inc':imageCapture,
  'ImageCaptureActionUnderTest.inc':imageCaptureAction,
  'ImageOpenUnderTest.inc':imageOpen,
  'ImageOpenActionUnderTest.inc':imageOpenAction,
  'ImageOpenResolverUnderTest.inc':section('static NSString *zx_resolveImagePath(', 'static cv::Mat zx_cvMatGrayFromCGImage('),
  'ImageOpenOwnerUnderTest.inc':await readFile(join(root,'test/fixtures/image-owner-legacy-v1.inc'),'utf8'),
  'FrameCaptureUnderTest.inc': frameCapture+rawCapture,
  'FrameCaptureOwnerUnderTest.inc': section('static void zx_applyFrameOwner(', '// END frame owner assignment.'),
  'FrameCaptureParserUnderTest.inc': captureParser,
  'NumericImageReleaseUnderTest.inc': numericImageRelease,
  'ImageReleasePortableUnderTest.inc': portableImageRelease,
  'ImageReleaseActionUnderTest.inc': imageReleaseAction,
  'ImageNumericReleaseUnderTest.inc': numericRelease,
  'ImageReleaseCoreUnderTest.inc': portableRelease,
  'ImagePayloadUnderTest.inc': section('// BEGIN immutable image payload types', '// END immutable image payload types.'),
  'FrameVisionUnderTest.inc': section('// BEGIN frame Vision provider.', '// END frame Vision provider.')
    .replaceAll('CGDataProviderCreateWithData(', 'FixtureFrameProvider(').replaceAll('CGImageCreate(', 'FixtureFrameImage('),
  'ImageGlobalsUnderTest.inc': section('// BEGIN image store globals', '// END image store globals.'),
  'ImageCoreUnderTest.inc': section('// BEGIN image store core', '// END image store core.'),
  'ImageDispatchUnderTest.inc': section('// BEGIN image store dispatch adapter.', '// END image store dispatch adapter.'),
  'ImageDecoderUnderTest.inc': decoder,
  'ImageErrorUnderTest.inc': frameErrorHelper,
  'ImageOwnerUnderTest.inc': section('static bool zx_ownerMatchFields(', 'static void zx_cleanupFramesLocked(uint64_t nowMs);\nstatic NSArray'),
  'ImageOwnerPartsUnderTest.inc': section('static std::string zx_stringFromPart(', 'static void zx_applyFrameOwner('),
  'ImageReleaseUnderTest.inc': section('NSString* handleFrameReleaseTaskFromRawData(', '// BEGIN numeric frame image match.'),
  'ImageQueueUnderTest.inc': 'static dispatch_queue_t zx_imageQueue() {' + bodyAfter(source.indexOf('static dispatch_queue_t zx_imageQueue(')) + '}\n',
};
assert.doesNotMatch(fixtures['ImageReleaseUnderTest.inc'],/matchImageInFrame|TLinkNativeFrameImageRequest/,'release fixture must not import the adjacent matcher');
// macOS compiles this include; catch its helper dependency on every host too.
const runtimeFixture=(await readFile(join(root,'test/image-storage-runtime-test.mm'),'utf8')).replaceAll('\r\n','\n');
const publishImageAt=runtimeFixture.indexOf('static uint32_t publishImage(');
const openFixtureAt=runtimeFixture.indexOf('#include "image-open-runtime-fixture.inc"');
assert.ok(publishImageAt>=0&&openFixtureAt>publishImageAt,'Image open fixture must follow the publishImage helper definition');
const captureFixtureAt=runtimeFixture.indexOf('#include "image-capture-runtime-fixture.inc"');
assert.ok(captureFixtureAt>openFixtureAt,'Image capture fixture needs the published-image helper and image owner formatter first');
const tempRoot = resolve(tmpdir()), temp = await mkdtemp(join(tempRoot, 'tlink-image-storage-'));
function run(command, args) {
  const result = spawnSync(command, args, { cwd: root, encoding: 'utf8', timeout: 120000 });
  if (result.stdout) process.stdout.write(result.stdout); if (result.stderr) process.stderr.write(result.stderr);
  if (result.error) throw result.error;
  assert.equal(result.status, 0, `${command} failed (signal=${result.signal})`);
}
try {
  for (const [name, content] of Object.entries(fixtures)) await writeFile(join(temp, name), content);
  await writeFile(join(temp,'StoreOpsAdaptersBefore.inc'),beforeStoreOps);
  await writeFile(join(temp,'StoreOpsAdaptersUnderTest.inc'),currentStoreOpsPortable);
  const windows = process.platform === 'win32', compiler = process.env.CXX || (windows ? 'cl' : 'clang++');
  const msvc = /^(cl|cl\.exe)$/i.test(basename(compiler));
  const storeBinary=join(temp,windows?'image-store-ops.exe':'image-store-ops'),storeFile=join(root,'test/image-store-ops-safety-test.cpp');
  run(compiler,msvc?['/nologo','/std:c++14','/W4','/WX','/EHsc',`/I${temp}`,storeFile,`/Fe${storeBinary}`,`/Fo${join(temp,'store-ops.obj')}`]
    :['-std=c++11','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-fno-omit-frame-pointer','-I',temp,storeFile,'-o',storeBinary]);run(storeBinary,[]);
  const binary = join(temp, windows ? 'image-storage.exe' : 'image-storage');
  const file = join(root, 'test/image-storage-safety-test.cpp');
  run(compiler, msvc ? ['/nologo', '/std:c++14', '/W4', '/WX', '/EHsc', `/I${temp}`, file, `/Fe${binary}`, `/Fo${join(temp, 'core.obj')}`]
    : ['-std=c++14', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined', '-fno-omit-frame-pointer', '-pthread', '-I', temp, file, '-o', binary]);
  run(binary, []);
  if (process.platform === 'darwin') {
    const bridge=(await readFile(join(root,'pccontrol/jsruntime/TLinkInProcessNativeBridge.mm'),'utf8')).replaceAll('\r\n','\n');
    await writeFile(join(temp,'DescribeOwnerFieldsUnderTest.inc'),bridge.slice(bridge.indexOf('static NSString *TLinkautoJSOwnerField('),bridge.indexOf('static NSString *TLinkautoJSOwnerSuffix(')));
    const runtime = join(temp, 'image-storage-runtime');
    run(compiler, ['-std=c++14', '-Wall', '-Wextra', '-Werror', '-Wno-deprecated-declarations', '-fobjc-arc', '-fobjc-arc-exceptions', '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
      '-framework', 'Foundation', '-framework', 'CoreGraphics', '-framework', 'ImageIO', '-I', temp, join(root, 'test/image-storage-runtime-test.mm'), join(root,'pccontrol/TLinkTaskContext.mm'), join(root,'shared/TLinkAXJSONOutput.mm'), '-o', runtime]);
    run(runtime, [temp]);
  } else console.log('macOS actual image store/dispatch/snapshot/expiry integration is included in root CI; not run on this host.');
} finally {
  assert.equal(dirname(temp), tempRoot); assert.ok(basename(temp).startsWith('tlink-image-storage-'));
  await rm(temp, { recursive: true, force: true });
}
