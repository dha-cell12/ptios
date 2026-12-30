var captured = device.screen.capture({ttlMs:5000});
if (!captured.ok) throw new Error(captured.code);
var frame = captured.value, geometry;
try {
    var result = frame.geometry();
    if (!result.ok) throw new Error(result.code);
    geometry = result.value;
    if (!geometry || geometry.schema !== 'frame_geometry_v2' ||
        geometry.capturePixels.width !== frame.width || geometry.capturePixels.height !== frame.height ||
        geometry.pixelFormat !== frame.pixelFormat || geometry.coordinateSpace !== 'frame-pixels' ||
        geometry.touchMappingVerified !== false || geometry.captureMappingVerified !== false ||
        geometry.atomic !== false || geometry.deviceQualified !== false)
        throw new Error('Owned frame geometry contract mismatch');
} finally {
    var closed = frame.close();
    if (!closed.ok || !closed.value.closed) throw new Error('Owned frame close failed');
}
console.log('Owned capture geometry only; no live-display substitution or touch projection.');
module.exports = geometry;
