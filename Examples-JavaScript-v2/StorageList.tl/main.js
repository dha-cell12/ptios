var first = device.storage.list({path:'',limit:1});
var full = device.storage.list({path:'',limit:128});
if (!first.ok || !full.ok) throw new Error(!first.ok ? first.code : full.code);
var a=first.value, b=full.value;
if (!a || !b || a.schema !== 'storage_list_v2' || b.schema !== 'storage_list_v2' ||
    a.totalCount !== 2 || a.truncated !== true || a.entries.length !== 1 ||
    a.entries[0].name !== 'alpha.txt' || a.entries[0].kind !== 'file' || a.entries[0].sizeBytes !== '2' ||
    b.totalCount !== 2 || b.truncated !== false || b.entries.length !== 2 ||
    b.entries[0].name !== 'alpha.txt' || b.entries[0].kind !== 'file' || b.entries[0].sizeBytes !== '2' ||
    b.entries[1].name !== 'beta.txt' || b.entries[1].kind !== 'file' || b.entries[1].sizeBytes !== '2' ||
    a.atomic !== false || b.atomic !== false || a.deviceQualified !== false || b.deviceQualified !== false)
    throw new Error('Managed directory fixture mismatch');
console.log('Bounded, sorted managed directory fixtures matched; no recursion or file content read.');
module.exports = {rootLimited:a,rootFull:b};
