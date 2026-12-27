if (typeof device === 'undefined' || !device.runtime || device.runtime.apiVersion !== 2) {
    throw new Error('PTIOS JavaScript SDK v2 is required');
}
require('./lib/workflow').run();
var evidence = device.runtime.info();
if (!evidence.ok || evidence.value.engine !== 'JavaScriptCore' || evidence.value.apiVersion !== 2 ||
    (evidence.value.runtime !== 'rootfull' && evidence.value.runtime !== 'trollstore') ||
    (evidence.value.execution !== 'native' && evidence.value.execution !== 'helper') ||
    (evidence.value.execution === 'helper' && evidence.value.runtime !== 'rootfull') ||
    typeof evidence.value.runId !== 'string' || !/^[A-Za-z0-9._-]{1,128}$/.test(evidence.value.runId)) {
    throw new Error('SDK v2 run identity unavailable');
}
console.log('[SDK_V2_TEST_PASS] Runtime api=2 runtime=' + evidence.value.runtime +
    ' execution=' + evidence.value.execution + ' run=' + evidence.value.runId);
