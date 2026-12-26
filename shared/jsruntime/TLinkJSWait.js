// Private ES5 synchronous composition. The host clock is monotonic, never Date.now.
(function (host, prepare, requireCapabilities, device) {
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
        function boundary() {
            var stop = stopped(); if (stop) return stop;
            var stamp = clock(); if (!stamp.ok) return stamp;
            return (parent !== null && stamp.value >= parent) || (options.timeoutMs !== 0 && stamp.value >= deadline) ? finish(false, stamp.value) : null;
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
                var observed = predicate(attempts, boundary); // Programming exceptions propagate unchanged.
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
        return admission.ok ? run(function (attempt) { return predicate(attempt); }, prepared.value, 'until') : admission;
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
    function color(options, timing) {
        if (arguments.length < 1 || arguments.length > 2) return fail('invalid_argument', 'wait.color requires scan options and optional timing');
        var scan = prepare.frameFind(options); if (!scan.ok) return scan;
        var prepared = prepare.wait(timing); if (!prepared.ok) return prepared;
        var admission = requireCapabilities(['wait.color', 'screen.capture', 'frame.findColor']); if (!admission.ok) return admission;
        if (!device || !device.screen || typeof device.screen.capture !== 'function') return fail('unsupported', 'Owned capture provider unavailable');
        return run(function (attempt, boundary) {
            var before = boundary(); if (before) return before;
            var captured = device.screen.capture({format: 'native', ttlMs: 5000});
            if (!captured || captured.ok !== true) return captured || fail('backend_unavailable', 'Invalid capture result');
            var frame = captured.value, result, cleanup, primary, thrown = false;
            // Native FrameHandles are frozen. Preserve the original query exception
            // even if cleanup itself throws; native run cleanup still owns the lease.
            try { result = boundary() || frame.findColor(scan.value); }
            catch (error) { primary = error; thrown = true; }
            try { cleanup = frame.close(); }
            catch (closeError) { if (!thrown && !(result && result.ok === false)) throw closeError; }
            if (thrown) throw primary;
            if (result && result.ok === false) return result;
            if (!cleanup || cleanup.ok !== true) return cleanup || fail('backend_unavailable', 'Frame cleanup unavailable');
            if (!result || result.ok !== true || !result.value || typeof result.value.matched !== 'boolean')
                return fail('backend_unavailable', 'Invalid color observation');
            return result.value.matched;
        }, prepared.value, 'color');
    }
    return {until: until, app: app, color: color};
})
