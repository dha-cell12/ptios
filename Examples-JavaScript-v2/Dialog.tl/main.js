var scenario = require('./scenario.json');
var available = device.runtime.require(['feedback.dialog']);
if (!available.ok) {
    console.log('Native dialog unavailable:', available.code);
    module.exports = available;
} else if (scenario.enabled !== true) {
    console.log('Preview only. Enable the scenario on an isolated test screen with an operator present.');
    module.exports = {preview: true, renderedVerified: false};
} else {
    var result = device.feedback.dialog(scenario.dialog);
    if (!result.ok) {
        console.log('Modal did not complete; do not retry an uncertain UI effect.', result.code, result.effect);
        module.exports = {result: result, scenarioMatched: false};
    } else {
        var v = result.value;
        if (!v || v.schema !== 'feedback_dialog_v2' || v.status !== 'closed' ||
            v.effect !== 'user_response' || v.renderedVerified !== false ||
            v.deviceQualified !== false || !((v.response === 'cancelled' && v.choiceIndex === null) || (v.response === 'selected' && typeof v.choiceIndex === 'number' && Math.floor(v.choiceIndex) === v.choiceIndex && v.choiceIndex >= 0 && v.choiceIndex < scenario.dialog.choices.length)))
            throw new Error('Unexpected dialog response contract');
        var matched = v.response === scenario.expected.response && v.choiceIndex === scenario.expected.choiceIndex;
        console.log('Native dialog response:', v.response, 'choice index:', v.choiceIndex,
            'scenario matched:', matched, '(independent UI evidence required)');
        module.exports = {result: result, scenarioMatched: matched};
    }
}
