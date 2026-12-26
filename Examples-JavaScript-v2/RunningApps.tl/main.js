if (typeof device === 'undefined' || !device.runtime || device.runtime.apiVersion !== 2) {
    throw new Error('PTIOS JavaScript API v2 is required');
}
var result = device.app.running({limit: 16});
if (!result.ok) throw new Error(result.code + ': ' + result.error);
console.log('Running app observations', result.value.items);
console.log('Partial observation; an empty list does not prove that an app is absent.');
module.exports = result.value;
