var fixture = require('./unicode.json');
exports.run = function () {
    var runtime = device.runtime.info().value;
    if (!runtime || fixture.message !== 'Tiếng Việt 👩🏽‍💻 — cùng một bundle') throw new Error('Runtime module fixture mismatch');
    console.info('SDK v2', runtime.runtime, runtime.execution, fixture.message);
    var unavailable = device.runtime.require(['screen.capture']);
    if (runtime.execution === 'helper' && (unavailable.ok !== false || unavailable.code !== 'unsupported'))
        throw new Error('Standalone helper must not acquire screen capture');
    console.log('Optional capture:', unavailable.ok ? 'available' : unavailable.code);
    var sleep = device.sleep(20);
    if (!sleep.ok || sleep.value.requestedMs !== 20 || typeof sleep.value.elapsedMs !== 'number' ||
        !isFinite(sleep.value.elapsedMs) || sleep.value.elapsedMs < 20) throw new Error('Runtime sleep mismatch');
    console.log('Requested milliseconds:', sleep.value.requestedMs);
};
