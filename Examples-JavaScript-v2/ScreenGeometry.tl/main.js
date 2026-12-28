if (typeof device === 'undefined' || !device.runtime || device.runtime.apiVersion !== 2) {
    throw new Error('PTIOS JavaScript API v2 is required');
}
var result = device.screen.geometry();
if (!result.ok) throw new Error(result.code + ': ' + result.error);
console.log('Live UI points', result.value.uiPoints);
console.log('Native display pixels', result.value.nativeDisplayPixels);
console.log('Nominal render pixels', result.value.renderPixels);
console.log('Actual touch driver pixels', result.value.touchPixels);
console.log('Orientation and capture mapping are unverified', result.value.orientation, result.value.uiMapping);
module.exports = result.value;
