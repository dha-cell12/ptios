if (typeof device === 'undefined' || !device.runtime || device.runtime.apiVersion !== 2) {
    throw new Error('PTIOS JavaScript API v2 is required');
}
var result = device.system.info();
if (!result.ok) throw new Error(result.code + ': ' + result.error);
function integer(n, min, max) { return typeof n === 'number' && isFinite(n) && Math.floor(n) === n && n >= min && n <= max; }
var v = result.value, max = 9007199254740991;
if (!v || v.schema !== 'system_info_v2' || v.source !== 'NSProcessInfo' || v.atomic !== false ||
    !integer(v.startedMonoMs, 0, max) || !integer(v.completedMonoMs, v.startedMonoMs, max) ||
    !v.osVersion || !integer(v.osVersion.major, 1, 65535) || !integer(v.osVersion.minor, 0, 65535) || !integer(v.osVersion.patch, 0, 65535) ||
    !v.cpu || !integer(v.cpu.logicalCount, 1, 1048576) || !integer(v.cpu.activeCount, 1, v.cpu.logicalCount) ||
    typeof v.physicalMemoryBytes !== 'string' || !/^[1-9][0-9]{0,19}$/.test(v.physicalMemoryBytes) ||
    (v.physicalMemoryBytes.length === 20 && v.physicalMemoryBytes > '18446744073709551615'))
    throw new Error('System info contract mismatch');
// Keep physicalMemoryBytes as a decimal string; Number may lose precision.
console.log('System info', result.value);
module.exports = result.value;
var evidence = device.runtime.info();
if (!evidence.ok || evidence.value.engine !== 'JavaScriptCore' || evidence.value.apiVersion !== 2 ||
    (evidence.value.runtime !== 'rootfull' && evidence.value.runtime !== 'trollstore') ||
    (evidence.value.execution !== 'native' && evidence.value.execution !== 'helper') ||
    (evidence.value.execution === 'helper' && evidence.value.runtime !== 'rootfull') ||
    typeof evidence.value.runId !== 'string' || !/^[A-Za-z0-9._-]{1,128}$/.test(evidence.value.runId)) {
    throw new Error('SDK v2 run identity unavailable');
}
console.log('[SDK_V2_TEST_PASS] SystemInfo api=2 runtime=' + evidence.value.runtime +
    ' execution=' + evidence.value.execution + ' run=' + evidence.value.runId);
