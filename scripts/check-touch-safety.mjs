import assert from "node:assert/strict";
import { mkdtemp, readFile, writeFile, rm } from "node:fs/promises";
import { tmpdir } from "node:os";
import { basename, dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { spawnSync } from "node:child_process";
import {restoreNativeTouchFrames, nativeTouchFrameSpecs} from './lib/native-touch-frames-baseline.mjs';
import {restoreNativeZoom,checkNativeZoomFixtures} from './lib/native-zoom-baseline.mjs';

const root = resolve(dirname(fileURLToPath(import.meta.url)), "..");
const read = async (path) => (await readFile(join(root, path), "utf8")).replaceAll("\r\n", "\n");
const [touch, task, ipc, bridge, trollTouch, trollServer] = await Promise.all([
  read("pccontrol/Touch.xm"), read("pccontrol/Task.xm"),
  read("pccontrol/IPCMessagePort.xm"), read("pccontrol/jsruntime/TLinkInProcessNativeBridge.mm"),
  read("stream-app/streamd/TouchInjector.mm"), read("stream-app/streamd/POCSocketServer.mm"),
]);
checkNativeZoomFixtures();
for(const [kind,source] of Object.entries({task,server:trollServer})){
  const before=restoreNativeZoom(source,kind);
  assert.notEqual(before,source,'complete shared zoom preceding source: '+kind);
  assert.equal(restoreNativeZoom(before,kind),before);
  assert.throws(()=>restoreNativeZoom(source+'\n// unrelated edit\n',kind),/complete (shared (zoom|image region|color pixels)|TrollStore frame lifecycle)/);
}
for(const [kind,source] of Object.entries({task,server:trollServer,injector:trollTouch,
  header:await read('stream-app/streamd/TouchInjector.h')})){
  const before=restoreNativeTouchFrames(source,kind);
  assert.notEqual(before,source,'numeric touch change must have a complete preceding source: '+kind);
  assert.equal(restoreNativeTouchFrames(before,kind),before,'idempotent preceding source: '+kind);
  assert.throws(()=>restoreNativeTouchFrames(source+'\n// unrelated edit\n',kind),/complete (numeric touch|shared zoom|shared image region|shared color pixels|TrollStore frame lifecycle)/);
  assert.ok(nativeTouchFrameSpecs[kind].parts.length>0);
}
// Compile the production injection functions themselves, not a second implementation.
const start = touch.indexOf("static IOHIDEventRef generateChildEventTouchDown(");
const end = touch.indexOf("\n/**\nPost the parent event", start);
assert.ok(start >= 0 && end > start, "Cannot find production touch injection functions");
const injection = touch.slice(start, end);
const trollChildrenStart = trollTouch.indexOf("static IOHIDEventRef POCChildDown(");
const trollChildrenEnd = trollTouch.indexOf("\n// ---------------------------------------------------------------------------\n// Dispatch", trollChildrenStart);
const trollPerformStart = trollTouch.indexOf("bool POCPerformTouchFrame(");
const trollPerformEnd = trollTouch.indexOf("\n// ---------------------------------------------------------------------------\n// Public API", trollPerformStart);
assert.ok(trollChildrenStart >= 0 && trollChildrenEnd > trollChildrenStart && trollPerformStart >= 0 && trollPerformEnd > trollPerformStart);
const trollInjection = trollTouch.slice(trollChildrenStart, trollChildrenEnd) + trollTouch.slice(trollPerformStart, trollPerformEnd);
assert.match(trollServer, /touch_ack_bad_payload/);
assert.match(trollServer, /POCPerformTouchFromRawData[\s\S]*lengthOfBytesUsingEncoding:NSUTF8StringEncoding/);
assert.match(injection, /bool performTouchFrame\(const TLinkTouchPoint \*points, int touchCount\)/);
assert.match(injection, /TLinkValidateTouchFrame\(points, touchCount\)/);
assert.match(trollInjection, /bool POCPerformTouchFrame\(const TLinkTouchPoint \*points, int touchCount\)/);
assert.match(trollInjection, /TLinkValidateTouchFrame\(points, touchCount\)/);
assert.match(trollInjection, /TLinkParseTouchPayload[\s\S]*POCPerformTouchFrame\(points, touchCount\)/);
assert.match(injection, /bool performTouchFromRawData\(const UInt8 \*eventData, size_t eventDataLength\)/);
assert.match(task, /actualLength < 2/);
assert.doesNotMatch(task, /processTaskWithContext\(buff, SIZE_MAX/);
assert.match(task, /performTouchFromRawData\(eventData, eventDataLength\)/);
assert.match(task, /performTouchFromRawData\(eventData \+ touchOffset, eventDataLength - touchOffset\)/);
assert.doesNotMatch(task, /strstr\(\(char \*\)eventData, ";;"\)/);
assert.match(ipc, /processTaskWithContext[\s\S]*lengthOfBytesUsingEncoding:NSUTF8StringEncoding/);
assert.match(bridge, /processTaskWithContext[\s\S]*\[payloadData length\] - 1/);

const tempRoot = resolve(tmpdir());
const temp = await mkdtemp(join(tempRoot, "tlink-touch-safety-"));
try {
  const helpersStart = task.indexOf("static int zx_clampTouchCoord(");
  const helpersEnd = task.indexOf("static NSArray<NSString *> *zx_splitTaskParts", helpersStart);
  assert.ok(helpersStart >= 0 && helpersEnd > helpersStart);
  await writeFile(join(temp, "TaskTouchHelpersUnderTest.inc"), task.slice(helpersStart, helpersEnd));
  const trollHelpersStart=trollServer.indexOf('static void TLinkPerformSingleTouch(');
  const trollHelpersEnd=trollServer.indexOf('static BOOL TLinkHandleNativeTap(',trollHelpersStart);
  assert.ok(trollHelpersStart>=0&&trollHelpersEnd>trollHelpersStart);
  const trollHelpers=trollServer.slice(trollHelpersStart,trollHelpersEnd);
  assert.doesNotMatch(trollHelpers,/stringWithFormat|appendFormat|UTF8String|POCPerformTouchFromRawData/);
  assert.match(trollHelpers,/POCPerformTouchFrame/);
  await writeFile(join(temp,'TrollTouchHelpersUnderTest.inc'),trollHelpers.replaceAll('@"native-touch"','"native-touch"').replaceAll('@"native-zoom"','"native-zoom"'));
  const section=(source,start,end)=>{
    const a=source.indexOf(start),b=source.indexOf(end,a+start.length);
    assert.ok(a>=0&&b>a,start);return source.slice(a,b);
  };
  const geometry=[section(task,'static void zx_zoomPoints(', 'static void zx_zoomBegin('),
    section(trollServer,'static void TLinkZoomPoints(', 'static BOOL TLinkHandleNativeZoom(')];
  for (const [runtime, code, troll] of [["rootfull", injection, false], ["TrollStore", trollInjection, true]]) {
    await writeFile(join(temp,'ZoomPointsUnderTest.inc'),geometry[troll?1:0]);
    await writeFile(join(temp, "TouchInjectionUnderTest.inc"), code);
    console.log(`Testing ${runtime} production touch injection`);
    const windows = process.platform === "win32";
    const compiler = process.env.CXX || (windows ? "cl" : "clang++");
    const msvc = /^(cl|cl\.exe)$/i.test(basename(compiler));
    const binary = join(temp, windows ? "touch-safety-test.exe" : "touch-safety-test");
    const source = join(root, "test/touch-safety-test.cpp");
    const defines = troll ? [msvc ? "/DTLINK_TEST_TROLLSTORE=1" : "-DTLINK_TEST_TROLLSTORE=1"] : [];
    const args = msvc
      ? [...defines, "/nologo", "/std:c++14", "/W4", "/WX", "/EHsc", `/I${temp}`, source, `/Fe${binary}`, `/Fo${join(temp, "test.obj")}`]
      : [...defines, "-std=c++14", "-Wall", "-Wextra", "-Werror", "-pthread", "-fsanitize=address,undefined", "-fno-omit-frame-pointer", "-I", temp, source, "-o", binary];
    for (const [command, argv] of [[compiler, args], [binary, []]]) {
      const result = spawnSync(command, argv, { cwd: root, encoding: "utf8" });
      if (result.stdout) process.stdout.write(result.stdout);
      if (result.stderr) process.stderr.write(result.stderr);
      if (result.error) throw result.error;
      assert.equal(result.status, 0, `${command} failed (signal=${result.signal})`);
    }
    const sdkSource=join(root,'test/js-sdk-v2-touch-injector-test.cpp');
    const sdkBinary=join(temp,windows?'sdk-touch-injector.exe':'sdk-touch-injector');
    const sdkArgs=args.map(arg=>arg===source?sdkSource:arg===binary?sdkBinary:arg===`/Fe${binary}`?`/Fe${sdkBinary}`:arg);
    for(const [command,argv] of [[compiler,sdkArgs],[sdkBinary,[]]]){
      const result=spawnSync(command,argv,{cwd:root,encoding:'utf8',timeout:120000});
      if(result.stdout)process.stdout.write(result.stdout);if(result.stderr)process.stderr.write(result.stderr);
      if(result.error)throw result.error;assert.equal(result.status,0,`${command} SDK injector fixture failed (${result.signal})`);
    }
  }
  if(process.platform==='darwin'){
    const parsers=section(task,'static bool zx_parseGesturePoint(', 'static bool zx_zoomError(')+
      section(trollServer,'static BOOL TLinkParseGesturePoint(', 'static BOOL TLinkZoomError(');
    assert.equal((parsers.match(/TLinkNativeTouchInput::/g)||[]).length,6);
    await writeFile(join(temp,'NativeTouchInputUnderTest.inc'),parsers);
    const binary=join(temp,'native-touch-input-runtime');
    for(const [command,args] of [['clang++',['-std=c++14','-fobjc-arc','-Wall','-Wextra','-Werror',
      '-fsanitize=address,undefined','-fno-omit-frame-pointer','-I',temp,
      join(root,'test/native-touch-input-runtime-test.mm'),'-framework','Foundation','-framework','CoreGraphics','-o',binary]],
      [binary,[]]]){
      const result=spawnSync(command,args,{cwd:root,encoding:'utf8',timeout:120000});
      if(result.stdout)process.stdout.write(result.stdout);
      if(result.stderr)process.stderr.write(result.stderr);
      if(result.error)throw result.error;
      assert.equal(result.status,0,`${command} failed (signal=${result.signal})`);
    }
  }
} finally {
  // Only delete the exact directory created above, contained in the OS temporary root.
  assert.equal(dirname(temp), tempRoot);
  assert.ok(basename(temp).startsWith("tlink-touch-safety-"));
  await rm(temp, { recursive: true, force: true });
}
