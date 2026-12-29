function check(result) {
    if (!result.ok) throw new Error(result.code);
    var v = result.value;
    if (!v || v.schema !== 'storage_stat_v2' || v.kind !== 'file' ||
        v.sizeBytes !== '11' || v.atomic !== false || v.deviceQualified !== false)
        throw new Error('Storage metadata fixture mismatch');
    return v;
}
var byPath = check(device.storage.stat('fixture.txt'));
var opened = device.storage.open('fixture.txt','r');
if (!opened.ok) throw new Error(opened.code);
var file = opened.value, byHandle, closed;
try {
    byHandle = check(file.stat());
} finally {
    closed = file.close();
}
if (!closed.ok || closed.value.closed !== true || closed.value.alreadyClosed !== false)
    throw new Error('File close failed');
console.log('Managed storage metadata fixture matched; no content read or write.');
module.exports = {byPath:byPath, byHandle:byHandle};
