if (typeof device === 'undefined' || !device.runtime || device.runtime.apiVersion !== 2) {
    throw new Error('PTIOS JavaScript API v2 is required');
}
var opened = device.storage.open('data.txt', 'r');
if (!opened.ok) throw new Error(opened.code);
var file = opened.value, first, reset, bytes, closed;
try {
    first = file.readLine();
    if (!first.ok || first.value.text !== 'one') throw new Error('File line fixture mismatch');
    reset = file.seek('set', 0);
    if (!reset.ok || reset.value.offset !== '0') throw new Error('File seek fixture mismatch');
    bytes = file.readBase64(3);
    if (!bytes.ok || bytes.value.base64 !== 'b25l') throw new Error('File byte fixture mismatch');
} finally {
    closed = file.close();
}
if (!closed.ok || closed.value.closed !== true || closed.value.alreadyClosed !== false) throw new Error('File close failed');
module.exports = {first: first.value.text, base64: bytes.value.base64};
var evidence = device.runtime.info();
if (!evidence.ok || evidence.value.engine !== 'JavaScriptCore' || evidence.value.apiVersion !== 2 ||
    (evidence.value.runtime !== 'rootfull' && evidence.value.runtime !== 'trollstore') ||
    (evidence.value.execution !== 'native' && evidence.value.execution !== 'helper') ||
    (evidence.value.execution === 'helper' && evidence.value.runtime !== 'rootfull') ||
    typeof evidence.value.runId !== 'string' || !/^[A-Za-z0-9._-]{1,128}$/.test(evidence.value.runId)) {
    throw new Error('SDK v2 run identity unavailable');
}
console.log('[SDK_V2_TEST_PASS] StorageHandle api=2 runtime=' + evidence.value.runtime +
    ' execution=' + evidence.value.execution + ' run=' + evidence.value.runId);
