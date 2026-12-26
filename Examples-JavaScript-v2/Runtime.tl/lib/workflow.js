var fixture = require('./unicode.json');
exports.run = function () {
    var runtime = device.runtime.info().value;
    console.info('SDK v2', runtime.runtime, runtime.execution, fixture.message);
    var unavailable = device.runtime.require(['screen.capture']);
    console.log('Optional capture:', unavailable.ok ? 'available' : unavailable.code);
    var sleep = device.sleep(20);
    if (!sleep.ok) throw new Error(sleep.code);
    console.log('Requested milliseconds:', sleep.value.requestedMs);
};
