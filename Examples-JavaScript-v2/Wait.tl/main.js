if (typeof device === 'undefined' || !device.runtime || device.runtime.apiVersion !== 2) {
    throw new Error('PTIOS JavaScript API v2 is required');
}
var probes = 0;
var result = device.wait.until(function () {
    probes += 1;
    return probes === 3;
}, {timeoutMs: 1000, intervalMs: 1});
if (!result.ok) throw new Error(result.code + ': ' + result.error);
console.log('Predicate matched', result.value);
module.exports = result.value;
