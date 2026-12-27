// Explicit preview gate; enable only on an authorized device/screen. No text or pixels logged.
var scenario = require('./scenario.json');
if (!scenario.enabled) module.exports = {preview:true};
else module.exports = device.screen.describe(scenario.options);
