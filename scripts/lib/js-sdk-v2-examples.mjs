import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {constants} from 'node:fs';
import {lstat, mkdir, open, readdir, realpath, writeFile} from 'node:fs/promises';
import {join, resolve} from 'node:path';
import {TextDecoder} from 'node:util';
import {root, parseRegistry, readSource} from './js-sdk-v2-contract.mjs';

export const suiteName = 'Examples-JavaScript-v2';
export const canonicalSource = join(root, suiteName);
// Explicit checkout allowlist: a new example or new fixture is a reviewable
// packaging change. Never package editor backups, generated storage or links.
const bundles = {
  AppInfo: ['bundle.json'], AppList: [], AppState: ['bundle.json'], Battery: [],
  FrameCapture: [], FrameColors: [], FrameCrop: [],
  FrameMatch: ['assets/sample.png'], FrameMultiColor: [],
  FrameOCR: ['scenario.json'], FrameSearch: [], FrontmostApp: [],
  ImageOpen: ['assets/sample.png'], RunningApps: [],
  Runtime: ['lib/unicode.json', 'lib/workflow.js'],
  ScreenDescribe: ['scenario.json'], ScreenDescribeContext: ['scenario.json'],
  ScreenGeometry: [], Screenshot: ['scenario.json', 'storage/README.txt'],
  ScreenSize: [], SettingsRead: [], StorageCreate: ['storage/README.txt'],
  StorageHandle: ['storage/data.txt'], StorageRead: ['storage/config.json', 'storage/message.txt'],
  SystemInfo: [], SystemStatus: [], Touch: ['scenario.json'],
  Wait: [], WaitApp: [], WaitColor: ['scenario.json'], WaitForegroundApp: [],
  WaitImage: ['assets/sample.png', 'scenario.json'], WaitText: ['scenario.json']
};
export const bundleNames = Object.freeze(Object.keys(bundles).map(name => name + '.tl').sort());
export const expectedFiles = Object.freeze(['README.md', ...bundleNames.flatMap(name =>
  ['main.js', 'manifest.json', ...bundles[name.slice(0, -3)]].map(file => name + '/' + file))].sort());
const expectedDirs = Object.freeze([...new Set(expectedFiles.flatMap(file => {
  const parts = file.split('/'); return parts.slice(0, -1).map((_, index) => parts.slice(0, index + 1).join('/'));
}))].sort());
const maxFile = 1024 * 1024, maxSuite = 8 * 1024 * 1024;
const sha = bytes => createHash('sha256').update(bytes).digest('hex');
const decode = new TextDecoder('utf-8', {fatal:true, ignoreBOM:true});
const pathFor = (base, relative) => join(base, ...relative.split('/'));
const layout = Object.freeze({
  'root-stage': ['usr', 'share', 'tlinkauto', suiteName],
  rootfull: ['usr', 'share', 'tlinkauto', suiteName],
  rootless: ['var', 'jb', 'usr', 'share', 'tlinkauto', suiteName],
  roothide: ['usr', 'share', 'tlinkauto', suiteName],
  'troll-app': [suiteName],
  trollstore: ['Payload', 'StreamControl.app', suiteName]
});
export const targets = Object.freeze(Object.keys(layout));
export const stageTargets = Object.freeze(['root-stage', 'troll-app']);
const dir = (info, path) => assert.ok(info.isDirectory() && !info.isSymbolicLink(), 'Unsafe directory: ' + path);
const file = (info, path) => assert.ok(info.isFile() && !info.isSymbolicLink() && info.nlink === 1 &&
  info.size > 0 && info.size <= maxFile, 'Unsafe/oversized file: ' + path);
async function rootDirectory(path) {
  const full = resolve(path);
  dir(await lstat(full), full);
  // The supplied build root may be through an OS-level alias (e.g. /var
  // to /private/var on macOS); resolve that explicit trusted build root.
  // The following path-based child checks reject observed links; this is
  // not a descriptor-pinned sandbox against a concurrent hostile writer.
  return realpath(full);
}
async function maybeStat(path) {
  try { return await lstat(path); } catch (error) { if (error.code !== 'ENOENT') throw error; return null; }
}
function identity(a, b) {
  return a.dev === b.dev && a.ino === b.ino && a.size === b.size &&
    a.mtimeMs === b.mtimeMs && a.ctimeMs === b.ctimeMs && a.nlink === b.nlink;
}
async function readBounded(path, first) {
  file(first, path);
  const handle = await open(path, constants.O_RDONLY | (constants.O_NOFOLLOW || 0) | (constants.O_NONBLOCK || 0));
  try {
    const before = await handle.stat();
    file(before, path); assert.ok(identity(first, before), 'File replaced before read: ' + path);
    const bytes = Buffer.alloc(before.size);
    let read = 0;
    while (read < bytes.length) {
      const result = await handle.read(bytes, read, bytes.length-read, read);
      assert.ok(result.bytesRead > 0, 'Short read: ' + path); read += result.bytesRead;
    }
    const after = await handle.stat(), named = await lstat(path);
    file(after, path); file(named, path);
    assert.ok(identity(before, after) && identity(after, named), 'File changed during read: ' + path);
    return bytes;
  } finally { await handle.close(); }
}
async function inventory(directory) {
  dir(await lstat(directory), directory);
  const validFiles = new Set(expectedFiles), validDirs = new Set(expectedDirs);
  const files = new Map(), directories = new Set();
  let bytes = 0;
  async function walk(base, parent) {
    const before = await lstat(base); dir(before, base);
    // Unknown entry is refused before reading any of its contents.
    for (const name of (await readdir(base)).sort()) {
      const relative = parent ? parent + '/' + name : name;
      assert.ok(validDirs.has(relative) || validFiles.has(relative), 'Unexpected suite entry: ' + relative);
      const child = join(base, name), info = await lstat(child);
      if (validDirs.has(relative)) {
        dir(info, child); directories.add(relative); await walk(child, relative);
      } else {
        file(info, child);
        assert.ok(bytes + info.size <= maxSuite, 'Suite byte limit exceeded');
        const data = await readBounded(child, info); bytes += data.length;
        files.set(relative, data);
      }
    }
    const after = await lstat(base);
    dir(after, base); assert.ok(identity(before, after), 'Suite directory changed: ' + base);
  }
  await walk(directory, '');
  assert.deepEqual([...directories].sort(), expectedDirs, 'Missing suite directories');
  assert.deepEqual([...files.keys()].sort(), expectedFiles, 'Missing suite files');
  const entries = expectedFiles.map(path => ({path, bytes:files.get(path).length, sha256:sha(files.get(path))}));
  return {files, evidence:{bundleCount:bundleNames.length,fileCount:entries.length,totalBytes:bytes,
    sha256:sha(Buffer.from(JSON.stringify(entries), 'utf8')), entries}};
}
const ownKeys = (obj, keys) => {
  assert.ok(obj && typeof obj === 'object' && !Array.isArray(obj));
  assert.deepEqual(Object.keys(obj).sort(), keys.slice().sort());
};
function json(bytes) {
  const text = decode.decode(bytes);
  assert.ok(!text.startsWith('\uFEFF'), 'BOM not permitted');
  return JSON.parse(text);
}
export async function sourceInventory(source = canonicalSource) {
  const snapshot = await inventory(await rootDirectory(source));
  const capabilities = new Set(parseRegistry(await readSource('shared/jsruntime/TLinkJSContract.def')).map(op => op.capability));
  capabilities.add('module.require');
  // Independently insist on the current canonical demo format; full manifest
  // validation still belongs to the native runtime, not this package helper.
  for (const name of bundleNames) {
    const m = json(snapshot.files.get(name + '/manifest.json'));
    ownKeys(m, ['name','runtime','apiVersion','entry','coordinateSpace','execution','profile','requiredCapabilities','optionalCapabilities']);
    assert.ok(typeof m.name === 'string' && m.name.length > 0 && m.name.length <= 128);
    assert.equal(m.apiVersion, 2); assert.equal(m.runtime, 'javascriptcore');
    assert.equal(m.coordinateSpace, 'native-pixels'); assert.equal(m.entry, 'main.js');
    assert.ok(['core','rich'].includes(m.profile));
    assert.ok(['native','auto'].includes(m.execution), name + ': unexpected runner');
    assert.ok(Array.isArray(m.requiredCapabilities) && m.requiredCapabilities.length > 0);
    assert.ok(Array.isArray(m.optionalCapabilities));
    const all = [...m.requiredCapabilities, ...m.optionalCapabilities];
    assert.equal(new Set(all).size, all.length, name + ': duplicate capabilities');
    for (const capability of all) assert.ok(capabilities.has(capability), name + ': unknown capability');
    const scenario = snapshot.files.get(name + '/scenario.json');
    if (scenario) assert.equal(json(scenario).enabled, false, name + ': scenario must ship disabled');
  }
  // Check every textual resource is valid UTF-8, binary images are never
  // transformed. Preserve exact checkout bytes (no CRLF rewriting).
  for (const [path, bytes] of snapshot.files) {
    if (!path.endsWith('.png')) decode.decode(bytes);
  }
  return snapshot;
}
async function targetDirectory(base, target, create) {
  assert.ok(Object.hasOwn(layout, target), 'Invalid package target');
  let current = await rootDirectory(base);
  for (const part of layout[target].slice(0, -1)) {
    current = join(current, part);
    const existing = await maybeStat(current);
    if (existing) dir(existing, current);
    else {
      assert.ok(create, 'Missing package directory: ' + current);
      // Only paths in the fixed package layout are created.
      await mkdir(current, {mode:0o755}); dir(await lstat(current), current);
    }
  }
  return join(current, suiteName);
}
const compare = (source, actual) => {
  assert.deepEqual(actual.evidence, source.evidence, 'Packaged suite differs from canonical bytes');
  return actual.evidence;
};
export async function verifySuite(packageRoot, target, source = canonicalSource) {
  const expected = await sourceInventory(source);
  return compare(expected, await inventory(await targetDirectory(packageRoot, target, false)));
}
export async function stageSuite(packageRoot, target, source = canonicalSource) {
  assert.ok(stageTargets.includes(target), 'Staging is allowed only in explicit build roots');
  const expected = await sourceInventory(source);
  const destination = await targetDirectory(packageRoot, target, true);
  const existing = await maybeStat(destination);
  if (existing) {
    // Idempotent only if this is already the exact complete suite. Never
    // overwrite/merge/remove data at this path, even in a staging tree.
    dir(existing, destination);
    return compare(expected, await inventory(destination));
  }
  // Exclusive root creates the suite once. A failed build leaves a clearly
  // incomplete stage and requires a clean stage; no recursive delete.
  await mkdir(destination, {mode:0o755});
  for (const relative of expectedDirs) await mkdir(pathFor(destination, relative), {mode:0o755});
  for (const relative of expectedFiles) {
    const path = pathFor(destination, relative);
    await writeFile(path, expected.files.get(relative), {flag:'wx', mode:0o644});
  }
  return compare(expected, await inventory(destination));
}
