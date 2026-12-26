if (typeof device === 'undefined' || !device.runtime || device.runtime.apiVersion !== 2) {
    throw new Error('PTIOS JavaScript API v2 is required');
}
var result = device.system.info();
if (!result.ok) throw new Error(result.code + ': ' + result.error);
// Keep physicalMemoryBytes as a decimal string; Number may lose precision.
console.log('System info', result.value);
module.exports = result.value;
