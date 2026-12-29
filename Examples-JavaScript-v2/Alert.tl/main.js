var scenario = require('./scenario.json');
var available = device.runtime.require(['feedback.alert']);
if (!available.ok) {
    console.log('Native alert unavailable:', available.code);
    module.exports = available;
} else if (scenario.enabled !== true) {
    console.log('Preview only. Enable the scenario on an isolated test screen with an operator present.');
    module.exports = {preview: true, renderedVerified: false};
} else {
    var result = device.feedback.alert(scenario.alert);
    if (!result.ok) {
        console.log('Modal did not complete; do not retry an uncertain UI effect.', result.code, result.effect);
        module.exports = {result: result, scenarioMatched: false};
    } else {
        var v = result.value;
        if (!v || v.schema !== 'feedback_alert_v2' || v.status !== 'closed' ||
            v.effect !== 'user_response' || v.renderedVerified !== false ||
            v.deviceQualified !== false || !((v.response === 'confirmed' || v.response === 'cancelled') && v.choiceIndex === null))
            throw new Error('Unexpected alert response contract');
        var matched = v.response === scenario.expected.response && v.choiceIndex === scenario.expected.choiceIndex;
        console.log('Native alert response:', v.response, 'choice index:', v.choiceIndex,
            'scenario matched:', matched, '(independent UI evidence required)');
        module.exports = {result: result, scenarioMatched: matched};
    }
}
