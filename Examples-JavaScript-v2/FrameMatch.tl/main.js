// Fixed-size sample is illustrative; a real target must be visible in the ROI.
// Same code and asset for both native runtimes, no input action.
var opened = device.image.open('sample.png');
if (!opened.ok) throw Error(opened.code);
var image = opened.value;
try {
    var captured = device.screen.capture({ttlMs: 5000});
    if (!captured.ok) throw Error(captured.code);
    var frame = captured.value;
    try {
        var result = frame.matchImage(image, {
            region: {x: 0, y: 0, width: Math.min(64, frame.width), height: Math.min(64, frame.height), space: 'frame-pixels'},
            minScorePermille: 950,
            step: 1
        });
        if (!result.ok) throw Error(result.code);
        module.exports = result.value; // matched or completed miss, no tap.
    } finally {
        var released = frame.close();
        if (!released.ok) throw Error(released.code);
    }
} finally {
    var closed = image.close();
    if (!closed.ok) throw Error(closed.code);
}
