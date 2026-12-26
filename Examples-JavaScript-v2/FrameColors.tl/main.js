if (typeof device === 'undefined' || !device.runtime || device.runtime.apiVersion !== 2) throw new Error('PTIOS JavaScript API v2 is required');
function must(result) {
    if (!result.ok) throw new Error(result.code + ': ' + result.error);
    return result.value;
}
var frame = must(device.screen.capture({format: 'native', ttlMs: 1000}));
try {
    var center = {x: Math.floor(frame.width / 2), y: Math.floor(frame.height / 2), space: 'frame-pixels'};
    var first = must(frame.pickColor(center));
    var batch = must(frame.pickColors([center, {x: 0, y: 0}, center]));
    console.log('Same captured frame RGB samples', first, batch);
    module.exports = {first: first, batch: batch, format: frame.pixelFormat};
} finally {
    must(frame.close());
}
