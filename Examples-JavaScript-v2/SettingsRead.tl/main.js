if (typeof device === 'undefined' || !device.runtime || device.runtime.apiVersion !== 2) throw new Error('PTIOS JavaScript API v2 is required');
var result = device.settings.read();
if (!result.ok) throw new Error(result.code + ': ' + result.error);
// Samples may be unavailable or inconsistent; this bundle changes no setting.
console.log('Read-only partial settings', result.value);
module.exports = result.value;
