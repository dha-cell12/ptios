import assert from 'node:assert/strict';
import {restoreImageRegionAdapter,checkImageRegionFixture} from './lib/image-region-consolidation-baseline.mjs';
import {restoreColorPixelsAdapter,checkColorPixelsFixture} from './lib/color-pixels-consolidation-baseline.mjs';
import {readFile,writeFile,mkdtemp,rm} from 'node:fs/promises';
import {dirname,basename,join,resolve} from 'node:path';
import {tmpdir} from 'node:os';
import {fileURLToPath} from 'node:url';
import {spawnSync} from 'node:child_process';
const root=resolve(dirname(fileURLToPath(import.meta.url)),'..');
const source=(await readFile(join(root,'pccontrol/Image.xm'),'utf8')).replaceAll('\r\n','\n');
const trollSource=(await readFile(join(root,'stream-app/streamd/POCSocketServer.mm'),'utf8')).replaceAll('\r\n','\n');
const preceding=restoreImageRegionAdapter(trollSource);
assert.notEqual(preceding,trollSource,'complete image-region adapter restoration');
assert.equal(restoreImageRegionAdapter(preceding),preceding);
assert.throws(()=>restoreImageRegionAdapter(trollSource+'\n// unrelated edit\n'),/complete (shared (image region|color pixels)|TrollStore frame lifecycle)/);
const beforePixels=restoreColorPixelsAdapter(trollSource);
assert.notEqual(beforePixels,trollSource,'complete shared color predicate server restoration');
assert.equal(restoreColorPixelsAdapter(beforePixels),beforePixels);
checkImageRegionFixture((await readFile(join(root,'test/fixtures/native-image-region-before-consolidation.inc'),'utf8')).replaceAll('\r\n','\n'));
const scanFixture=(await readFile(join(root,'test/fixtures/color-pixels-before-consolidation.inc'),'utf8')).replaceAll('\r\n','\n');
checkColorPixelsFixture(scanFixture);
const scanFunctions=[['TLinkColorPolicy.h','TLinkColorRangeScan'],['TLinkColorPolicy.h','TLinkColorMultiScan'],
 ['TLinkNativeFrameSearch.h','TLinkFrameSearchScan'],['TLinkNativeFrameMulti.h','TLinkFrameMultiScan'],
 ['TLinkNativeColorPoints.h','TLinkNativeColorPointsCompare'],['TLinkNativeFrameColors.h','TLinkFrameColorsEvaluate']];
let scanAdapters='namespace CurrentColorScan {\n';
for(const [file,name] of scanFunctions){
 const text=(await readFile(join(root,'shared',file),'utf8')).replaceAll('\r\n','\n');
 const start=text.indexOf(`inline `,text.lastIndexOf('\ninline ',text.indexOf(name+'(')));
 assert.ok(start>=0&&text.indexOf(name+'(',start)>start,name);
 const brace=text.indexOf('{',text.indexOf(name+'(',start));let end=brace+1,depth=1;
 while(depth&&end<text.length){if(text[end]==='{')++depth;else if(text[end]==='}')--depth;++end;}
 assert.equal(depth,0,'complete scan function '+name);
 const body=text.slice(start,end);assert.equal(body.split('TLinkColorRequest &request').length,2,'one request seam '+name);
 assert.match(body,/TLinkColor(?:Range|Multi|Points)Pixels</,'adapter delegates pixel traversal '+name);
 scanAdapters+='template<class Request>\n'+body.replace('TLinkColorRequest &request','Request &request')+'\n';
}
scanAdapters+='}\n';
function section(start,end){const a=source.indexOf(start),b=source.indexOf(end,a+start.length);assert.ok(a>=0&&b>a);return source.slice(a,b);}
const sad=section('static long long zx_sad_match_region','static BOOL zx_findTemplateSAD');
const scale=section('static BOOL zx_findTemplateSAD','// BEGIN numeric frame capture.');
assert.doesNotMatch(scale,/captureStoredFrame|zx_captureFrame|TLinkNativeFrameCaptureRequest/,'matcher fixture must exclude the adjacent capture adapter');
assert.ok(scale.indexOf('TLinkModernImageMakePlan(')<scale.indexOf('cv::resize('));
assert.ok(scale.indexOf('request->reserve(')<scale.indexOf('cv::resize('));
assert.match(sad,/TLinkGraySAD\(img,templ/);
assert.match(sad,/request->consume\(w\)/);
const color=section('// BEGIN numeric frame color pick.','NSString* handleFrameBatchTaskFromRawData');
assert.match(color,/TLinkColorRequest request/);assert.match(color,/zx_frameColorInputs/);
assert.match(color,/TLinkFrameMultiScan/);
assert.match(await readFile(join(root,'shared/TLinkNativeFrameMulti.h'),'utf8'),/TLinkColorAnchors/);assert.match(color,/request.consume/);
assert.doesNotMatch(color,/-minDx|\[data\[12\] intValue\] \+ 1;[\s\S]*?if \(step <= 0\)/);
const tempRoot=resolve(tmpdir()),temp=await mkdtemp(join(tempRoot,'tlink-modern-image-'));
function run(command,args){const r=spawnSync(command,args,{cwd:root,encoding:'utf8',timeout:120000});if(r.stdout)process.stdout.write(r.stdout);if(r.stderr)process.stderr.write(r.stderr);if(r.error)throw r.error;assert.equal(r.status,0,`${command} failed (signal=${r.signal})`);}
try{
 const cropStart=trollSource.indexOf('static CGRect TLinkClampRectToImage('),cropEnd=trollSource.indexOf('\n}',cropStart)+2;
 assert.ok(cropStart>=0&&cropEnd>cropStart);
 await writeFile(join(temp,'ImageRegionAdapterUnderTest.inc'),trollSource.slice(cropStart,cropEnd));
 await writeFile(join(temp,'ColorScanAdaptersUnderTest.inc'),scanAdapters);
 const predicateStart=trollSource.indexOf('static BOOL TLinkColorMatches('),predicateEnd=trollSource.indexOf('\n}',predicateStart)+2;
 assert.ok(predicateStart>=0&&predicateEnd>predicateStart,'complete current TrollStore predicate');
 await writeFile(join(temp,'TrollColorPredicateUnderTest.inc'),trollSource.slice(predicateStart,predicateEnd));
 await writeFile(join(temp,'ModernSadUnderTest.inc'),sad);
 await writeFile(join(temp,'ModernScaleUnderTest.inc'),scale);
 await writeFile(join(temp,'FrameColorUnderTest.inc'),color);
 await writeFile(join(temp,'ModernPayload.inc'),section('// BEGIN immutable image payload types','// END immutable image payload types.'));
 await writeFile(join(temp,'ModernFindFrame.inc'),section('// BEGIN numeric frame image match.','// BEGIN numeric frame color pick.'));
 await writeFile(join(temp,'ModernBatch.inc'),section('NSString* handleFrameBatchTaskFromRawData','bool zx_copyFrameGrayRegionForOCR'));
 // Extract the production handler through its own closing brace, not through EOF.
 // The trailing G1 and D1 adapters have different dependencies and separate fixtures.
 const fresh=section('NSString* handleFindImageTaskFromRawData(', '\n}\n')+'\n}\n';
 assert.match(fresh,/zx_findTemplateSAD\([\s\S]*return \[NSString stringWithFormat:[^\n]+score\];\n\}\n$/,'complete fresh image matcher and response');
 assert.doesNotMatch(fresh,/^\s*#(?:include|import)\b/m,'fresh matcher fixture must not include adjacent adapters');
 await writeFile(join(temp,'ModernFindFresh.inc'),fresh);
 await writeFile(join(temp,'SDKImageBGRAUnderTest.inc'),section('static bool zx_renderBGRAFromCGImage(CGImageRef img, std::vector<uint8_t> &out, int *outW, int *outH, int *outBpr)\n{','static bool zx_parsePointTableVector('));
 await writeFile(join(temp,'FrameColorHelpers.inc'),
  section('static NSError *zx_frameError(','static std::string zx_stringFromPart(')+
  section('static NSArray<NSString *> *zx_splitEventData(UInt8 *eventData)\n{','static bool zx_renderBGRAFromCGImage(CGImageRef img, std::vector<uint8_t> &out, int *outW, int *outH, int *outBpr)\n{')+
  section('static bool zx_parsePointTableVector(NSString *tableStr, std::vector<ZXPointColor> &points, NSError **error)\n{','// Decode the same bounded byte sequence'));
 const windows=process.platform==='win32',compiler=process.env.CXX||(windows?'cl':'clang++'),msvc=/^(cl|cl\.exe)$/i.test(basename(compiler));
 const binary=join(temp,windows?'modern-image.exe':'modern-image');
 const files=['test/modern-image-safety-test.cpp','test/native-image-region-test.cpp','test/color-pixels-safety-test.cpp'].map(file=>join(root,file));
 run(compiler,msvc?['/nologo','/std:c++14','/W4','/WX','/EHsc',`/I${temp}`,...files,`/Fe${binary}`,`/Fo${temp}\\`]
 :['-std=c++14','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-fno-omit-frame-pointer','-pthread','-I',temp,...files,'-o',binary]);run(binary,[]);
 if(process.platform==='darwin'){
  const runtime=join(temp,'frame-color-runtime');
  run(compiler,['-std=c++14','-Wall','-Wextra','-Werror','-fobjc-arc','-g','-fsanitize=address,undefined','-fno-omit-frame-pointer',
   '-framework','Foundation','-framework','CoreGraphics','-framework','ImageIO','-I',temp,join(root,'test/frame-color-runtime-test.mm'),'-o',runtime]);run(runtime,[]);
 }else console.log('macOS actual frame-color wire/handler/stride/offset fixture wired to CI; not run on Windows.');
}finally{assert.equal(dirname(temp),tempRoot);assert.ok(basename(temp).startsWith('tlink-modern-image-'));await rm(temp,{recursive:true,force:true});}
