var scenario = require('./scenario.json');
console.log('Native touch runtime', device.runtime.info().value.runtime);
if (scenario.enabled !== true) {
    console.log('Preview only. Set scenario.enabled to true after choosing explicit touch-pixels or normalized coordinates for your test surface.', scenario.commands);
    module.exports = {preview: true, commandCount: scenario.commands.length};
} else {
    var result = device.touch.batch(scenario.commands);
    if (!result.ok) throw new Error(result.code + ': ' + result.error);
    console.log('Native touch batch', result.value);
    module.exports = result;
}
