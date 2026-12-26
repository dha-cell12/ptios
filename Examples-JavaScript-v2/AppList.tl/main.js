if (typeof device === 'undefined' || !device.runtime || device.runtime.apiVersion !== 2) {
    throw new Error('PTIOS JavaScript API v2 is required');
}
var result = device.app.list({limit: 16});
if (!result.ok) throw new Error(result.code + ': ' + result.error);
console.log('Observed primary app registrations', result.value.items);
console.log('Partial registry observation; omitted apps cannot be declared absent.');
module.exports = result.value;
