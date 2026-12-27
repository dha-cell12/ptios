import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {readSource} from '../scripts/lib/js-sdk-v2-contract.mjs';
import {verifyCompiledInventory} from '../scripts/lib/js-sdk-v2-example-inventory.mjs';
await verifyCompiledInventory();
const main=await readSource('tlinkauto-jsd/main.mm');
const start=main.indexOf('        if (argc >= 2 && strcmp(argv[1], "--client-run-sdk-v2-regression") == 0) {'),
  end=main.indexOf('        TLinkJSHelperServer *server = [[TLinkJSHelperServer alloc] init];',start);
assert.ok(start>=0&&end>start);
const branch=main.slice(start,end);
assert.match(branch,/Native::runSuite\(repeat\)/);assert.match(branch,/unsupported_bootstrap_import/);
assert.match(branch,/repeatCount\(argv\[\+\+i\],repeat\)/);
assert.doesNotMatch(branch,/--examples-root|startReceiptContract|TLinkJSDClientRunScript|runScriptDirectAtPath/);
const old=(main.slice(0,start)+main.slice(end)).replace('#include "TLinkJSHelperV2QualificationNative.h"\n','');
assert.equal(createHash('sha256').update(old).digest('hex'),'ca1faee349905ab72ff6d3a49bb246da4bc5514ea44b069ae711b289f7d61e32','Exact legacy CLI and socket code retained');
const native=await readSource('tlinkauto-jsd/TLinkJSHelperV2QualificationNative.h');
const policy=await readSource('shared/jsruntime/TLinkJSHelperV2Qualification.h');
assert.match(policy,/"Runtime","StorageRead","StorageHandle","SystemInfo","Wait"/);
assert.doesNotMatch(policy,/StorageCreate|Touch|OCR|FrameCapture/);
assert.match(native,/ScriptsRoot\[\]="\/private\/var\/mobile\/Library\/TLinkauto\/scripts"/);
assert.match(native,/files->open\(ScriptsRoot,caseName\(i\)\)/);
assert.match(native,/I::DestinationName/);assert.match(native,/I::rows\(count\)/);assert.match(native,/P::readExact/);
assert.match(native,/O_NOFOLLOW/);assert.match(native,/P::stamp/);assert.match(native,/safeLogs\(false\)/);
assert.match(native,/TLinkHelperRPCReplyError/);assert.match(native,/TLinkHelperSenderDeadline/);
assert.match(native,/writeFrame\(/);assert.match(native,/readFrame\(/);assert.match(native,/boundary.newline\|\|boundary.trailing/);
assert.match(native,/sessionSnapshotContract/);assert.match(native,/activeSessionId/);
assert.match(native,/licenseRevocationCount/);assert.match(native,/revocationBaseline/);
assert.match(native,/consoleLogPath/);assert.doesNotMatch(native,/consoleLatestLogPath|@"startReceiptContract"|CmdNativeRPC|runScriptDirectAtPath/);
assert.match(native,/runLogVerified/);assert.match(native,/summaryMatches\(identity,summary\)/);assert.match(native,/not_device_qualification/);
assert.equal((native.match(/send\(kTLinkJSHelperCmdStart,/g)||[]).length,1);
for(const name of ['Runtime','StorageRead','StorageHandle','SystemInfo','Wait']){
  const base='Examples-JavaScript-v2/'+name+'.tl/',m=JSON.parse(await readSource(base+'manifest.json')),js=await readSource(base+'main.js');
  assert.equal(m.apiVersion,2);assert.equal(m.profile,'core');assert.equal(m.execution,'auto');
  assert.ok(m.requiredCapabilities.includes('runtime.info'));assert.ok(m.requiredCapabilities.every(n=>
    ['runtime.info','module.require','sleep','storage.readText','storage.readJSON','storage.exists','storage.open','file.close','system.info','wait.until'].includes(n)));
  assert.equal((js.match(/\[SDK_V2_TEST_PASS\]/g)||[]).length,1);
  assert.ok(js.includes('[SDK_V2_TEST_PASS] '+name+' api=2 runtime='));
  assert.match(js,/evidence.value.execution/);assert.match(js,/evidence.value.runId/);
}
const verify=await readSource('scripts/check-js-sdk-runtime.mjs');assert.match(verify,/helper-qualification-core-test.cpp/);
assert.match(verify,/helper-qualification-runtime-test.mm/);
console.log('SDK v2 helper qualification source/manifest/inventory/lane separation and exact legacy CLI baseline PASS.');
