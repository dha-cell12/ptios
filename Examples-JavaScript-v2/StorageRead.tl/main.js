if (typeof device === 'undefined' || !device.runtime || device.runtime.apiVersion !== 2) {
    throw new Error('PTIOS JavaScript API v2 is required');
}
var exists = device.storage.exists('message.txt');
var message = device.storage.readText('message.txt');
var config = device.storage.readJSON('config.json');
if (!exists.ok || !message.ok || !config.ok) throw new Error('Storage read failed');
console.log('Scoped storage', message.value, config.value);
module.exports = {message: message.value, config: config.value};
