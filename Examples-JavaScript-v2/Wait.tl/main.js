if (typeof device === 'undefined' || !device.runtime || device.runtime.apiVersion !== 2) {
    throw new Error('PTIOS JavaScript API v2 is required');
}
var probes = 0;
var result = device.wait.until(function () {
    probes += 1;
    return probes === 3;
}, {timeoutMs: 1000, intervalMs: 1});
if (!result.ok) throw new Error(result.code + ': ' + result.error);
if (!result.value || result.value.schema !== 'wait_v2' || result.value.kind !== 'until' ||
    result.value.matched !== true || result.value.attempts !== 3 || probes !== 3 || result.value.timeoutMs !== 1000 ||
    typeof result.value.elapsedMs !== 'number' || !isFinite(result.value.elapsedMs) || Math.floor(result.value.elapsedMs) !== result.value.elapsedMs || result.value.elapsedMs < 0 || result.value.elapsedMs >= 1000)
    throw new Error('Wait predicate contract mismatch');
console.log('Predicate matched', result.value);
module.exports = result.value;
var evidence = device.runtime.info();
if (!evidence.ok || evidence.value.engine !== 'JavaScriptCore' || evidence.value.apiVersion !== 2 ||
    (evidence.value.runtime !== 'rootfull' && evidence.value.runtime !== 'trollstore') ||
    (evidence.value.execution !== 'native' && evidence.value.execution !== 'helper') ||
    (evidence.value.execution === 'helper' && evidence.value.runtime !== 'rootfull') ||
    typeof evidence.value.runId !== 'string' || !/^[A-Za-z0-9._-]{1,128}$/.test(evidence.value.runId)) {
    throw new Error('SDK v2 run identity unavailable');
}
console.log('[SDK_V2_TEST_PASS] Wait api=2 runtime=' + evidence.value.runtime +
    ' execution=' + evidence.value.execution + ' run=' + evidence.value.runId);
