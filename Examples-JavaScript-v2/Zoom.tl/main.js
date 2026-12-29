var scenario = require('./scenario.json');
var available = device.runtime.require(['touch.zoom']);
if (!available.ok) {
    console.log('Native atomic zoom unavailable:', available.code);
    module.exports = available;
} else if (scenario.enabled !== true) {
    console.log('Preview only. Enable only on an authorized controlled pinch surface.');
    module.exports = {preview:true, physicalCompletionVerified:false};
} else {
    var result = device.touch.zoom(scenario.zoom);
    if (result.ok) {
        var v = result.value;
        if (!v || v.completedCommands !== 1 || v.effect !== 'injected' ||
            v.cleanupComplete !== true || v.physicalCompletionVerified !== false)
            throw new Error('Unexpected atomic pair zoom acknowledgement');
    }
    console.log('Native zoom result:', result.code, '(independent gesture evidence required)');
    module.exports = result;
}
