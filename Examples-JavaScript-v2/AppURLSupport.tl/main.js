var available = device.runtime.require(['app.canHandleURL']);
if (!available.ok) {
    console.log('Native standard scheme observation unavailable:', available.code);
    module.exports = available;
} else {
    var result = device.app.canHandleURL('https:');
    if (!result.ok) throw new Error(result.code);
    var v = result.value;
    if (!v || v.schema !== 'app_url_support_v2' ||
        !(v.canHandle === true || v.canHandle === null) ||
        v.status !== (v.canHandle === true ? 'observed' : 'unknown') ||
        v.launchability !== 'unknown' || v.effect !== 'none' || v.deviceQualified !== false)
        throw new Error('Unexpected scheme observation contract');
    console.log('Standard scheme observation:', v.status, '; no URL or app launched.');
    module.exports = result;
}
