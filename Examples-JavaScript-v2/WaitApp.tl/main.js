if (typeof device === 'undefined' || !device.runtime || device.runtime.apiVersion !== 2) {
    throw new Error('PTIOS JavaScript API v2 is required');
}
// A single observation: unknown does not establish that the app stopped.
var result = device.wait.app('com.apple.Preferences', {timeoutMs: 0});
console.log('Running app observation', result);
module.exports = result;
