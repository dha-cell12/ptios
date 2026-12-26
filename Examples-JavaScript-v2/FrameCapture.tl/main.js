if (typeof device === 'undefined' || !device.runtime || device.runtime.apiVersion !== 2) {
    throw new Error('PTIOS JavaScript API v2 is required');
}
var result = device.screen.capture({format: 'native', ttlMs: 1000});
if (!result.ok) throw new Error(result.code + ': ' + result.error);
var frame = result.value;
try {
    console.log('Owned frame', frame.width, frame.height, frame.pixelFormat, frame.coordinateSpace);
    module.exports = {width: frame.width, height: frame.height, pixelFormat: frame.pixelFormat};
} finally {
    var closed = frame.close();
    if (!closed.ok) throw new Error(closed.code + ': ' + closed.error);
}
