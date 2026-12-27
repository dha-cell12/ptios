// Crop an exact tiny template from one retained frame. No asset file or input.
var captured = device.screen.capture({ttlMs: 5000});
if (!captured.ok) throw Error(captured.code);
var frame = captured.value;
var image;
try {
    var size = {x: 0, y: 0, width: Math.min(frame.width, 8), height: Math.min(frame.height, 8), space: 'frame-pixels'};
    var cropped = frame.crop(size);
    if (!cropped.ok) throw Error(cropped.code);
    image = cropped.value;
    try {
        var result = frame.matchImage(image, {region: size, minScorePermille: 1000});
        if (!result.ok) throw Error(result.code);
        if (!result.value.matched) throw Error('expected exact crop');
        module.exports = result.value;
    } finally {
        var released = frame.close();
        if (!released.ok) throw Error(released.code);
    }
} finally {
    if (!image) frame.close();
    else {
        // Crop has independent native lifetime, even after the source frame closed.
        var closed = image.close();
        if (!closed.ok) throw Error(closed.code);
    }
}
