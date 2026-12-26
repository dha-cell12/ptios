if (typeof device === 'undefined' || !device.runtime || device.runtime.apiVersion !== 2) throw new Error('PTIOS JavaScript API v2 is required');
var result = device.system.status();
if (!result.ok) throw new Error(result.code + ': ' + result.error);
// Byte counts stay decimal strings; unobserved services and fields remain unknown.
console.log('Partial system observation', result.value);
module.exports = result.value;
