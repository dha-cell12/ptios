var scenario = require('./scenario.json');
var available = device.runtime.require(['app.open']);
if (!available.ok) {
    console.log('Native app open unavailable:', available.code);
    module.exports = available;
} else if (scenario.enabled !== true) {
    console.log('Preview only. Enable only for an authorized controlled target.');
    module.exports = {preview:true, foregroundVerified:false};
} else {
    var result = device.app.open({bundleId:scenario.bundleId});
    if (result.ok) {
        var v = result.value;
        if (!v || v.schema !== 'app_open_v2' || v.effect !== 'accepted' ||
            v.foregroundVerified !== false || v.deviceQualified !== false)
            throw new Error('Unexpected app launch acknowledgement contract');
    }
    console.log('App open result:', result.code, '(no independent foreground proof)');
    module.exports = result;
}
