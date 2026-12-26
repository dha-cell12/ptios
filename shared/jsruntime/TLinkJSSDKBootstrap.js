// Private factory shared by all three JSC runners. No native task tunnel.
(function (global, host, prepare, moduleFactory, consoleObject, waitFactory) {
    'use strict';
    var own = Object.prototype.hasOwnProperty;
    function freeze(value) {
        if (value && typeof value === 'object' && !Object.isFrozen(value)) {
            Object.keys(value).forEach(function (key) { freeze(value[key]); });
            Object.freeze(value);
        }
        return value;
    }
    function ok(value) { return {ok: true, code: 'ok', value: value}; }
    function fail(code, message) { return {ok: false, code: code, error: message, retryable: false}; }
    var info = freeze(host.info), capabilities = freeze(host.capabilities);
    function requireCapabilities(names) {
        if (!Array.isArray(names) || names.length > 128) return fail('invalid_argument', 'Expected a bounded capability list');
        var seen = Object.create(null);
        for (var i = 0; i < names.length; ++i) {
            var name = names[i];
            if (typeof name !== 'string' || name.length > 128 ||
                !/^[a-z][a-zA-Z0-9]*(\.[a-z][a-zA-Z0-9]*)*$/.test(name) || seen[name])
                return fail('invalid_argument', 'Invalid or duplicate capability name');
            seen[name] = true;
        }
        var stopped = host.stopCode();
        if (stopped) return fail(stopped, 'Run is stopped');
        for (i = 0; i < names.length; ++i) {
            var feature = own.call(capabilities.features, names[i]) ? capabilities.features[names[i]] : null;
            if (!feature || !feature.apiAvailable || !feature.backendAvailable)
                return fail('unsupported', feature && feature.reason || 'Capability unavailable: ' + names[i]);
            if (!feature.authorized) return fail(feature.authorizationCode || 'permission_denied', feature.reason || 'Capability not authorized: ' + names[i]);
        }
        return ok({required: names.slice()});
    }
    var device = {
        runtime: {
            apiVersion: 2,
            info: function () { return ok(info); },
            capabilities: function () { return ok(capabilities); },
            require: requireCapabilities,
            shouldStop: function () { return !!host.stopCode(); }
        },
        sleep: function (ms) {
            var validated = prepare.milliseconds(ms);
            return validated.ok ? host.sleep(validated.value) : validated;
        }
    };
    if (typeof host.touch === 'function' && Array.isArray(host.touchOperations)) {
        device.touch = {};
        host.touchOperations.forEach(function (operation) {
            device.touch[operation.name] = function (input) {
                var plan = operation.name === 'batch' ? prepare.batch(input) : prepare.touch(operation.name, input);
                if (!plan.ok) return plan;
                var admission = requireCapabilities([operation.capability]);
                return admission.ok ? host.touch(operation.id, plan.value) : admission;
            };
        });
    }
    if (typeof host.screenSize === 'function') {
        device.screen = {
            size: function () {
                if (arguments.length) return fail('invalid_argument', 'screen.size takes no arguments');
                var admission = requireCapabilities(['screen.size']);
                return admission.ok ? host.screenSize([]) : admission;
            }
        };
    }
    if (typeof host.systemInfo === 'function') {
        device.system = {
            info: function () {
                if (arguments.length) return fail('invalid_argument', 'system.info takes no arguments');
                var admission = requireCapabilities(['system.info']);
                return admission.ok ? host.systemInfo([]) : admission;
            }
        };
    }
    if (typeof host.systemBattery === 'function') {
        device.system = device.system || {};
        device.system.battery = function () {
            if (arguments.length) return fail('invalid_argument', 'system.battery takes no arguments');
            var admission = requireCapabilities(['system.battery']);
            return admission.ok ? host.systemBattery([]) : admission;
        };
    }
    if (typeof host.appRunning === 'function') {
        device.app = {
            running: function (options) {
                if (arguments.length > 1) return fail('invalid_argument', 'app.running takes at most one options object');
                var prepared = prepare.appRunning(options);
                if (!prepared.ok) return prepared;
                var admission = requireCapabilities(['app.running']);
                return admission.ok ? host.appRunning(prepared.value) : admission;
            }
        };
    }
    if (typeof host.appInfo === 'function') {
        device.app = device.app || {};
        device.app.info = function (bundleId) {
            if (arguments.length !== 1) return fail('invalid_argument', 'app.info requires one bundle identifier');
            var prepared = prepare.bundleId(bundleId);
            if (!prepared.ok) return prepared;
            var admission = requireCapabilities(['app.info']);
            return admission.ok ? host.appInfo(prepared.value) : admission;
        };
    }
    if (typeof host.appState === 'function') {
        device.app = device.app || {};
        device.app.state = function (bundleId) {
            if (arguments.length !== 1) return fail('invalid_argument', 'app.state requires one bundle identifier');
            var prepared = prepare.bundleId(bundleId);
            if (!prepared.ok) return prepared;
            var admission = requireCapabilities(['app.state']);
            return admission.ok ? host.appState(prepared.value) : admission;
        };
    }
    if (typeof host.appList === 'function') {
        device.app = device.app || {};
        device.app.list = function (options) {
            if (arguments.length > 1) return fail('invalid_argument', 'app.list takes at most one options object');
            var prepared = prepare.appList(options);
            if (!prepared.ok) return prepared;
            var admission = requireCapabilities(['app.list']);
            return admission.ok ? host.appList(prepared.value) : admission;
        };
    }
    if (typeof waitFactory === 'function' && typeof host.waitClock === 'function' && typeof host.sleep === 'function') {
        device.wait = waitFactory(host, prepare, requireCapabilities);
    }
    freeze(device);
    // Run preflight before creating/evaluating any user module, including main.
    var admission = requireCapabilities(info.manifest.requiredCapabilities);
    if (!admission.ok) throw new Error(admission.code + ': ' + admission.error);
    var loader = moduleFactory(host.readModule, info.manifest.entry, device);
    Object.defineProperty(global, 'device', {value: device, writable: false, configurable: false, enumerable: true});
    Object.defineProperty(global, 'require', {value: loader.require, writable: false, configurable: false, enumerable: true});
    Object.defineProperty(global, 'console', {value: freeze(consoleObject), writable: false, configurable: false, enumerable: true});
    return loader;
})
