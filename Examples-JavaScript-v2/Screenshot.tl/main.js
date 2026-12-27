// Configure an explicit ROI and a new filename under this project's storage/ before enabling.
var scenario = require('./scenario.json');
module.exports = scenario.enabled ? device.screen.screenshot(scenario.options) : {preview:true};
