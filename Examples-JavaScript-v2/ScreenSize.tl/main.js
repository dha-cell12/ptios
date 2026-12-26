if (typeof device === 'undefined' || !device.runtime || device.runtime.apiVersion !== 2) {
    throw new Error('PTIOS JavaScript API v2 is required');
}
var result = device.screen.size();
if (!result.ok) throw new Error(result.code + ': ' + result.error);
console.log('Native display pixels', result.value.width, result.value.height);
console.log('Capture mapping and orientation are unverified', result.value);
module.exports = result.value;
