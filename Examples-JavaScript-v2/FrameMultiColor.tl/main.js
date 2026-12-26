if (typeof device === 'undefined' || !device.runtime || device.runtime.apiVersion !== 2) throw new Error('PTIOS JavaScript API v2 is required');
function must(result) {
    if (!result.ok) throw new Error(result.code + ': ' + result.error);
    return result.value;
}
var frame = must(device.screen.capture({format:'native', ttlMs:5000}));
try {
    var x = Math.floor(frame.width / 2), y = Math.floor(frame.height / 2);
    if (x < 1 || y < 1) throw new Error('Example requires at least 2x2 frame pixels');
    var colors = must(frame.pickColors([{x:x,y:y},{x:x-1,y:y-1}]));
    var points = [{dx:0,dy:0,red:colors[0].red,green:colors[0].green,blue:colors[0].blue},
        {dx:-1,dy:-1,red:colors[1].red,green:colors[1].green,blue:colors[1].blue}];
    var left = Math.max(1,x-8), top = Math.max(1,y-8);
    var found = must(frame.findMultiColor({region:{x:left,y:top,width:x-left+1,height:y-top+1,space:'frame-pixels'},points:points}));
    console.log('First multi-color anchor on the same stored frame', found);
    module.exports = found;
} finally { must(frame.close()); }
