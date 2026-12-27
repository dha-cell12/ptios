// Configure the intended OCR text and ROI before enabling. Preview captures nothing.
var scenario = require('./scenario.json');
module.exports = scenario.enabled ? device.wait.text(scenario.expected, scenario.options, scenario.timing) : {preview:true};
