if (typeof device === 'undefined' || !device.runtime || device.runtime.apiVersion !== 2) throw new Error('PTIOS JavaScript API v2 is required');
function must(result) {
    if (!result.ok) throw new Error(result.code + ': ' + result.error);
    return result.value;
}
var frame = must(device.screen.capture({format: 'native', ttlMs: 5000}));
try {
    // Observe a real stored pixel, then search for it in a small explicit region of that same frame.
    var center = {x: Math.floor(frame.width / 2), y: Math.floor(frame.height / 2), space: 'frame-pixels'};
    var pixel = must(frame.pickColor(center));
    var region = {x: Math.max(0, center.x - 8), y: Math.max(0, center.y - 8),
        width: Math.min(center.x + 9, frame.width) - Math.max(0, center.x - 8),
        height: Math.min(center.y + 9, frame.height) - Math.max(0, center.y - 8), space: 'frame-pixels'};
    var found = must(frame.findColor({region: region, color: {red: pixel.red, green: pixel.green, blue: pixel.blue}, tolerance: 0, step: 1}));
    var checked = must(frame.isColors([pixel, pixel], 0));
    console.log('First match on stored frame', found, 'both stored colors match', checked);
    module.exports = {found: found, checked: checked};
} finally {
    must(frame.close());
}
