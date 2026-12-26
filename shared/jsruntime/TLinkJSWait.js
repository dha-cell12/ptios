// Private ES5 synchronous composition. The host clock is monotonic, never Date.now.
(function (host, prepare, requireCapabilities) {
    'use strict';
    var deadlines = [], previous = null;
    function fail(code, message) { return {ok: false, code: code, error: message, retryable: false}; }
    function clock() {
        var reply = host.waitClock();
        if (!reply || reply.ok !== true) return reply && reply.ok === false ? reply : fail('backend_unavailable', 'Wait clock unavailable');
        var now = reply.value;
        if (typeof now !== 'number' || !isFinite(now) || Math.floor(now) !== now || now < 0 ||
            now > 9007199254740991 || (previous !== null && now < previous))
            return fail('backend_unavailable', 'Invalid monotonic wait clock');
        previous = now;
        return reply;
    }
    function stopped() {
        var code = host.stopCode();
        return code ? fail(code, 'Run is stopped') : null;
    }
    function run(predicate, options, kind) {
        if (deadlines.length >= 4) return fail('busy', 'At most four nested waits');
        var stop = stopped(); if (stop) return stop;
        var stamp = clock(); if (!stamp.ok) return stamp;
        var start = stamp.value, last = start, attempts = 0, progress = false;
        if (start > 9007199254740991 - options.timeoutMs) return fail('backend_unavailable', 'Wait deadline overflow');
        var parent = deadlines.length ? deadlines[deadlines.length - 1] : null;
        var deadline = parent === null ? start + options.timeoutMs : Math.min(parent, start + options.timeoutMs);
        function finish(matched, now) {
            var value = {schema: 'wait_v2', kind: kind, matched: matched, attempts: attempts,
                elapsedMs: now - start, timeoutMs: options.timeoutMs};
            return matched ? {ok: true, code: 'ok', value: value} :
                {ok: false, code: 'timeout', error: 'Wait deadline elapsed', retryable: false, value: value};
        }
        deadlines.push(deadline);
        try {
            for (;;) {
                stop = stopped(); if (stop) return stop;
                stamp = clock(); if (!stamp.ok) return stamp;
                var now = stamp.value;
                if (progress && now <= last) return fail('backend_unavailable', 'Wait sleep made no clock progress');
                // A zero timeout permits one probe, but cannot bypass an outer deadline.
                if ((parent !== null && now >= parent) ||
                    (now >= deadline && (options.timeoutMs !== 0 || attempts !== 0))) return finish(false, now);
                attempts++;
                var observed = predicate(attempts); // Programming exceptions propagate unchanged.
                stop = stopped(); if (stop) return stop;
                stamp = clock(); if (!stamp.ok) return stamp;
                now = stamp.value;
                if (observed && observed.ok === false && typeof observed.code === 'string') return observed;
                if (observed && observed.ok === true && typeof observed.value === 'boolean') observed = observed.value;
                if (typeof observed !== 'boolean') throw new TypeError('Wait predicate must return boolean or Result<boolean>');
                if ((parent !== null && now >= parent) || (options.timeoutMs !== 0 && now >= deadline)) return finish(false, now);
                if (observed) return finish(true, now);
                if (now >= deadline) return finish(false, now);
                var pause = Math.min(options.intervalMs, deadline - now);
                var slept = host.sleep(pause);
                stop = stopped(); if (stop) return stop;
                if (!slept || slept.ok !== true) return slept && slept.ok === false ? slept : fail('backend_unavailable', 'Wait sleep unavailable');
                last = now; progress = true;
            }
        } finally { deadlines.pop(); }
    }
    function until(predicate, options) {
        if (arguments.length < 1 || arguments.length > 2 || typeof predicate !== 'function')
            return fail('invalid_argument', 'wait.until requires a predicate and optional timing');
        var prepared = prepare.wait(options); if (!prepared.ok) return prepared;
        var admission = requireCapabilities(['wait.until']);
        return admission.ok ? run(predicate, prepared.value, 'until') : admission;
    }
    function app(bundleId, options) {
        if (arguments.length < 1 || arguments.length > 2) return fail('invalid_argument', 'wait.app requires a bundle identifier and optional timing');
        var bundle = prepare.bundleId(bundleId); if (!bundle.ok) return bundle;
        var prepared = prepare.wait(options); if (!prepared.ok) return prepared;
        var admission = requireCapabilities(['wait.app', 'app.state']); if (!admission.ok) return admission;
        return run(function () {
            var observation = host.appState(bundle.value);
            if (!observation || observation.ok !== true) return observation;
            if (!observation.value || (observation.value.running !== true && observation.value.running !== null))
                return fail('backend_unavailable', 'Invalid app observation');
            return observation.value.running === true;
        }, prepared.value, 'app');
    }
    return {until: until, app: app};
})
