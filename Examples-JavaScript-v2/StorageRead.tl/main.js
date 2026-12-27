if (typeof device === 'undefined' || !device.runtime || device.runtime.apiVersion !== 2) {
    throw new Error('PTIOS JavaScript API v2 is required');
}
var exists = device.storage.exists('message.txt');
var message = device.storage.readText('message.txt');
var config = device.storage.readJSON('config.json');
if (!exists.ok || exists.value !== true || !message.ok || message.value !== 'Tiếng Việt 👩🏽‍💻\n' ||
    !config.ok || !config.value || config.value.source !== 'bundle/storage' || config.value.writesEnabled !== false ||
    Object.keys(config.value).length !== 2) throw new Error('Storage read fixture mismatch');
console.log('Scoped storage', JSON.stringify(message.value), config.value);
module.exports = {message: message.value, config: config.value};
var evidence = device.runtime.info();
if (!evidence.ok || evidence.value.engine !== 'JavaScriptCore' || evidence.value.apiVersion !== 2 ||
    (evidence.value.runtime !== 'rootfull' && evidence.value.runtime !== 'trollstore') ||
    (evidence.value.execution !== 'native' && evidence.value.execution !== 'helper') ||
    (evidence.value.execution === 'helper' && evidence.value.runtime !== 'rootfull') ||
    typeof evidence.value.runId !== 'string' || !/^[A-Za-z0-9._-]{1,128}$/.test(evidence.value.runId)) {
    throw new Error('SDK v2 run identity unavailable');
}
console.log('[SDK_V2_TEST_PASS] StorageRead api=2 runtime=' + evidence.value.runtime +
    ' execution=' + evidence.value.execution + ' run=' + evidence.value.runId);
