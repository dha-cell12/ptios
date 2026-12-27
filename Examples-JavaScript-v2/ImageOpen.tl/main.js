// Same asset and script on both native runtimes. No screen capture or input.
var result = device.image.open('sample.png');
if (!result.ok) throw new Error(result.code);
var image = result.value;
try {
    if (image.width !== 2 || image.height !== 2) throw new Error('unexpected image geometry');
    module.exports = {width: image.width, height: image.height};
} finally {
    var closed = image.close();
    if (!closed.ok) throw new Error(closed.code);
}
