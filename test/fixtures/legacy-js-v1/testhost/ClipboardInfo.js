/* Opt-in contract observation. No clipboard content/read/write fallback. */
(function () {
    'use strict';
    var report = {schema: 'testhost_clipboard_info_v1', status: 'PARTIAL', read_only: true,
        content_included: false, device_verified: false, qualification_complete: false,
        independent_verification: false, availability: 'not_run'};
    function fail() { report.status = 'FAIL'; report.error = 'unexpected_data_or_capability'; }
    try {
        var runtime = typeof device.runtimeInfo === 'function' ? device.runtimeInfo() : {};
        var capability = runtime && runtime.clipboardInfo;
        if (!capability || capability.apiAvailable !== true || typeof device.clipboardInfo !== 'function') {
            report.availability = 'api_unavailable';
        } else if (capability.metadataReadSupported !== false || capability.remoteSupported !== false || capability.deviceQualified !== false ||
            capability.contentReadSupported !== false || capability.imageDimensionsSupported !== false || capability.postWriteVerificationSupported !== false) {
            fail();
        } else {
            var reply = device.clipboardInfo();
            if (!reply || reply.ok !== true) { report.availability = 'query_failed'; }
            else {
                var value = reply.clipboardInfo;
                if (!value || value.schema !== 'clipboard_info_v1' || value.version !== 1 || value.status !== 'partial' || value.availability !== 'unsupported' ||
                    value.source !== 'not_observed' || value.accessPolicy !== 'runtime_context_unqualified' || value.contentIncluded !== false ||
                    value.rawTypeIdentifiersIncluded !== false || value.deviceQualified !== false || value.verified !== false || value.complete !== false ||
                    value.changeCount !== null || value.itemCount !== null || value.reportedEmpty !== null || value.samplesAgree !== null ||
                    !Array.isArray(value.representationKinds) || value.representationKinds.length !== 0 || value.representationKindsKnown !== false) { fail(); }
                else { report.availability = 'unsupported'; }
            }
        }
    } catch (error) { report.availability = 'query_failed'; report.error = 'observation_interrupted'; }
    // Deliberately do not persist a raw response, type names, counters or data.
    device.writeJSON('qualification/testhost-clipboard-info.json', report);
}());
