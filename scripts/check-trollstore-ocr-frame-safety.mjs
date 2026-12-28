import assert from 'node:assert/strict';
import {readFile,mkdtemp,rm} from 'node:fs/promises';
import {join,resolve,dirname,basename} from 'node:path';
import {tmpdir} from 'node:os';
import {fileURLToPath} from 'node:url';
import {spawnSync} from 'node:child_process';
import {restoreTrollOCRFrame} from './lib/trollstore-ocr-frame-baseline.mjs';
const root=resolve(dirname(fileURLToPath(import.meta.url)),'..');
const read=async p=>(await readFile(join(root,p),'utf8')).replaceAll('\r\n','\n');
const [server,adapter,store,main]=await Promise.all(['stream-app/streamd/POCSocketServer.mm','stream-app/streamd/TLinkFrameOCR.inc','stream-app/streamd/TLinkFrameStore.inc','stream-app/streamd/main.mm'].map(read));
const before=restoreTrollOCRFrame(server);assert.notEqual(before,server);assert.equal(restoreTrollOCRFrame(before),before);
assert.throws(()=>restoreTrollOCRFrame(server+'\n// unrelated\n'));
assert.doesNotMatch(adapter,/TLinkCaptureScreenImage|TLinkScreenPixelSize|UIScreen|imageWithContentsOfFile|dataWithContentsOfFile|base64EncodedStringWithOptions/);
assert.match(adapter,/TLinkFrameForId\(request.frameId\)/);
assert.match(adapter,/frame.ownerGeneration!=sTLinkFrameRequestOwner->generation/);
assert.match(adapter,/TLinkFrameReadScope read\(frame,request.maxAge\)/);
assert.match(adapter,/TLinkOCRRequestBudget budget/);
assert.match(adapter,/TLinkVPNHelperChild::Owner child[\s\S]*child.adopted\(pid\)[\s\S]*child.wait/);
assert.match(adapter,/return stop.stopped\(\)\?stop.error\(\):response/);
assert.match(adapter,/sTLinkVisionMemory.reserve/);
assert.match(store,/task==91\?TLinkScriptRunTask\(task,body\)/);
assert.match(server,/if\(taskType==91\)return TLinkScriptRunOwnedFrameTask\(session,taskType,body\)/);
assert.match(server,/TLinkOCRThreshold\(bytes.data\(\),width,height,thresholdMode\)/);
assert.match(main,/argc == 2[\s\S]*--tesseract-ocr-worker[\s\S]*TLinkRunTesseractOCRWorker\(\)/);
assert.match(main,/--sdk-tesseract-ocr-worker[\s\S]*TLinkRunSDKTesseractOCRWorker\(\)/);
assert.match(adapter,/stop\.sdk\?"--sdk-tesseract-ocr-worker":"--tesseract-ocr-worker"/);
assert.match(adapter,/sdkManaged&&request\.oem!=1/);
assert.match(adapter,/TLinkRunTesseractOCRWorkerMode\(false\)/);
assert.match(adapter,/TLinkRunTesseractOCRWorkerMode\(true\)/);
for(const [wire,code] of [['ocr_model_missing','OCRModelMissing'],['ocr_model_corrupt','OCRModelCorrupt'],['ocr_language_unsupported','OCRLanguageUnsupported'],['ocr_engine_init_failed','OCREngineInitFailed']]){
  assert.ok(adapter.includes(wire+'\\r\\n"])return Code::'+code+';'));
}
const strictResolver=server.slice(server.indexOf('    if (sdkManaged) {'),server.indexOf('    } else {\n        root = TLinkTessdataRoot();'));
assert.match(strictResolver,/TLinkCurrentStreamdExecutablePath\(\)/);
assert.match(strictResolver,/TLinkManagedTessdata::verify\(anchor, language/);
assert.doesNotMatch(strictResolver,/TLinkTessdataRoot|fileExistsAtPath/);
const strictEngine=server.slice(server.indexOf('    if (sdkManaged) {\n        // A validated package directory'),server.indexOf('    } else {\n    NSMutableArray<NSString *> *dataPaths'));
assert.match(strictEngine,/api.Init\(managedDataPath.fileSystemRepresentation, language.UTF8String, tesseract::OEM_LSTM_ONLY\)/);
assert.match(strictEngine,/GetLoadedLanguagesAsVector/);
assert.match(strictEngine,/ocr_engine_init_failed/);
assert.doesNotMatch(strictEngine,/TLinkTesseractOEMAttempts|dataWithContentsOfFile|TLinkTessdataRoot/);
const tempRoot=resolve(tmpdir()),temp=await mkdtemp(join(tempRoot,'tlink-a1-'));
function run(command,args,options={}){
 const r=spawnSync(command,args,{cwd:root,encoding:'utf8',timeout:240000,...options});
 if(r.stdout)process.stdout.write(r.stdout);if(r.stderr)process.stderr.write(r.stderr);
 if(r.error)throw r.error;assert.equal(r.status,0,`${command} failed signal=${r.signal}`);
}
try{
 const windows=process.platform==='win32',compiler=process.env.CXX||(windows?'cl':'clang++'),msvc=/^(cl|cl\.exe)$/i.test(basename(compiler));
 const binary=join(temp,windows?'a1.exe':'a1'),file=join(root,'test/trollstore-ocr-frame-safety-test.cpp');
 run(compiler,msvc?['/nologo','/std:c++14','/W4','/WX','/EHsc',file,`/Fe${binary}`,`/Fo${join(temp,'core.obj')}`]:['-std=c++14','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-fno-omit-frame-pointer','-pthread',file,'-o',binary]);run(binary,[]);
 if(process.platform==='darwin')run(process.execPath,['scripts/check-trollstore-frame-safety.mjs'],{env:{...process.env,TLINK_TEST_FRAME_OCR:'1'}});
 else console.log('A1 Apple production frame/descriptor/process fixture NOT RUN on this host; Q1/Q2/Q3 remain pending.');
}finally{assert.equal(dirname(temp),tempRoot);assert.ok(basename(temp).startsWith('tlink-a1-'));await rm(temp,{recursive:true,force:true,maxRetries:5,retryDelay:100});}
