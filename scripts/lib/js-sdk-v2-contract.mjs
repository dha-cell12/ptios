import {readFile, readdir} from 'node:fs/promises';
import {resolve, dirname} from 'node:path';
import {fileURLToPath} from 'node:url';

export const root = resolve(dirname(fileURLToPath(import.meta.url)), '../..');
export const readSource = async path => (await readFile(resolve(root, path), 'utf8')).replaceAll('\r\n', '\n');
const requireInvariant = (condition, message) => { if (!condition) throw new Error(message); };

export function parseRegistry(source) {
  const operations = [];
  const row = /^TLINK_JS_OP\((\d+),\s*(\w+),\s*"([^"]+)",\s*"([^"]+)",\s*"([^"]+)",\s*"([^"]+)",\s*"([^"]+)",\s*(\d+),\s*"([^"]+)",\s*"([^"]+)"\)$/;
  for (const [index, line] of source.replaceAll('\r\n', '\n').split('\n').entries()) {
    if (!line.trim() || line.trim().startsWith('//')) continue;
    const match = row.exec(line);
    requireInvariant(match, `Malformed registry row at line ${index + 1}`);
    const [, id, symbol, name, capability, profile, permission, owner, deadlineMs, args, value] = match;
    operations.push({id: Number(id), symbol, name, capability, profile, permission, owner,
      deadlineMs: Number(deadlineMs), arguments: args, value});
  }
  validateRegistry(operations);
  return operations;
}

export function validateRegistry(operations) {
  requireInvariant(operations.length > 0, 'Empty operation registry');
  for (const field of ['id', 'symbol', 'name']) {
    requireInvariant(new Set(operations.map(op => op[field])).size === operations.length, `Duplicate operation ${field}`);
  }
  const permissions = new Set(['none', 'automation', 'read-only', 'capture', 'bundle-read', 'bundle-write',
    'bundle-storage', 'cleanup', 'app-launch', 'accessibility', 'feedback', 'clipboard']);
  for (const op of operations) {
    requireInvariant(Number.isSafeInteger(op.id) && op.id > 0 && op.id <= 65535, `Invalid operation ID: ${op.id}`);
    requireInvariant(/^[a-z][a-zA-Z0-9]*(?:\.[a-z][a-zA-Z0-9]*)*$/.test(op.name), `Invalid name: ${op.name}`);
    requireInvariant(/^[a-z][a-zA-Z0-9]*(?:\.[a-z][a-zA-Z0-9]*)*$/.test(op.capability), `Invalid capability: ${op.name}`);
    requireInvariant(['core', 'rich', 'extension'].includes(op.profile), `Invalid profile: ${op.name}`);
    requireInvariant(permissions.has(op.permission), `Invalid permission: ${op.name}`);
    requireInvariant(['run', 'handle'].includes(op.owner), `Invalid owner: ${op.name}`);
    requireInvariant(Number.isSafeInteger(op.deadlineMs) && op.deadlineMs > 0 && op.deadlineMs <= 300000,
      `Invalid deadline: ${op.name}`);
    requireInvariant(op.arguments && op.value, `Missing schema: ${op.name}`);
    requireInvariant(!/(^|\.)(task|taskResult|runTask|releaseAllFrames|releaseOwnedFrames|shell)$/.test(op.name),
      `Generic or global legacy operation in registry: ${op.name}`);
    if (op.name.endsWith('.close')) {
      requireInvariant(op.owner === 'handle' && op.permission === 'cleanup', `Close must remain owner scoped: ${op.name}`);
    }
  }
  return operations;
}

export const bindingSources = {
  rootfull: 'pccontrol/jsruntime/TLinkautoDeviceBridge.h',
  trollstore: 'stream-app/streamd/POCSocketServer.mm',
  helper: 'tlinkauto-jsd/TLinkJSHelperServer.mm',
};

export function extractBindings(runtime, source) {
  let names;
  if (runtime === 'rootfull') {
    const section = between(source, '@protocol TLinkautoDeviceJSExport <JSExport>', '\n@end');
    // JSExportAs renames a selector. Do not count that selector a second time.
    const aliases = [...section.matchAll(/JSExportAs\((\w+),[\s\S]*?\n\);/g)];
    let unaliased = section;
    for (const alias of aliases) unaliased = unaliased.replace(alias[0], '');
    names = [...aliases.map(m => m[1]), ...[...unaliased.matchAll(/^- \([^\n]+?\)(\w+)/gm)].map(m => m[1])];
  } else {
    const section = runtime === 'helper'
      ? between(source, '- (void)runSessionId:', '\n- (NSDictionary *)runScriptDirectAtPath:')
      : between(source, 'static void TLinkConfigureScriptContext(', '\nstatic ', 20);
    names = [...section.matchAll(/device\[@"(\w+)"\]\s*=/g)].map(m => m[1]);
  }
  requireInvariant(names.length > 0, `No ${runtime} bindings found`);
  requireInvariant(new Set(names).size === names.length, `Duplicate ${runtime} bindings`);
  return names.sort();
}

export function between(source, begin, end, offset = begin.length) {
  const start = source.indexOf(begin);
  const stop = start < 0 ? -1 : source.indexOf(end, start + offset);
  requireInvariant(start >= 0 && stop > start, `Missing source boundary: ${begin}`);
  return source.slice(start, stop);
}

export async function checkerInventory() {
  return (await readdir(resolve(root, 'scripts'))).filter(name => /^check-.*\.mjs$/.test(name)).sort();
}

export async function collectJavaScriptConsumers() {
  const files = [];
  async function walk(path) {
    for (const entry of await readdir(resolve(root, path), {withFileTypes: true})) {
      if (entry.isSymbolicLink()) continue;
      const child = `${path}/${entry.name}`;
      if (entry.isDirectory()) await walk(child);
      else if (entry.isFile() && entry.name.endsWith('.js')) files.push(child);
    }
  }
  for (const path of ['test/fixtures/legacy-js-v1/rootfull',
    'test/fixtures/legacy-js-v1/trollstore', 'test/fixtures/legacy-js-v1/testhost']) await walk(path);
  const calls = new Map();
  for (const file of files.sort()) {
    const source = await readSource(file);
    for (const [index, line] of source.split('\n').entries()) {
      for (const match of line.matchAll(/\bdevice\.(\w+)\s*\(/g)) {
        if (!calls.has(match[1])) calls.set(match[1], []);
        calls.get(match[1]).push({path: file, line: index + 1});
      }
    }
  }
  return {files, calls};
}

export function validateMapping(baseline, operations, bindings) {
  requireInvariant(baseline.contractVersion === 2 && baseline.deviceVerified === false, 'Invalid audit version/evidence');
  const known = new Set(operations.map(op => op.name));
  const union = [...new Set(Object.values(bindings).flat())].sort();
  requireInvariant(Array.isArray(baseline.methods), 'Missing method mapping');
  requireInvariant(JSON.stringify(baseline.methods.map(m => m.name).sort()) === JSON.stringify(union),
    'Every native name must have exactly one migration disposition');
  for (const method of baseline.methods) {
    const runtimes = Object.entries(bindings).filter(([, names]) => names.includes(method.name)).map(([name]) => name).sort();
    requireInvariant(JSON.stringify(method.runtimes) === JSON.stringify(runtimes), `Runtime mapping drift: ${method.name}`);
    requireInvariant(['canonical', 'composition', 'extension-deferred', 'retire-candidate'].includes(method.disposition),
      `Missing disposition: ${method.name}`);
    requireInvariant(typeof method.reason === 'string' && method.reason.length >= 20, `Missing rationale: ${method.name}`);
    requireInvariant(Array.isArray(method.destinations), `Missing destinations: ${method.name}`);
    for (const destination of method.destinations) requireInvariant(known.has(destination), `Unknown destination: ${destination}`);
    if (['canonical', 'composition'].includes(method.disposition)) requireInvariant(method.destinations.length > 0,
      `Canonical/composition destination missing: ${method.name}`);
    requireInvariant(method.retirementAuthorized === false, `Caller audit required before deleting: ${method.name}`);
    requireInvariant(Array.isArray(method.bindingEvidence) && method.bindingEvidence.length === runtimes.length,
      `Missing binding evidence: ${method.name}`);
    requireInvariant(JSON.stringify(method.bindingEvidence.map(row => row.runtime).sort()) === JSON.stringify(runtimes),
      `Duplicate or missing runtime evidence: ${method.name}`);
    for (const evidence of method.bindingEvidence) {
      requireInvariant(bindingSources[evidence.runtime] === evidence.path && Number.isInteger(evidence.line) && evidence.line > 0,
        `Invalid binding evidence: ${method.name}`);
    }
  }
  requireInvariant(baseline.retainedInterfaces.length >= 8 && baseline.retainedInterfaces.every(row =>
    row.name && row.reason && row.paths.length && row.checkers.length), 'Missing independent consumer retain list');
  requireInvariant(baseline.internalJavaScriptConsumers.some(row => row.symbol === 'TLinkRecordingReplaySource' &&
    row.retirementAuthorized === false), 'Recorder is an independent native-owned consumer');
  requireInvariant(Array.isArray(baseline.protectedBoundaries) && baseline.protectedBoundaries.length >= 8 &&
    baseline.protectedBoundaries.every(row => row.name && row.path && /^[a-f0-9]{64}$/.test(row.sha256)),
    'Missing protected external/native contract evidence');
  requireInvariant(Array.isArray(baseline.contractOperations) && baseline.contractOperations.length >= 61,
    'Missing frozen S0 operation descriptors');
  requireInvariant(new Set(baseline.contractOperations.map(op => op.id)).size === baseline.contractOperations.length,
    'Duplicate frozen operation ID');
  for (const frozen of baseline.contractOperations) {
    const current = operations.find(op => op.id === frozen.id);
    // The two reserved S0 feedback modal descriptors were queued placeholders.
    // P5b explicitly changes only their result kind and bounded interactive
    // deadline. Keep the original frozen rows and every other field immutable.
    const modal=({101:['FeedbackAlert','feedback.alert','alert'],102:['FeedbackDialog','feedback.dialog','dialog']})[frozen.id];
    let expected=frozen;
    if(modal){
      const [symbol,name,args]=modal;
      requireInvariant(frozen.symbol===symbol&&frozen.name===name&&frozen.capability===name&&
        frozen.profile==='rich'&&frozen.permission==='feedback'&&frozen.owner==='run'&&
        frozen.deadlineMs===5000&&frozen.arguments===args&&frozen.value==='queued',
        `Frozen P5b modal baseline changed: ${frozen.name}`);
      expected={...frozen,deadlineMs:30000,value:'user_response'};
    }
    requireInvariant(current && Object.keys(current).length === Object.keys(expected).length &&
      Object.entries(expected).every(([key, value]) => current[key] === value),
      `Frozen operation changed: ${frozen.name}`);
  }
  // Explicit P5d, P3b and managed listing/positional read additions; the original S0 descriptors remain frozen.
  const extensions=[
    {id:88,symbol:'StorageStat',name:'storage.stat',capability:'storage.stat',profile:'core',permission:'bundle-read',owner:'run',deadlineMs:5000,arguments:'storage-path',value:'storage-stat'},
    {id:89,symbol:'FileStat',name:'file.stat',capability:'file.stat',profile:'core',permission:'bundle-read',owner:'handle',deadlineMs:5000,arguments:'none',value:'storage-stat'},
    {id:25,symbol:'ScreenCoordinateBasis',name:'screen.coordinateBasis',capability:'screen.coordinateBasis',profile:'rich',permission:'read-only',owner:'run',deadlineMs:2000,arguments:'none',value:'coordinate-basis'},
    {id:41,symbol:'FrameGeometry',name:'frame.geometry',capability:'frame.geometry',profile:'rich',permission:'capture',owner:'handle',deadlineMs:2000,arguments:'none',value:'frame-geometry'},
    {id:94,symbol:'StorageSha256',name:'storage.sha256',capability:'storage.sha256',profile:'core',permission:'bundle-read',owner:'run',deadlineMs:5000,arguments:'storage-path',value:'storage-digest'},
    {id:95,symbol:'StorageList',name:'storage.list',capability:'storage.list',profile:'core',permission:'bundle-read',owner:'run',deadlineMs:5000,arguments:'storage-directory-options',value:'storage-list'},
    {id:96,symbol:'FileReadAtBase64',name:'file.readAtBase64',capability:'file.readAtBase64',profile:'core',permission:'bundle-read',owner:'handle',deadlineMs:5000,arguments:'offset-count',value:'file-read-at-base64'}
  ];
  requireInvariant(operations.length===baseline.contractOperations.length+extensions.length,'Unreviewed operation registry expansion');
  for(const extension of extensions){
    const current=operations.find(op=>op.id===extension.id);
    requireInvariant(current&&Object.keys(current).length===Object.keys(extension).length&&
      Object.entries(extension).every(([key,value])=>current[key]===value),(extension.id===88||extension.id===89?'P5d metadata operation changed: ':extension.id===95||extension.id===96?'Managed storage operation extension changed: ':'P3b operation extension changed: ')+extension.name);
  }
  return baseline;
}
