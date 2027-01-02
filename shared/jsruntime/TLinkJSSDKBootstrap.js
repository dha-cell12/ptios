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
    // Object identity, never an enumerable/reflectable token on a handle.
    var imageIdentities = typeof WeakMap === 'function' ? new WeakMap() : null;
    var imageGet = imageIdentities ? imageIdentities.get.bind(imageIdentities) : null;
    var imageSet = imageIdentities ? imageIdentities.set.bind(imageIdentities) : null;
    var freezeImage = Object.freeze;
    function wrapImage(metadata) {
        var token = metadata.token;
        var handle = freezeImage({width: metadata.width, height: metadata.height, deviceQualified: metadata.deviceQualified,
            close: function () { return arguments.length ? fail('invalid_argument', 'close takes no arguments') : host.imageClose(token); }});
        if (imageSet) imageSet(handle, token);
        return ok(handle);
    }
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
    // Explicit qualification only; the normal capability lookup never queries AX.
    if (typeof host.axRootProbe === 'function') {
        device.runtime.probeAccessibility = function (bundleId) {
            if (arguments.length !== 1 || (bundleId !== 'com.apple.calculator' && bundleId !== 'com.apple.mobiletimer'))
                return fail('invalid_argument', 'Expected Calculator or Clock qualification target');
            var caps = ['runtime.capabilities','app.frontmost','app.state'];
            for (var i = 0; i < caps.length; ++i)
                if (info.manifest.requiredCapabilities.indexOf(caps[i]) < 0 && info.manifest.optionalCapabilities.indexOf(caps[i]) < 0)
                    return fail('permission_denied', 'Explicit qualification capabilities required');
            var admitted = requireCapabilities(caps);
            return admitted.ok ? host.axRootProbe(bundleId) : admitted;
        };
    }
    // Explicit opt-in compatibility with the already prepared V1 provider.
    // No broad UI capability, activation or arbitrary native task fallback.
    if (typeof host.legacyAXButton === 'function') {
        device.runtime.findPreparedCalculatorButton = function (digit) {
            if (arguments.length !== 1 || typeof digit !== 'string' || digit.length !== 1 || !/^[0-9]$/.test(digit))
                return fail('invalid_argument','Expected one Calculator digit');
            var caps = ['runtime.capabilities','app.frontmost','app.state'];
            for (var i=0;i<caps.length;++i)
                if (info.manifest.requiredCapabilities.indexOf(caps[i])<0 && info.manifest.optionalCapabilities.indexOf(caps[i])<0)
                    return fail('permission_denied','Explicit qualification capabilities required');
            var admitted=requireCapabilities(caps);
            return admitted.ok ? host.legacyAXButton(digit) : admitted;
        };
    }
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
    if (typeof host.touchZoom === 'function') {
        device.touch = device.touch || {};
        device.touch.zoom = function (options) {
            if (arguments.length !== 1) return fail('invalid_argument','touch.zoom requires one options record');
            var plan = prepare.zoom(options);
            if (!plan.ok) return plan;
            var admission = requireCapabilities(['touch.zoom']);
            if (!admission.ok) return admission;
            if (info.manifest.requiredCapabilities.indexOf('touch.zoom')<0 && info.manifest.optionalCapabilities.indexOf('touch.zoom')<0)
                return fail('permission_denied','Zoom capability must be declared');
            return host.touchZoom(plan.value);
        };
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
    if (typeof host.screenGeometry === 'function') {
        device.screen = device.screen || {};
        device.screen.geometry = function () {
            if (arguments.length) return fail('invalid_argument', 'screen.geometry takes no arguments; only live display observation is supported');
            var admission = requireCapabilities(['screen.geometry']);
            return admission.ok ? host.screenGeometry([]) : admission;
        };
    }
    if (typeof host.screenCoordinateBasis === 'function') {
        device.screen = device.screen || {};
        device.screen.coordinateBasis = function () {
            if (arguments.length) return fail('invalid_argument', 'screen.coordinateBasis takes no arguments');
            var admission = requireCapabilities(['screen.coordinateBasis']);
            if (!admission.ok) return admission;
            if(info.manifest.requiredCapabilities.indexOf('screen.coordinateBasis')<0&&info.manifest.optionalCapabilities.indexOf('screen.coordinateBasis')<0)
                return fail('permission_denied','Coordinate basis capability must be declared');
            return host.screenCoordinateBasis([]);
        };
    }
    if (typeof host.screenCapture === 'function' && typeof host.frameClose === 'function') {
        device.screen = device.screen || {};
        var freezeFrame = Object.freeze;
        device.screen.capture = function (options) {
            if (arguments.length > 1) return fail('invalid_argument', 'screen.capture takes at most one options object');
            var prepared = prepare.frameCapture(options);
            if (!prepared.ok) return prepared;
            var admission = requireCapabilities(['screen.capture']);
            if (!admission.ok) return admission;
            var result = host.screenCapture(prepared.value);
            if (!result.ok) return result;
            var data = result.value, token = data.token;
            function pick(input, many, count) {
                if (count !== 1) return fail('invalid_argument', 'Frame pick requires exactly one point or points array');
                var plan = prepare.framePick(input, many);
                if (!plan.ok) return plan;
                var capability = many ? 'frame.pickColors' : 'frame.pickColor';
                var query = requireCapabilities([capability]);
                if (!query.ok) return query;
                if (typeof host.framePick !== 'function') return fail('unsupported', 'Owned frame color provider unavailable');
                return host.framePick(token, many ? 32 : 31, plan.value);
            }
            function scan(plan, operation, capability) {
                if (!plan.ok) return plan;
                var query = requireCapabilities([capability]);
                if (!query.ok) return query;
                if (typeof host.frameScan !== 'function') return fail('unsupported', 'Owned frame scan provider unavailable');
                return host.frameScan(token, operation, plan.value);
            }
            return ok(freezeFrame({width: data.width, height: data.height, pixelFormat: data.pixelFormat,
                coordinateSpace: data.coordinateSpace, ttlMs: data.ttlMs, deviceQualified: data.deviceQualified,
                geometry: function () {
                    if (arguments.length) return fail('invalid_argument', 'frame.geometry takes no arguments');
                    var admission = requireCapabilities(['screen.capture','frame.geometry']);
                    if (!admission.ok) return admission;
                    if(info.manifest.requiredCapabilities.indexOf('frame.geometry')<0&&info.manifest.optionalCapabilities.indexOf('frame.geometry')<0)
                        return fail('permission_denied','Owned frame geometry capability must be declared');
                    if(typeof host.frameGeometry !== 'function')return fail('unsupported','Owned frame geometry provider unavailable');
                    return host.frameGeometry(token);
                },
                pickColor: function (point) { return pick(point, false, arguments.length); },
                pickColors: function (points) { return pick(points, true, arguments.length); },
                findColor: function (options) {
                    if (arguments.length !== 1) return fail('invalid_argument', 'findColor requires one options record');
                    return scan(prepare.frameFind(options), 33, 'frame.findColor');
                },
                findMultiColor: function (options) {
                    if (arguments.length !== 1) return fail('invalid_argument', 'findMultiColor requires one options record');
                    return scan(prepare.frameMulti(options), 35, 'frame.findMultiColor');
                },
                crop: function (region) {
                    if (arguments.length !== 1) return fail('invalid_argument', 'crop requires one frame-pixel rectangle');
                    var plan = prepare.frameCrop(region);
                    if (!plan.ok) return plan;
                    var admission = requireCapabilities(['frame.crop']);
                    if (!admission.ok) return admission;
                    if (typeof host.frameCrop !== 'function' || typeof host.imageClose !== 'function')
                        return fail('unsupported', 'Native owned crop unavailable');
                    var result = host.frameCrop(token, plan.value);
                    return result.ok ? wrapImage(result.value) : result;
                },
                ocr: function (options) {
                    if (arguments.length !== 1) return fail('invalid_argument', 'ocr requires one frame-pixel options record');
                    var plan = prepare.frameOCR(options);
                    if (!plan.ok) return plan;
                    var admission = requireCapabilities(['screen.capture','ocr.tesseract']);
                    if (!admission.ok) return admission;
                    if (typeof host.frameOCR !== 'function') return fail('unsupported', 'Owned native Tesseract unavailable');
                    return host.frameOCR(token, plan.value);
                },
                matchImage: function (image, options) {
                    if (arguments.length !== 2) return fail('invalid_argument', 'matchImage requires ImageHandle and options');
                    var plan = prepare.frameMatch(options);
                    if (!plan.ok) return plan;
                    var admission = requireCapabilities(['frame.matchImage']);
                    if (!admission.ok) return admission;
                    if (typeof host.frameMatch !== 'function' || !imageGet) return fail('unsupported', 'Native owned image match unavailable');
                    var imageToken = image && typeof image === 'object' ? imageGet(image) : undefined;
                    if (imageToken === undefined) return fail('owner_mismatch', 'Expected this run\'s ImageHandle');
                    return host.frameMatch(token, imageToken, plan.value);
                },
                isColors: function (points, tolerance) {
                    if (arguments.length < 1 || arguments.length > 2) return fail('invalid_argument', 'isColors requires points and optional tolerance');
                    return scan(prepare.frameIsColors(points, tolerance, arguments.length === 2), 34, 'frame.isColors');
                },
                close: function () {
                    return arguments.length ? fail('invalid_argument', 'close takes no arguments') : host.frameClose(token);
                }}));
        };
    }
    if (typeof host.screenDescribe === 'function') {
        device.screen = device.screen || {};
        device.screen.describe = function (options) {
            if (arguments.length > 1) return fail('invalid_argument', 'screen.describe takes at most one options record');
            var plan=prepare.screenDescribe(options);if (!plan.ok) return plan;
            var required=plan.value.foreground===true?
                (plan.value.ocr===null?['screen.capture','screen.describe','app.frontmost']:['screen.capture','screen.describe','app.frontmost','ocr.tesseract']):
                (plan.value.ocr===null?['screen.capture','screen.describe']:['screen.capture','screen.describe','ocr.tesseract']);
            var admission=requireCapabilities(required);
            return admission.ok ? host.screenDescribe(plan.value) : admission;
        };
    }
    if (typeof host.screenScreenshot === 'function') {
        device.screen = device.screen || {};
        device.screen.screenshot = function (options) {
            if (arguments.length !== 1) return fail('invalid_argument', 'screen.screenshot requires one scoped file options record');
            var prepared=prepare.screenScreenshot(options);if (!prepared.ok) return prepared;
            var admission=requireCapabilities(['screen.capture','screen.screenshot']);
            return admission.ok ? host.screenScreenshot(prepared.value) : admission;
        };
    }
    if (typeof host.imageOpen === 'function' && typeof host.imageClose === 'function') {
        device.image = {open: function (path) {
            if (arguments.length !== 1) return fail('invalid_argument', 'image.open requires one asset-relative path');
            var prepared = prepare.imageAsset(path);
            if (!prepared.ok) return prepared;
            var admission = requireCapabilities(['image.open']);
            if (!admission.ok) return admission;
            var result = host.imageOpen(prepared.value);
            if (!result.ok) return result;
            return wrapImage(result.value);
        }};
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
    if (typeof host.systemStatus === 'function') {
        device.system = device.system || {};
        device.system.status = function () {
            if (arguments.length) return fail('invalid_argument', 'system.status takes no arguments');
            var admission = requireCapabilities(['system.status']);
            return admission.ok ? host.systemStatus([]) : admission;
        };
    }
    if (typeof host.settingsRead === 'function') {
        device.settings = {
            read: function () {
                if (arguments.length) return fail('invalid_argument', 'settings.read takes no arguments');
                var admission = requireCapabilities(['settings.read']);
                return admission.ok ? host.settingsRead([]) : admission;
            }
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
    if (typeof host.appOpen === 'function') {
        device.app = device.app || {};
        device.app.open = function (options) {
            if (arguments.length !== 1)
                return {ok:false,code:'invalid_argument',error:'app.open requires one options record',retryable:false,effect:'none'};
            var plan=prepare.appOpen(options);
            if (!plan.ok) return plan;
            var admission=requireCapabilities(['app.open']);
            if (!admission.ok)
                return {ok:false,code:admission.code,error:admission.error,retryable:false,effect:'none'};
            return host.appOpen(plan.value);
        };
    }
    if (typeof host.appCanHandleURL === 'function') {
        device.app = device.app || {};
        device.app.canHandleURL = function (reference) {
            if(arguments.length!==1)return fail('invalid_argument','app.canHandleURL requires one scheme-only reference');
            var plan=prepare.appCanHandleURL(reference);
            if(!plan.ok)return plan;
            var admission=requireCapabilities(['app.canHandleURL']);
            if(!admission.ok)return admission;
            if(info.manifest.requiredCapabilities.indexOf('app.canHandleURL')<0&&info.manifest.optionalCapabilities.indexOf('app.canHandleURL')<0)
                return fail('permission_denied','Scheme observation capability must be declared');
            return host.appCanHandleURL(plan.value);
        };
    }
    if (typeof host.appFrontmost === 'function') {
        device.app = device.app || {};
        device.app.frontmost = function () {
            if (arguments.length) return fail('invalid_argument', 'app.frontmost takes no arguments');
            var admission = requireCapabilities(['app.frontmost']);
            return admission.ok ? host.appFrontmost([]) : admission;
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
    if (typeof host.storageRead === 'function') {
        device.storage = {};
        [{name: 'readText', id: 80}, {name: 'readJSON', id: 82}, {name: 'exists', id: 85}, {name: 'stat', id: 88}, {name: 'sha256', id: 94}].forEach(function (operation) {
            device.storage[operation.name] = function (path) {
                if (arguments.length !== 1) return fail('invalid_argument', 'storage requires exactly one relative path');
                var prepared = prepare.storagePath(path);
                if (!prepared.ok) return prepared;
                var admission = requireCapabilities(['storage.' + operation.name]);
                if(!admission.ok)return admission;
                if(operation.name==='stat'&&info.manifest.requiredCapabilities.indexOf('storage.stat')<0&&info.manifest.optionalCapabilities.indexOf('storage.stat')<0)
                    return fail('permission_denied','Storage metadata capability must be declared');
                if(operation.name==='sha256'&&info.manifest.requiredCapabilities.indexOf('storage.sha256')<0&&info.manifest.optionalCapabilities.indexOf('storage.sha256')<0)
                    return fail('permission_denied','Storage digest capability must be declared');
                return host.storageRead(operation.id,prepared.value);
            };
        });
    }
    if (typeof host.storageList === 'function') {
        device.storage = device.storage || {};
        device.storage.list = function(options) {
            if(arguments.length!==1)return fail('invalid_argument','storage.list requires one directory options record');
            var prepared=prepare.storageList(options);
            if(!prepared.ok)return prepared;
            var admission=requireCapabilities(['storage.list']);
            if(!admission.ok)return admission;
            if(info.manifest.requiredCapabilities.indexOf('storage.list')<0&&info.manifest.optionalCapabilities.indexOf('storage.list')<0)
                return fail('permission_denied','Storage listing capability must be declared');
            return host.storageList(prepared.value);
        };
    }
    if (typeof host.storageCreate === 'function') {
        device.storage = device.storage || {};
        [{name: 'writeText', id: 81, prepareValue: prepare.storageText},
         {name: 'writeJSON', id: 83, prepareValue: prepare.storageJSON}].forEach(function (operation) {
            device.storage[operation.name] = function (path, value) {
                if (arguments.length !== 2) return fail('invalid_argument', 'storage write requires a path and value');
                var validated = prepare.storagePath(path);
                if (!validated.ok) return validated;
                var capability = 'storage.' + operation.name;
                // Manifest declaration is a required intent, not a privilege grant.
                if (info.manifest.requiredCapabilities.indexOf(capability) < 0 &&
                    info.manifest.optionalCapabilities.indexOf(capability) < 0)
                    return fail('permission_denied', 'Storage write capability must be declared');
                var admission = requireCapabilities([capability]);
                if (!admission.ok) return admission;
                var payload = operation.prepareValue(value);
                if (!payload.ok) return payload;
                return host.storageCreate(operation.id, validated.value, payload.value);
            };
        });
    }
    // Only these lexical closures can present a run-local native token.
    if (typeof host.storageOpen === 'function' && typeof host.storageFileCall === 'function') {
        device.storage = device.storage || {};
        var freezeHandle = Object.freeze;
        function fileHandle(token, mode) {
            function invoke(name, args, cleanup) {
                if (!cleanup) {
                    var admission = requireCapabilities(['storage.open']);
                    if (!admission.ok) return admission;
                }
                return host.storageFileCall(token, name, args);
            }
            function read(name, count, provided) {
                if (!provided) count = 524288;
                if (typeof count !== 'number' || !isFinite(count) || Math.floor(count) !== count || count < 0 || count > 524288)
                    return fail('invalid_argument', 'File byte count must be an integer from 0 to 524288');
                return invoke(name, [count], false);
            }
            return freezeHandle({
                mode: mode,
                readText: function (bytes) {
                    return arguments.length <= 1 ? read('readText', bytes, arguments.length) : fail('invalid_argument', 'Too many arguments');
                },
                readBase64: function (bytes) {
                    return arguments.length <= 1 ? read('readBase64', bytes, arguments.length) : fail('invalid_argument', 'Too many arguments');
                },
                readAtBase64: function(offset,count) {
                    if(arguments.length!==2)return fail('invalid_argument','readAtBase64 requires offset and count');
                    var prepared=prepare.fileReadAtBase64(offset,count);
                    if(!prepared.ok)return prepared;
                    var admission=requireCapabilities(['storage.open','file.readAtBase64']);
                    if(!admission.ok)return admission;
                    for(var i=0,names=['storage.open','file.readAtBase64'];i<names.length;++i)
                        if(info.manifest.requiredCapabilities.indexOf(names[i])<0&&info.manifest.optionalCapabilities.indexOf(names[i])<0)
                            return fail('permission_denied','Positional read and storage.open capabilities must be declared');
                    return host.storageFileCall(token,'readAtBase64',prepared.value);
                },
                readLine: function () {
                    return arguments.length ? fail('invalid_argument', 'readLine takes no arguments') : invoke('readLine', [], false);
                },
                seek: function (whence, offset) {
                    if (arguments.length !== 2 || (whence !== 'set' && whence !== 'cur' && whence !== 'end') ||
                        typeof offset !== 'number' || !isFinite(offset) || Math.floor(offset) !== offset || Math.abs(offset) > 9007199254740991)
                        return fail('invalid_argument', 'seek requires set/cur/end and a safe integer offset');
                    return invoke('seek', [whence, offset], false);
                },
                tell: function () {
                    return arguments.length ? fail('invalid_argument', 'tell takes no arguments') : invoke('tell', [], false);
                },
                stat: function () {
                    if(arguments.length)return fail('invalid_argument','stat takes no arguments');
                    var admission=requireCapabilities(['storage.open','file.stat']);
                    if(!admission.ok)return admission;
                    if(info.manifest.requiredCapabilities.indexOf('file.stat')<0&&info.manifest.optionalCapabilities.indexOf('file.stat')<0)
                        return fail('permission_denied','File metadata capability must be declared');
                    return host.storageFileCall(token,'stat',[]);
                },
                close: function () {
                    return arguments.length ? fail('invalid_argument', 'close takes no arguments') : invoke('close', [], true);
                }
            });
        }
        device.storage.open = function (path, mode) {
            if (arguments.length < 1 || arguments.length > 2)
                return fail('invalid_argument', 'storage.open requires a path and optional read-only mode');
            var prepared = prepare.storagePath(path);
            if (!prepared.ok) return prepared;
            if (arguments.length === 1) mode = 'r';
            if (typeof mode !== 'string') return fail('invalid_argument', 'Expected a primitive file mode');
            if (mode !== 'r' && mode !== 'rb')
                return fail('unsupported', 'Only read-only r/rb mode is implemented');
            var admission = requireCapabilities(['storage.open']);
            if (!admission.ok) return admission;
            var result = host.storageOpen(prepared.value, mode);
            return result.ok ? ok(fileHandle(result.value.token, mode)) : result;
        };
    }
    if (typeof host.feedbackToast === 'function') {
        device.feedback = {toast: function (options) {
            if (arguments.length !== 1)
                return {ok: false, code: 'invalid_argument', error: 'feedback.toast requires one options record', retryable: false, effect: 'none'};
            var plan = prepare.feedbackToast(options);
            if (!plan.ok) return plan;
            var admission = requireCapabilities(['feedback.toast']);
            if (!admission.ok)
                return {ok: false, code: admission.code, error: admission.error, retryable: false, effect: 'none'};
            return host.feedbackToast(plan.value);
        }};
    }
    if (typeof host.feedbackAlert === 'function') {
        device.feedback = device.feedback || {};
        device.feedback.alert = function (options) {
            if (arguments.length !== 1)
                return {ok: false, code: 'invalid_argument', error: 'feedback.alert requires one options record', retryable: false, effect: 'none'};
            var plan = prepare.feedbackAlert(options);
            if (!plan.ok) return plan;
            var admission = requireCapabilities(['feedback.alert']);
            if (!admission.ok)
                return {ok: false, code: admission.code, error: admission.error, retryable: false, effect: 'none'};
            return host.feedbackAlert(plan.value);
        };
    }
    if (typeof host.feedbackDialog === 'function') {
        device.feedback = device.feedback || {};
        device.feedback.dialog = function (options) {
            if (arguments.length !== 1)
                return {ok: false, code: 'invalid_argument', error: 'feedback.dialog requires one options record', retryable: false, effect: 'none'};
            var plan = prepare.feedbackDialog(options);
            if (!plan.ok) return plan;
            var admission = requireCapabilities(['feedback.dialog']);
            if (!admission.ok)
                return {ok: false, code: admission.code, error: admission.error, retryable: false, effect: 'none'};
            return host.feedbackDialog(plan.value);
        };
    }
    // Canonical target-scoped UI methods; no per-app literal or fallback.
    if(typeof host.uiBatch==='function'){
        var methods=['snapshot','find','at','tap'];
        methods.forEach(function(kind){
            var name='ui.'+kind, feature=capabilities.features[name];
            if(!feature||!feature.apiAvailable||!feature.backendAvailable||
                !feature.readiness||feature.readiness.productionGateOpen!==true)return;
            device.ui=device.ui||{};
            device.ui[kind]=function(bundle,options){
                if(arguments.length!==(kind==='snapshot'?1:2))return fail('invalid_argument','Expected target bundle and required UI arguments');
                var target=prepare.bundleId(bundle);
                if(!target.ok||target.value==='com.apple.springboard')return fail('invalid_argument','Expected ordinary target app');
                if(!Array.isArray(info.manifest.uiTargets)||info.manifest.uiTargets.indexOf(target.value)<0)
                    return fail('permission_denied','Target is not declared in uiTargets');
                var plan=kind==='snapshot'?ok(null):kind==='at'?prepare.uiPoint(options):prepare.uiSelector(options);
                if(!plan.ok)return plan;
                var names=['runtime.capabilities','app.frontmost','app.state',name];
                if(kind==='tap')names.push('ui.find','touch.tap');
                for(var i=0;i<names.length;++i)
                    if(info.manifest.requiredCapabilities.indexOf(names[i])<0&&info.manifest.optionalCapabilities.indexOf(names[i])<0)
                        return fail('permission_denied','Explicit UI capabilities required');
                var admission=requireCapabilities(names);
                return admission.ok?host.uiBatch(kind,target.value,plan.value,0):admission;
            };
        });
    }
    if (typeof waitFactory === 'function' && typeof host.waitClock === 'function' && typeof host.sleep === 'function') {
        device.wait = waitFactory(host, prepare, requireCapabilities, device, imageGet);
        if(device.wait.visual){device.visual=device.wait.visual;delete device.wait.visual;}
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
