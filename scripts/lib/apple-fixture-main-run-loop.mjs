import assert from 'node:assert/strict';
import {readFile,readdir} from 'node:fs/promises';
import {join} from 'node:path';

const detached=/\b(?:dispatch_main|pthread_exit)\s*\(/;
export function assertAttachedFixtureSource(source,path){
 assert.doesNotMatch(source,detached,`${path}: keep the actual main thread alive when testing Apple main-queue behavior`);
}

// Inspect active fixture sources, not preserved pre-change oracle snapshots.
export async function assertNoDetachedAppleFixtures(root){
 const directory=join(root,'test');
 const entries=await readdir(directory,{withFileTypes:true});
 let checked=0;
 for(const entry of entries){
  if(!entry.isFile()||! /\.(?:mm|m|h|inc|cpp)$/i.test(entry.name))continue;
  const source=await readFile(join(directory,entry.name),'utf8');
  assertAttachedFixtureSource(source,`test/${entry.name}`);++checked;
 }
 assert.ok(checked>0,'No active Apple fixture source inspected');
 return checked;
}

export async function assertMainRunLoopFixture(root,path,mode){
 const source=(await readFile(join(root,path),'utf8')).replaceAll('\r\n','\n');
 assertAttachedFixtureSource(source,path);
 assert.doesNotMatch(source,/\b(?:std::)?exit\s*\(\s*0\s*\)/,`${path}: use completed run-loop lifecycle before reporting success`);
 assert.match(source,/#include "apple-fixture-main-run-loop.h"/);
 if(mode==='worker'){
  assert.match(source,/TLinkAppleFixtureMainLoop::runWorker\(/);
 }else{
  assert.equal(mode,'async');assert.match(source,/TLinkAppleFixtureMainLoop::Completion completion/);
  assert.match(source,/completion\.wait\(/);assert.match(source,/fixtureCompletion->signal\(\)/);
 }
 const driver=(await readFile(join(root,'test/apple-fixture-main-run-loop.h'),'utf8')).replaceAll('\r\n','\n');
 assertAttachedFixtureSource(driver,'test/apple-fixture-main-run-loop.h');
 assert.match(driver,/assert\(\[NSThread isMainThread\]&&loop_==CFRunLoopGetCurrent\(\)/);
 assert.match(driver,/CFRunLoopRunInMode\(kCFRunLoopDefaultMode,/);
 assert.match(driver,/assert\(finished_\.load\(std::memory_order_acquire\)/);
 assert.match(driver,/completion\.wait\(seconds\);\s*worker\.join\(\)/);
 return source;
}
