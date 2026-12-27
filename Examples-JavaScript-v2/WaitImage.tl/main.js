// Choose the desired bundled template/ROI, then enable scenario.json.
// A preview makes no capture or asset open.
var scenario = require('./scenario.json');
if (!scenario.enabled) {
    module.exports = {preview: true};
} else {
    var opened = device.image.open('sample.png');
    if (!opened.ok) throw Error(opened.code);
    try {
        module.exports = device.wait.image(opened.value, scenario.scan, scenario.timing);
    } finally {
        var closed = opened.value.close();
        if (!closed.ok) throw Error(closed.code);
    }
}
