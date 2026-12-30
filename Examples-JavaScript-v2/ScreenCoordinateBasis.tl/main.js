var result = device.screen.coordinateBasis();
if (!result.ok) throw new Error(result.code);
var v = result.value;
if (!v || v.schema !== 'screen_coordinate_basis_v2' || v.status !== 'observed' ||
    v.coordinateConvention !== 'continuous_edges' ||
    [0,1,2,3].indexOf(v.uiToFixedQuarterTurnsClockwise) < 0 ||
    v.touchMappingVerified !== false || v.captureMappingVerified !== false ||
    v.physicalMappingVerified !== false || v.atomic !== false || v.deviceQualified !== false)
    throw new Error('Coordinate basis contract mismatch');
console.log('UIKit UI-to-fixed basis observed; no frame or touch mapping', v.uiToFixedQuarterTurnsClockwise);
module.exports = v;
