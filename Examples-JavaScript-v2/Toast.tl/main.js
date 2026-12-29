var scenario = require('./scenario.json');
var available = device.runtime.require(['feedback.toast']);
if (!available.ok) {
    console.log('Native toast unavailable:', available.code);
    module.exports = available;
} else if (scenario.enabled !== true) {
    console.log('Preview only. Enable the scenario on a controlled test screen to queue a short toast.');
    module.exports = {preview: true, renderedVerified: false};
} else {
    var result = device.feedback.toast(scenario.toast);
    if (!result.ok) throw new Error(result.code + ': ' + result.error);
    if (!result.value || result.value.schema !== 'feedback_toast_v2' ||
        result.value.status !== 'queued' || result.value.effect !== 'queued' ||
        result.value.renderedVerified !== false || result.value.deviceQualified !== false)
        throw new Error('Unexpected toast acceptance contract');
    console.log('Native toast accepted for presentation; rendering is not verified by the SDK.', result.value);
    module.exports = result;
}
