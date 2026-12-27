import assert from 'node:assert/strict';
import {readSource} from '../scripts/lib/js-sdk-v2-contract.mjs';
import {verifyCompiledInventory} from '../scripts/lib/js-sdk-v2-example-inventory.mjs';
import {restoreSDKV2ExamplesImport,sdkV2ExamplesImportSpecs} from '../scripts/lib/js-sdk-v2-examples-import-baseline.mjs';
import {createHash} from 'node:crypto';

await verifyCompiledInventory();
const attributes=await readSource('.gitattributes');
for(const extension of ['js','json','txt'])assert.ok(attributes.includes('Examples-JavaScript-v2/**/*.'+extension+' text eol=lf'));
assert.ok(attributes.includes('Examples-JavaScript-v2/README.md text eol=lf'));
assert.ok(attributes.includes('Examples-JavaScript-v2/**/*.png -text'));

const hash=s=>createHash('sha256').update(s).digest('hex');
for(const [path,spec] of Object.entries(sdkV2ExamplesImportSpecs.files)){
    const source=await readSource(path),prior=restoreSDKV2ExamplesImport(source,path);
    assert.equal(hash(prior),spec.beforeHash);
    assert.equal(restoreSDKV2ExamplesImport(prior,path),prior);
    assert.throws(()=>restoreSDKV2ExamplesImport(source+'\n// unrelated\n',path),/complete S5[bd]/);
}
const [root,troll,wrapper,policy,posix,project,makefile,stage]=await Promise.all([
    'TLinkauto/TLinkauto/ScriptManagement/AdderPopOverViewController.m','stream-app/app/ScriptsViewController.mm',
    'shared/jsruntime/TLinkJSExamplesImport.mm','shared/jsruntime/TLinkJSExamplesImportPolicy.h',
    'shared/jsruntime/TLinkJSExamplesImportPOSIX.h','TLinkauto/TLinkauto.xcodeproj/project.pbxproj',
    'stream-app/app/Makefile','scripts/stage-js-sdk-v2-examples.mjs'
].map(readSource));
function body(source,start,end) {const a=source.indexOf(start),b=source.indexOf(end,a+start.length);assert.ok(a>=0&&b>a,start);return source.slice(a,b);}
for(const [source,start,end] of [[root,'- (void)confirmSDKExamplesImport:(id)sender {','- (IBAction)createScriptButtonClick:'],
    [troll,'- (void)confirmSDKExamplesImport\n{','- (void)showAddMenu']]){
    const importUI=body(source,start,end);
    assert.match(importUI,/isSDKExamplesRoot/);
    assert.match(importUI,/actionWithTitle:@"Cancel"/);
    assert.match(importUI,/actionWithTitle:@"Import"[\s\S]*submitSDKExamplesImport/);
    assert.match(importUI,/cachedFeatureAllowed:@"script"/);
    assert.match(importUI,/TLinkJSExamplesImportSubmit\(/);
    assert.match(importUI,/@"outcome_uncertain"/);
    assert.match(importUI,/__weak/);
    assert.doesNotMatch(importUI,/requestTask:|ensureScriptsPathWritableWithError:|runScript:|playScript:|writeToFile:|copyItemAtPath:|refreshLicenseUISnapshotAsync/);
    assert.equal((source.match(/TLinkJSExamplesImportSubmit\(/g)||[]).length,1,'No other import trigger');
    assert.match(source,/TLinkJSExamplesImportMessage\(result\)/);
}
assert.match(root,/if \(\[self isSDKExamplesRoot\]\) \{[\s\S]*Import SDK v2 Examples/);
assert.match(troll,/if \(\[self isSDKExamplesRoot\]\) \{[\s\S]*Import SDK v2 Examples/);
const listing=body(troll,'- (void)reloadScriptEntriesWithoutRepair\n{','- (void)refreshEmptyState');
assert.doesNotMatch(listing,/ensureScriptsPathWritableWithError|requestTask|createDirectoryAtPath|writeToFile/);
assert.match(troll,/reloadScriptEntriesWithoutRepair\];/);
assert.match(wrapper,/geteuid\(\)!=501/);
assert.match(wrapper,/com\.tlinkauto\.tlinkauto/);assert.match(wrapper,/com\.tlinkauto\.streamcontrol/);
assert.match(wrapper,/TLINK_ROOTLESS_RUNTIME[\s\S]*TLINK_ROOTHIDE_RUNTIME[\s\S]*return false/);
assert.match(wrapper,/\/usr\/share\/tlinkauto\/Examples-JavaScript-v2/);
assert.match(wrapper,/\/private\/var\/mobile\/Library\/TLinkauto\/scripts/);
assert.match(wrapper,/CC_SHA256\(/);
assert.match(wrapper,/compare_exchange_strong/);assert.match(wrapper,/dispatch_get_global_queue/);assert.match(wrapper,/dispatch_get_main_queue/);
assert.doesNotMatch(wrapper,/TLinkSocketClient|executeScript|runScript|openURL|TaskLine|repair/);
assert.match(policy,/DestinationName\[\]="SDK v2 Examples"/);
assert.match(posix,/O_NOFOLLOW/);assert.match(posix,/O_EXCL/);
assert.match(posix,/renameatx_np\([^;]*RENAME_EXCL/);
assert.match(posix,/verifySource/);assert.match(posix,/verifyTree/);
assert.match(posix,/OutcomeUncertain/);
assert.doesNotMatch(posix,/rename\(.*finalName|remove_all|std::filesystem::remove/);
assert.equal((project.match(/A50000000000000000000001 \/\* TLinkJSExamplesImport\.mm in Sources \*\//g)||[]).length,2);
assert.match(project,/path = \.\.\/shared\/jsruntime\/TLinkJSExamplesImport\.mm/);
assert.match(makefile,/StreamControl_FILES \+= .*shared\/jsruntime\/TLinkJSExamplesImport\.mm/);
assert.match(stage,/await verifyCompiledInventory\(\)/);
console.log('SDK v2 example import source/build/explicit UI and historical inverse gates PASS (no native filesystem/device execution claimed).');
