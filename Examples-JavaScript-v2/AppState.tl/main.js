if (typeof device === 'undefined' || !device.runtime || device.runtime.apiVersion !== 2) {
    throw new Error('PTIOS JavaScript API v2 is required');
}
var config = require('./bundle.json');
var result = device.app.state(config.bundleId);
if (!result.ok) throw new Error(result.code + ': ' + result.error);
if (result.value.running === true) {
    console.log('Observed registered app process', result.value.bundleId, result.value.pid);
} else {
    console.log('App state unknown; no stopped or foreground conclusion is available.');
}
module.exports = result.value;
