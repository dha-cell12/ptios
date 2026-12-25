/* Opt-in local script; observation only, no app launch/kill/setting action. */
(function () {
    'use strict';
    var report = {schema: 'testhost_app_queries_v1', status: 'PARTIAL', device_verified: false,
        qualification_complete: false, read_only: true, inventory: 'not_run', handler: 'not_run',
        inventory_count: 0, complete: false, independent_verification: false};
    function valid(q, operation) {
        return q && q.schema === 'app_query_v1' && q.version === 1 && q.operation === operation &&
            q.complete === false && q.verified === false && q.deviceQualified === false && q.readOnly === true &&
            ['partial', 'unsupported', 'unavailable'].indexOf(q.status) >= 0 && Array.isArray(q.items) && q.items.length <= 64;
    }
    function contractFailure() { report.status = 'FAIL'; report.error = 'contract_mismatch'; }
    try {
        if (typeof device.listRunningApps !== 'function' || typeof device.canHandleURL !== 'function') {
            report.inventory = report.handler = 'api_unavailable';
        } else {
            var result = device.listRunningApps({limit: 64});
            if (!result || result.ok !== true) { report.inventory = 'query_failed'; }
            else if (!valid(result.query, 'running')) { contractFailure(); }
            else {
                var q = result.query;
                report.inventory = q.status; report.inventory_count = q.items.length;
                q.items.forEach(function (app) {
                    if (!app || typeof app.bundleId !== 'string' || !/^[A-Za-z0-9_.-]{1,255}$/.test(app.bundleId) ||
                        typeof app.pid !== 'number' || app.pid < 1 || app.pid > 2147483647 || Math.floor(app.pid) !== app.pid ||
                        typeof app.executable !== 'string' || app.executable.length < 1 || app.executable.length > 128 ||
                        /[\/\\\x00-\x1f\x7f]/.test(app.executable) || app.verified !== false ||
                        ['foreground_reported', 'background_reported', 'unknown'].indexOf(app.state) < 0) { contractFailure(); }
                });
                if (q.status !== 'partial' && q.items.length) { contractFailure(); }
            }
            // Deliberately unknown test scheme. Query only; never invoke openUrl.
            result = device.canHandleURL('tlink-testhost-qualification-probe:', {limit: 1});
            if (!result || result.ok !== true) { report.handler = 'query_failed'; }
            else if (!valid(result.query, 'urlHandler') || result.query.status !== 'unsupported' ||
                result.query.canHandle !== null || result.query.items.length !== 0) { contractFailure(); }
            else { report.handler = 'unsupported'; }
        }
    } catch (error) { report.inventory = 'query_failed'; report.error = 'observation_interrupted'; }
    // Counts/status only. Do not persist app names/PIDs, paths or a raw result.
    device.writeJSON('qualification/testhost-app-queries.json', report);
}());
