// Explicit preview gate. The observed foreground endpoints do not prove pixel ownership.
var scenario = require('./scenario.json');
if (!scenario.enabled) module.exports = {preview:true};
else module.exports = device.screen.describe(scenario.options);
