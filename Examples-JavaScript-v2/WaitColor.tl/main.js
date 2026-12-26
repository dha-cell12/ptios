if (typeof device === 'undefined' || !device.runtime || device.runtime.apiVersion !== 2) {
    throw new Error('PTIOS JavaScript API v2 is required');
}
var scenario = require('./scenario.json');
if (!scenario.enabled) {
    console.log('Color wait preview; choose frame-pixel ROI/RGB before enabling.', scenario);
    module.exports = {preview:true};
} else {
    var result = device.wait.color(scenario.scan, scenario.timing);
    console.log('Owned color observation wait', result);
    module.exports = result;
}
