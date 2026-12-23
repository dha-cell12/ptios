import assert from 'node:assert/strict';
import {readFile,writeFile,mkdtemp,rm} from 'node:fs/promises';
import {dirname,basename,join,resolve} from 'node:path';
import {tmpdir} from 'node:os';
import {fileURLToPath} from 'node:url';
import {spawnSync} from 'node:child_process';
import {createHash} from 'node:crypto';
import {restoreVisionOCRWire,visionOCRWireSpecs} from './lib/vision-ocr-wire-baseline.mjs';
const root=resolve(dirname(fileURLToPath(import.meta.url)),'..');
const read=async path=>(await readFile(join(root,path),'utf8')).replaceAll('\r\n','\n');
const sources={};
for(const [kind,spec] of Object.entries(visionOCRWireSpecs)){
    const source=await read(spec.file);sources[kind]=source;
    restoreVisionOCRWire(source,kind);
    assert.throws(()=>restoreVisionOCRWire(source+'\n// unrelated edit\n',kind));
}
const between=(source,a,b)=>{const start=source.indexOf(a),end=source.indexOf(b,start+a.length);assert.ok(start>=0&&end>start,a);return source.slice(start,end);};
const sender=between(sources.server,'static NSData *TLinkRunUIServiceVisionOCRPNG(','static char sTLinkOCRWorkerOutputPath');
assert.equal((sender.match(/TLinkVisionOCRWireEncode\(/g)||[]).length,2);
assert.match(sender,/rgbaPayloadSize/);
const receiver=between(sources.service,'static NSString *TLinkVisionPerformRequest(','static NSString *TLinkVisionHandleLine(');
assert.match(receiver,/TLinkVisionOCRWireDecode[\s\S]*wireError[\s\S]*@available[\s\S]*decoded.metadataOffset/);
assert.match(sources.service,/TLinkVisionOCRWirePlanIngress\(request\)[\s\S]*validLength\(declaredLength\)[\s\S]*TLinkVisionReadExact/);
const frozen=await read('test/fixtures/vision-wire-before-consolidation.inc');
assert.equal(createHash('sha256').update(frozen).digest('hex'),'6947f2dbfbd59e35b64b2f7266ca74ad962866143d0e3a01ffdfc1703549edaa');
const codec=await read('shared/TLinkVisionOCRWire.h');
for(const version of [3,4]){
    const pattern=new RegExp('@"'+version+';;[^"\\n]+"','g');
    assert.deepEqual(codec.match(pattern),frozen.match(pattern),'unchanged Foundation wire format '+version);
}
for(const message of ['uiservice_ocr_bad_request protocol=2_or_3_or_4_required','uiservice_ocr_path_rejected','uiservice_ocr_png_missing_or_too_large path=%@','uiservice_ocr_inline_length_mismatch declared=%llu actual=%lu']){
    assert.ok(codec.includes(message)&&frozen.includes(message),'preserved error '+message);
}
console.log('Vision OCR wire source passed: exact predecessor restoration, one shared sender/receiver codec, original availability/profile order and pre-read admission.');
const tempRoot=resolve(tmpdir()),temp=await mkdtemp(join(tempRoot,'tlink-vision-wire-'));
function run(command,args){const r=spawnSync(command,args,{cwd:root,encoding:'utf8',timeout:120000});if(r.stdout)process.stdout.write(r.stdout);if(r.stderr)process.stderr.write(r.stderr);if(r.error)throw r.error;assert.equal(r.status,0,`${command} failed signal=${r.signal}`);}
try{
    const windows=process.platform==='win32',compiler=process.env.CXX||(windows?'cl':'clang++'),msvc=/^(cl|cl\.exe)$/i.test(basename(compiler));
    const binary=join(temp,windows?'wire.exe':'wire'),file=join(root,'test/vision-ocr-wire-safety-test.cpp');
    run(compiler,msvc?['/nologo','/std:c++14','/W4','/WX','/EHsc',file,`/Fe${binary}`,`/Fo${join(temp,'core.obj')}`]:['-std=c++14','-Wall','-Wextra','-Werror','-fsanitize=address,undefined',file,'-o',binary]);
    run(binary,[]);
    if(process.platform==='darwin'){
        await writeFile(join(temp,'VisionSenderUnderTest.inc'),sender);
        assert.equal(frozen.split('[NSData dataWithContentsOfFile:imagePath]').length,2);
        await writeFile(join(temp,'VisionWireBefore.inc'),frozen.replace('[NSData dataWithContentsOfFile:imagePath]','FixtureReadPath(imagePath)'));
        const runtime=join(temp,'runtime');
        run(compiler,['-std=c++14','-Wall','-Wextra','-Werror','-fobjc-arc','-fsanitize=address,undefined','-framework','Foundation','-framework','CoreGraphics','-I',temp,join(root,'test/vision-ocr-wire-runtime-test.mm'),'-o',runtime]);
        run(runtime,[]);
    }else console.log('Vision OCR wire Foundation sender/receiver parity and ownership tests are wired to macOS CI; real OCR/device qualification remains separate.');
}finally{assert.equal(dirname(temp),tempRoot);assert.ok(basename(temp).startsWith('tlink-vision-wire-'));await rm(temp,{recursive:true,force:true});}
