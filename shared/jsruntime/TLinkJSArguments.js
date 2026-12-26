// SDK v2 argument preparation. ES5 for JavaScriptCore; no native effects here.
// Kept separate from providers so an entire batch is validated before admission.
(function (global) {
    'use strict';
    var own = Object.prototype.hasOwnProperty;
    function invalid(message) {
        return {ok: false, code: 'invalid_argument', error: message, retryable: false};
    }
    function record(value) {
        return value !== null && typeof value === 'object' && !Array.isArray(value);
    }
    function fields(value, allowed) {
        if (!record(value)) return false;
        var keys = Object.getOwnPropertyNames(value);
        for (var i = 0; i < keys.length; ++i) {
            var descriptor = Object.getOwnPropertyDescriptor(value, keys[i]);
            if (allowed.indexOf(keys[i]) < 0 || !own.call(descriptor, 'value') || !descriptor.enumerable) return false;
        }
        return true;
    }
    function finite(value, min, max) {
        return typeof value === 'number' && isFinite(value) && value >= min && value <= max;
    }
    function integer(value, min, max) {
        return finite(value, min, max) && Math.floor(value) === value;
    }
    function point(value) {
        return fields(value, ['x', 'y', 'space']) && own.call(value, 'x') && own.call(value, 'y') && finite(value.x, 0, 2147483647) &&
            finite(value.y, 0, 2147483647) && (!own.call(value, 'space') || value.space === 'native-pixels');
    }
    function touch(kind, input) {
        var out, allowed, duration, i;
        if (kind === 'tap' || kind === 'longPress') {
            allowed = ['x', 'y', 'durationMs', 'space'];
            if (!fields(input, allowed) || !own.call(input, 'x') || !own.call(input, 'y') || !point({x: input.x, y: input.y,
                space: own.call(input, 'space') ? input.space : 'native-pixels'})) return invalid('Invalid touch point');
            duration = own.call(input, 'durationMs') ? input.durationMs : (kind === 'tap' ? 50 : undefined);
            if (!integer(duration, 1, 60000)) return invalid('durationMs must be an integer from 1 to 60000');
            out = {type: kind, x: input.x, y: input.y, durationMs: duration, space: 'native-pixels'};
        } else if (kind === 'swipe') {
            if (!fields(input, ['from', 'to', 'durationMs']) || !own.call(input, 'from') || !own.call(input, 'to') ||
                !own.call(input, 'durationMs') || !point(input.from) || !point(input.to) ||
                !integer(input.durationMs, 1, 60000)) return invalid('Swipe requires from, to and durationMs');
            out = {type: kind, from: {x: input.from.x, y: input.from.y, space: 'native-pixels'},
                to: {x: input.to.x, y: input.to.y, space: 'native-pixels'}, durationMs: input.durationMs};
        } else if (kind === 'gesture') {
            if (!fields(input, ['points', 'durationMs', 'finger']) || !own.call(input, 'points') || !own.call(input, 'durationMs') || !Array.isArray(input.points) ||
                input.points.length < 2 || input.points.length > 512 || !integer(input.durationMs, 1, 60000) ||
                (own.call(input, 'finger') && !integer(input.finger, 0, 9))) return invalid('Invalid gesture');
            out = {type: kind, points: [], durationMs: input.durationMs,
                finger: own.call(input, 'finger') ? input.finger : 0};
            for (i = 0; i < input.points.length; ++i) {
                var position = input.points[i];
                if (!point(position)) return invalid('Invalid gesture point');
                out.points.push({x: position.x, y: position.y, space: 'native-pixels'});
            }
        } else return invalid('Unknown touch operation');
        return {ok: true, code: 'ok', value: out};
    }
    function batch(commands) {
        if (!Array.isArray(commands) || commands.length < 1 || commands.length > 256) return invalid('Batch requires 1..256 commands');
        var plans = [], totalMs = 0, totalPoints = 0;
        for (var i = 0; i < commands.length; ++i) {
            var command = commands[i];
            if (!fields(command, ['type', 'x', 'y', 'space', 'from', 'to', 'durationMs', 'points', 'finger']) ||
                !own.call(command, 'type')) return invalid('Batch command requires data fields and type');
            var args = {}, keys = Object.keys(command);
            for (var k = 0; k < keys.length; ++k) if (keys[k] !== 'type') args[keys[k]] = command[keys[k]];
            var result = touch(command.type, args);
            if (!result.ok) return result;
            totalMs += result.value.durationMs;
            if (totalMs > 300000) return invalid('Batch duration exceeds 300000ms');
            totalPoints += result.value.type === 'gesture' ? result.value.points.length : result.value.type === 'swipe' ? 2 : 1;
            if (totalPoints > 8192) return {ok: false, code: 'output_limit', error: 'Touch point budget exceeds 8192', retryable: false};
            plans.push(result.value);
        }
        return {ok: true, code: 'ok', value: plans};
    }
    function milliseconds(value) {
        return integer(value, 0, 300000) ? {ok: true, code: 'ok', value: value} :
            invalid('Milliseconds must be an integer from 0 to 300000');
    }
    function wait(options) {
        options = options === undefined ? {} : options;
        if (!fields(options, ['timeoutMs', 'intervalMs'])) return invalid('Unknown wait option');
        var timeoutMs = own.call(options, 'timeoutMs') ? options.timeoutMs : 5000;
        var intervalMs = own.call(options, 'intervalMs') ? options.intervalMs : 100;
        if (!integer(timeoutMs, 0, 300000) || !integer(intervalMs, 1, 60000)) return invalid('Invalid wait timing');
        return {ok: true, code: 'ok', value: {timeoutMs: timeoutMs, intervalMs: intervalMs}};
    }
    function appOptions(options, name) {
        options = options === undefined ? {} : options;
        if (!fields(options, ['limit'])) return invalid('Unknown ' + name + ' option');
        var limit = own.call(options, 'limit') ? options.limit : 64;
        return integer(limit, 1, 64) ? {ok: true, code: 'ok', value: {limit: limit}} : invalid('limit must be an integer from 1 to 64');
    }
    function appRunning(options) { return appOptions(options, 'app.running'); }
    function appList(options) { return appOptions(options, 'app.list'); }
    function bundleId(value) {
        return typeof value === 'string' && value.length >= 1 && value.length <= 255 &&
            /^[A-Za-z0-9_-]+(\.[A-Za-z0-9_-]+)*$/.test(value) ? {ok: true, code: 'ok', value: value} : invalid('Invalid bundle identifier');
    }
    function storagePath(value) {
        if (typeof value !== 'string' || value.length < 1 || value.length > 1016 || value.charAt(0) === '/' ||
            /[\\:\u0000-\u001f\u007f-\u009f]/.test(value)) return invalid('Invalid storage-relative path');
        var parts = value.split('/');
        if (parts.length > 64) return invalid('Storage path exceeds 64 components');
        for (var p = 0; p < parts.length; ++p) {
            var part = parts[p], bytes = 0;
            if (!part.length || part === '.' || part === '..') return invalid('Invalid storage path component');
            for (var i = 0; i < part.length; ++i) {
                var c = part.charCodeAt(i);
                if (c >= 0xd800 && c <= 0xdbff) {
                    var low = part.charCodeAt(++i);
                    if (!(low >= 0xdc00 && low <= 0xdfff)) return invalid('Invalid storage path Unicode');
                    bytes += 4;
                } else if (c >= 0xdc00 && c <= 0xdfff) return invalid('Invalid storage path Unicode');
                else bytes += c < 0x80 ? 1 : c < 0x800 ? 2 : 3;
            }
            if (bytes > 255) return invalid('Storage path component exceeds 255 UTF-8 bytes');
        }
        return {ok: true, code: 'ok', value: value};
    }
    // The host captures this object privately; it is not an SDK global.
    var api = {touch: touch, batch: batch, milliseconds: milliseconds, wait: wait, appRunning: appRunning, appList: appList, bundleId: bundleId, storagePath: storagePath};
    if (typeof module === 'object' && module.exports) module.exports = api;
    else global.__TLinkJSArguments = api;
}(this));
