if (typeof device === 'undefined' || !device.runtime || device.runtime.apiVersion !== 2) {
    throw new Error('PTIOS JavaScript API v2 is required');
}
var result = device.system.battery();
if (!result.ok) throw new Error(result.code + ': ' + result.error);
console.log('Battery observation', result.value);
if (result.value.levelPercent === null) {
    console.log('Battery level is unknown; this script does not enable monitoring.');
}
module.exports = result.value;
