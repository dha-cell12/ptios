// Choose your own text ROI and installed Tesseract language before enabling.
var scenario = require('./scenario.json');
if (!scenario.enabled) {
    module.exports = {preview:true};
} else {
    var captured = device.screen.capture({ttlMs:5000});
    if (!captured.ok) throw Error(captured.code);
    try {
        module.exports = captured.value.ocr(scenario.options);
    } finally {
        var closed = captured.value.close();
        if (!closed.ok) throw Error(closed.code);
    }
}
