if (typeof device === 'undefined' || !device.runtime || device.runtime.apiVersion !== 2) {
    throw new Error('PTIOS JavaScript API v2 is required');
}
var config = require('./bundle.json');
var result = device.app.info(config.bundleId);
if (!result.ok) throw new Error(result.code + ': ' + result.error);
console.log('Registered app metadata', result.value);
// Unknown fields are null. This query does not establish running/foreground state.
module.exports = result.value;
