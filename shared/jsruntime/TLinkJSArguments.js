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
        if (!fields(value, ['x', 'y', 'space']) || (Object.getOwnPropertySymbols && Object.getOwnPropertySymbols(value).length) ||
            !own.call(value, 'x') || !own.call(value, 'y') || !own.call(value, 'space')) return false;
        if (!finite(value.x, 0, 2147483647) || !finite(value.y, 0, 2147483647)) return false;
        if (value.space === 'normalized') return value.x < 1 && value.y < 1;
        if (value.space === 'ui-points') return true;
        return ['touch-pixels', 'native-pixels', 'render-pixels', 'frame-pixels'].indexOf(value.space) >= 0 &&
            Math.floor(value.x) === value.x && Math.floor(value.y) === value.y;
    }
    function touch(kind, input) {
        var out, allowed, duration, i;
        if (kind === 'tap' || kind === 'longPress') {
            allowed = ['x', 'y', 'durationMs', 'space'];
            if (!fields(input, allowed) || !own.call(input, 'x') || !own.call(input, 'y') || !point({x: input.x, y: input.y,
                space: own.call(input, 'space') ? input.space : undefined})) return invalid('Explicit touch space required');
            duration = own.call(input, 'durationMs') ? input.durationMs : (kind === 'tap' ? 50 : undefined);
            if (!integer(duration, 1, 60000)) return invalid('durationMs must be an integer from 1 to 60000');
            out = {type: kind, x: input.x, y: input.y, durationMs: duration, space: input.space};
        } else if (kind === 'swipe') {
            if (!fields(input, ['from', 'to', 'durationMs']) || !own.call(input, 'from') || !own.call(input, 'to') ||
                !own.call(input, 'durationMs') || !point(input.from) || !point(input.to) ||
                !integer(input.durationMs, 1, 60000)) return invalid('Swipe requires from, to and durationMs');
            out = {type: kind, from: {x: input.from.x, y: input.from.y, space: input.from.space},
                to: {x: input.to.x, y: input.to.y, space: input.to.space}, durationMs: input.durationMs};
        } else if (kind === 'gesture') {
            if (!fields(input, ['points', 'durationMs', 'finger']) || !own.call(input, 'points') || !own.call(input, 'durationMs') || !Array.isArray(input.points) ||
                input.points.length < 2 || input.points.length > 512 || !integer(input.durationMs, 1, 60000) ||
                (own.call(input, 'finger') && !integer(input.finger, 0, 9))) return invalid('Invalid gesture');
            out = {type: kind, points: [], durationMs: input.durationMs,
                finger: own.call(input, 'finger') ? input.finger : 0};
            for (i = 0; i < input.points.length; ++i) {
                var position = input.points[i];
                if (!point(position)) return invalid('Invalid gesture point');
                out.points.push({x: position.x, y: position.y, space: position.space});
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
    function frameCapture(options) {
        options = options === undefined ? {} : options;
        if (!fields(options, ['format', 'ttlMs']) || (Object.getOwnPropertySymbols && Object.getOwnPropertySymbols(options).length)) return invalid('Unknown capture option');
        var formatField = Object.getOwnPropertyDescriptor(options, 'format'), ttlField = Object.getOwnPropertyDescriptor(options, 'ttlMs');
        if ((formatField && !own.call(formatField, 'value')) || (ttlField && !own.call(ttlField, 'value'))) return invalid('Capture options must be data');
        var format = formatField ? formatField.value : 'native';
        var ttl = ttlField ? ttlField.value : 1000;
        if (format !== 'native' || !integer(ttl, 1, 5000)) return invalid('Capture requires native format and integer ttlMs from 1 to 5000');
        return {ok: true, code: 'ok', value: {format: format, ttlMs: ttl}};
    }
    function framePoint(value) {
        if (value === null || typeof value !== 'object' || jsonArray(value) || (jsonSymbols && jsonSymbols(value).length)) return null;
        var keys = jsonNames(value), x, y, space = 'frame-pixels';
        if (keys.length < 2 || keys.length > 3) return null;
        for (var i = 0; i < keys.length; ++i) {
            var key = keys[i], field = jsonDescriptor(value, key);
            if (!field || !jsonOwn(field, 'value') || !field.enumerable) return null;
            if (key === 'x') x = field.value;
            else if (key === 'y') y = field.value;
            else if (key === 'space') space = field.value;
            else return null;
        }
        if (space !== 'frame-pixels' || typeof x !== 'number' || typeof y !== 'number' ||
            !jsonFinite(x) || !jsonFinite(y) || frameFloor(x) !== x || frameFloor(y) !== y ||
            x < 0 || y < 0 || x > 2147483647 || y > 2147483647) return null;
        return {x: x, y: y};
    }
    function framePick(value, many) {
        if (!many) {
            var one = framePoint(value);
            return one ? {ok: true, code: 'ok', value: [one]} : invalid('Expected an integer frame-pixel point');
        }
        if (!jsonArray(value) || (jsonSymbols && jsonSymbols(value).length)) return invalid('Expected dense frame point array');
        var length = jsonDescriptor(value, 'length');
        if (!length || !jsonOwn(length, 'value') || length.value < 1 || length.value > 512 || jsonNames(value).length !== length.value + 1)
            return invalid('Expected 1..512 dense frame points');
        var prepared = [];
        for (var i = 0; i < length.value; ++i) {
            var descriptor = jsonDescriptor(value, jsonIndexString(i));
            if (!descriptor || !jsonOwn(descriptor, 'value') || !descriptor.enumerable) return invalid('Expected own data frame points');
            var point = framePoint(descriptor.value);
            if (!point) return invalid('Expected integer frame-pixel points');
            frameDefine(prepared, jsonIndexString(i), {value: point, enumerable: true, writable: true, configurable: true});
        }
        return {ok: true, code: 'ok', value: prepared};
    }
    function frameData(value, allowed) {
        if (value === null || typeof value !== 'object' || jsonArray(value) || (jsonSymbols && jsonSymbols(value).length)) return null;
        var keys = jsonNames(value), result = {};
        if (keys.length > allowed.length) return null;
        for (var i = 0; i < keys.length; ++i) {
            var key = keys[i], field = jsonDescriptor(value, key);
            if (jsonIndex(allowed, key) < 0 || !field || !jsonOwn(field, 'value') || !field.enumerable) return null;
            frameDefine(result, key, {value: field.value, enumerable: true, configurable: true, writable: true});
        }
        return result;
    }
    function scanInteger(value, min, max) {
        return typeof value === 'number' && jsonFinite(value) && frameFloor(value) === value && value >= min && value <= max;
    }
    function frameField(value, key, fallback) { var field = jsonDescriptor(value, key); return field ? field.value : fallback; }
    function frameRGB(value) {
        return value && scanInteger(frameField(value, 'red'), 0, 255) && scanInteger(frameField(value, 'green'), 0, 255) &&
            scanInteger(frameField(value, 'blue'), 0, 255) ? {red: value.red, green: value.green, blue: value.blue} : null;
    }
    function frameFind(options) {
        var input = frameData(options, ['region', 'color', 'tolerance', 'step']);
        if (!input) return invalid('Expected findColor data options');
        var r = frameData(frameField(input, 'region'), ['x', 'y', 'width', 'height', 'space']);
        var c = frameRGB(frameData(frameField(input, 'color'), ['red', 'green', 'blue']));
        var tolerance = frameField(input, 'tolerance', 0), step = frameField(input, 'step', 1);
        if (!r || !c || frameField(r, 'space', 'frame-pixels') !== 'frame-pixels' ||
            !scanInteger(frameField(r, 'x'), 0, 2147483647) || !scanInteger(frameField(r, 'y'), 0, 2147483647) ||
            !scanInteger(frameField(r, 'width'), 1, 2147483647) || !scanInteger(frameField(r, 'height'), 1, 2147483647) ||
            !scanInteger(tolerance, 0, 255) || !scanInteger(step, 1, 1024)) return invalid('Expected integer frame-pixel region, RGB, tolerance and step');
        return {ok: true, code: 'ok', value: {region: {x: r.x, y: r.y, width: r.width, height: r.height}, color: c, tolerance: tolerance, step: step}};
    }
    function frameIsColors(value, tolerance, provided) {
        if (!provided) tolerance = 0;
        if (!scanInteger(tolerance, 0, 255) || !jsonArray(value) || (jsonSymbols && jsonSymbols(value).length)) return invalid('Expected dense color points and integer tolerance');
        var length = jsonDescriptor(value, 'length');
        if (!length || !jsonOwn(length, 'value') || length.value < 1 || length.value > 512 || jsonNames(value).length !== length.value + 1)
            return invalid('Expected 1..512 dense color points');
        var points = [];
        for (var i = 0; i < length.value; ++i) {
            var item = jsonDescriptor(value, jsonIndexString(i));
            if (!item || !jsonOwn(item, 'value') || !item.enumerable) return invalid('Expected own color-point data');
            var p = frameData(item.value, ['x', 'y', 'space', 'red', 'green', 'blue']);
            var rgb = frameRGB(p);
            if (!p || !rgb || frameField(p, 'space', 'frame-pixels') !== 'frame-pixels' ||
                !scanInteger(frameField(p, 'x'), 0, 2147483647) || !scanInteger(frameField(p, 'y'), 0, 2147483647)) return invalid('Expected integer frame-pixel RGB points');
            var row = {x: p.x, y: p.y, red: rgb.red, green: rgb.green, blue: rgb.blue};
            frameDefine(points, jsonIndexString(i), {value: row, enumerable: true, configurable: true, writable: true});
        }
        return {ok: true, code: 'ok', value: {points: points, tolerance: tolerance}};
    }
    function frameMulti(options) {
        var input = frameData(options, ['region', 'points', 'tolerance', 'step']);
        if (!input) return invalid('Expected multi-color data options');
        var raw = frameField(input, 'points');
        if (!jsonArray(raw) || (jsonSymbols && jsonSymbols(raw).length)) return invalid('Expected dense offset-color array');
        var length = jsonDescriptor(raw, 'length');
        if (!length || length.value < 1 || length.value > 512 || jsonNames(raw).length !== length.value + 1) return invalid('Expected 1..512 offset colors');
        var points = [];
        for (var i = 0; i < length.value; ++i) {
            var descriptor = jsonDescriptor(raw, jsonIndexString(i));
            if (!descriptor || !jsonOwn(descriptor, 'value') || !descriptor.enumerable) return invalid('Expected own offset-color data');
            var p = frameData(descriptor.value, ['dx', 'dy', 'red', 'green', 'blue']), rgb = frameRGB(p);
            if (!p || !rgb || !scanInteger(frameField(p, 'dx'), -2147483647, 2147483647) ||
                !scanInteger(frameField(p, 'dy'), -2147483647, 2147483647) || (i === 0 && (p.dx !== 0 || p.dy !== 0)))
                return invalid('Expected integer offsets and first color at (0,0)');
            frameDefine(points, jsonIndexString(i), {value: {dx: p.dx, dy: p.dy, red: rgb.red, green: rgb.green, blue: rgb.blue}, enumerable: true, configurable: true, writable: true});
        }
        var anchor = frameFind({region: frameField(input, 'region'), color: frameRGB(points[0]),
            tolerance: frameField(input, 'tolerance', 0), step: frameField(input, 'step', 1)});
        return anchor.ok ? {ok: true, code: 'ok', value: {region: anchor.value.region, points: points, tolerance: anchor.value.tolerance, step: anchor.value.step}} : anchor;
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
            if (!part.length || part === '.' || part === '..' || part.toLowerCase().indexOf('.ptios-sdk-stage-') === 0)
                return invalid('Invalid or reserved storage path component');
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
    // Capture primitive/descriptor operations before running user modules.
    var jsonNames = Object.getOwnPropertyNames, jsonDescriptor = Object.getOwnPropertyDescriptor;
    var jsonPrototype = Object.getPrototypeOf, jsonPlain = Object.prototype, jsonArray = Array.isArray;
    var jsonSymbols = Object.getOwnPropertySymbols, jsonStringify = JSON.stringify;
    var jsonOwn = Function.prototype.call.bind(Object.prototype.hasOwnProperty);
    var jsonIndex = Function.prototype.call.bind(Array.prototype.indexOf);
    var jsonJoin = Function.prototype.call.bind(Array.prototype.join);
    var jsonFinite = isFinite, jsonIndexString = String;
    var frameFloor = Math.floor, frameDefine = Object.defineProperty;
    var storageMax = 524288, jsonMaxNodes = 65536;
    function outputLimit(message) {
        return {ok: false, code: 'output_limit', error: message, retryable: false};
    }
    // UTF-8 size without coercion/lossy encoding or unbounded intermediate arrays.
    function utf8Size(value, limit) {
        if (typeof value !== 'string') return -1;
        if (value.length > limit) return -2;
        var bytes = 0;
        for (var i = 0; i < value.length; ++i) {
            var c = value.charCodeAt(i);
            if (c >= 0xd800 && c <= 0xdbff) {
                var low = value.charCodeAt(++i);
                if (!(low >= 0xdc00 && low <= 0xdfff)) return -1;
                bytes += 4;
            } else if (c >= 0xdc00 && c <= 0xdfff) return -1;
            else bytes += c < 0x80 ? 1 : c < 0x800 ? 2 : 3;
            if (bytes > limit) return -2;
        }
        return bytes;
    }
    function storageText(value) {
        var bytes = utf8Size(value, storageMax);
        if (bytes === -2) return outputLimit('UTF-8 storage text exceeds 512KiB');
        if (bytes < 0) return invalid('Expected a primitive valid Unicode string');
        return {ok: true, code: 'ok', value: value};
    }
    function storageJSON(value) {
        // Serialize only primitive values and own enumerable data descriptors.
        // Never pass caller objects to JSON.stringify (getters/toJSON/coercions).
        var chunks = [], ancestors = [], bytes = 0, nodes = 0, failure = null;
        function reject(message, limit) {
            if (!failure) failure = limit ? outputLimit(message) : invalid(message);
            return false;
        }
        function emit(text) {
            var size = utf8Size(text, storageMax - bytes);
            if (size < 0) return reject('Encoded storage JSON exceeds 512KiB', size === -2);
            bytes += size; chunks[chunks.length] = text;
            return true;
        }
        function string(value) {
            var size = utf8Size(value, storageMax);
            if (size < 0) return reject('Invalid or oversized JSON string', size === -2);
            return emit(jsonStringify(value));
        }
        function write(value, depth) {
            if (++nodes > jsonMaxNodes) return reject('Storage JSON exceeds node limit', true);
            if (value === null) return emit('null');
            var type = typeof value;
            if (type === 'boolean') return emit(value ? 'true' : 'false');
            if (type === 'string') return string(value);
            if (type === 'number') return jsonFinite(value) ? emit(jsonStringify(value)) : reject('JSON number must be finite');
            if (type !== 'object') return reject('Unsupported JSON value');
            if (depth >= 64) return reject('Storage JSON exceeds nesting limit 64', true);
            if (jsonIndex(ancestors, value) >= 0) return reject('Cyclic storage JSON');
            if (jsonSymbols && jsonSymbols(value).length) return reject('JSON symbols are unsupported');
            var array = jsonArray(value), prototype = jsonPrototype(value);
            if (!array && prototype !== null && prototype !== jsonPlain) return reject('JSON object must be plain data');
            ancestors[ancestors.length] = value;
            try {
                var length = 0, keys;
                if (array) {
                    var size = jsonDescriptor(value, 'length');
                    if (!size || !jsonOwn(size, 'value') || size.value > jsonMaxNodes) return reject('JSON array exceeds node limit', true);
                    length = size.value;
                    keys = jsonNames(value);
                    if (keys.length !== length + 1) return reject('JSON array must be dense without extra fields');
                } else {
                    keys = jsonNames(value);
                    length = keys.length;
                    if (length > jsonMaxNodes) return reject('JSON object exceeds node limit', true);
                }
                if (!emit(array ? '[' : '{')) return false;
                for (var i = 0; i < length; ++i) {
                    var key = array ? jsonIndexString(i) : keys[i], property = jsonDescriptor(value, key);
                    if (!property || !jsonOwn(property, 'value') || !property.enumerable)
                        return reject('JSON requires own enumerable data fields');
                    if (i && !emit(',')) return false;
                    if (!array && (!string(key) || !emit(':'))) return false;
                    if (!write(property.value, depth + 1)) return false;
                }
                return emit(array ? ']' : '}');
            } finally { --ancestors.length; }
        }
        if (!write(value, 0)) return failure;
        return {ok: true, code: 'ok', value: jsonJoin(chunks, '')};
    }
    // The host captures this object privately; it is not an SDK global.
    var api = {touch: touch, batch: batch, milliseconds: milliseconds, wait: wait, frameCapture: frameCapture, framePick: framePick, frameFind: frameFind, frameIsColors: frameIsColors, appRunning: appRunning, appList: appList, bundleId: bundleId, storagePath: storagePath, storageText: storageText, storageJSON: storageJSON};
    api.frameMulti = frameMulti;
    api.appCanHandleURL = function (reference) {
        // Scheme reference only: no payload, URL launch, custom scheme probing or coercion.
        if(typeof reference!=='string'||reference.length<2||reference.length>33||
            !ocrTest(/^[A-Za-z][A-Za-z0-9+.-]{0,31}:$/,reference)||ocrCode(reference,reference.length-1)!==58)
            return invalid('Expected one scheme-only reference ending in colon');
        if(jsonIndex(['http:','https:','mailto:','tel:','sms:'],reference)<0)
            return {ok:false,code:'unsupported',error:'Only fixed standard scheme references are supported',retryable:false};
        return {ok:true,code:'ok',value:{reference:reference}};
    };
    api.storageList = function(options) {
        var input;
        try { input=frameData(options,['path','limit']); } catch (_) { return invalid('Invalid directory options record'); }
        if(!input||!jsonOwn(input,'path')||!jsonOwn(input,'limit')||typeof input.path!=='string'||!scanInteger(input.limit,1,128))
            return invalid('Expected directory path and integer limit 1..128');
        // Empty string denotes only the admitted storage root, not a generic path alias.
        var path=input.path===''?{ok:true,value:''}:storagePath(input.path);
        if(!path.ok)return path;
        return {ok:true,code:'ok',value:{path:path.value,limit:input.limit}};
    };
    api.fileReadAtBase64 = function(offset,count) {
        if(!scanInteger(offset,0,9007199254740991)||!scanInteger(count,0,524288)||offset>9007199254740991-count)
            return invalid('Expected safe nonnegative offset and count 0..524288');
        return {ok:true,code:'ok',value:[offset,count]};
    };
    api.waitApp = function (options) {
        var input=frameData(options===undefined?{}:options,['state','timeoutMs','intervalMs']);
        if (!input) return invalid('Expected data-only app wait options');
        var state=frameField(input,'state','running'),timeout=frameField(input,'timeoutMs',5000),interval=frameField(input,'intervalMs',100);
        if ((state!=='running'&&state!=='foreground')||!scanInteger(timeout,0,300000)||!scanInteger(interval,1,60000))
            return invalid('Invalid app wait state or timing');
        return {ok:true,code:'ok',value:{state:state,timeoutMs:timeout,intervalMs:interval}};
    };
    api.waitImageTiming = function (options) {
        var input=frameData(options===undefined?{}:options, ['timeoutMs','intervalMs']);
        if (!input) return invalid('Expected data-only wait timing');
        var timeout=frameField(input,'timeoutMs',5000), interval=frameField(input,'intervalMs',100);
        if (!scanInteger(timeout,0,300000)||!scanInteger(interval,1,60000)) return invalid('Invalid wait timing');
        return {ok:true,code:'ok',value:{timeoutMs:timeout,intervalMs:interval}};
    };
    api.frameCrop = function (value) {
        var region = frameData(value, ['x', 'y', 'width', 'height', 'space']);
        if (!region || frameField(region, 'space', 'frame-pixels') !== 'frame-pixels' ||
            !scanInteger(frameField(region, 'x'), 0, 2147483647) || !scanInteger(frameField(region, 'y'), 0, 2147483647) ||
            !scanInteger(frameField(region, 'width'), 1, 2147483647) || !scanInteger(frameField(region, 'height'), 1, 2147483647))
            return invalid('Expected integer crop rectangle in frame pixels');
        return {ok: true, code: 'ok', value: {x: region.x, y: region.y, width: region.width, height: region.height}};
    };
    var ocrSplit = Function.prototype.call.bind(String.prototype.split);
    var ocrTest = Function.prototype.call.bind(RegExp.prototype.test);
    var ocrCode = Function.prototype.call.bind(String.prototype.charCodeAt);
    function ocrLanguage(value) {
        if (typeof value !== 'string' || value.length < 2 || value.length > 50) return false;
        var parts = ocrSplit(value, '+');
        if (parts.length < 1 || parts.length > 3) return false;
        for (var i = 0; i < parts.length; ++i) {
            if (!ocrTest(/^[a-z][a-z0-9_]{1,15}$/, parts[i]) || ocrTest(/[^a-z0-9_]/, parts[i]) || jsonIndex(parts, parts[i]) !== i) return false;
        }
        return true;
    }
    function ocrString(value, limit, allowEmpty) {
        if (typeof value !== 'string' || value.length > limit || (!allowEmpty && !value.length)) return false;
        var bytes = 0;
        for (var i = 0; i < value.length; ++i) {
            var c = ocrCode(value,i);
            if (c === 0) return false;
            if (c >= 0xd800 && c <= 0xdbff) {
                var low = ocrCode(value,++i);
                if (!(low >= 0xdc00 && low <= 0xdfff)) return false;
                bytes += 4;
            } else if (c >= 0xdc00 && c <= 0xdfff) return false;
            else bytes += c < 0x80 ? 1 : c < 0x800 ? 2 : 3;
            if (bytes > limit) return false;
        }
        return true;
    }
    function ocrWhitelist(value) { return ocrString(value,256,true); }
    api.frameOCR = function (options) {
        var input = frameData(options, ['region','language','psm','scaleUp','thresholdMode','whitelist']);
        if (!input) return invalid('Expected data-only OCR options');
        var region = api.frameCrop(frameField(input, 'region'));
        if (!region.ok) return region;
        var language=frameField(input,'language','eng'), whitelist=frameField(input,'whitelist','');
        var psm=frameField(input,'psm',7), scale=frameField(input,'scaleUp',2), threshold=frameField(input,'thresholdMode',0);
        if (!ocrLanguage(language) || !ocrWhitelist(whitelist) || !scanInteger(psm,6,8) ||
            !scanInteger(scale,1,4) || !scanInteger(threshold,0,2) || region.value.width > 4000000 / scale / scale / region.value.height)
            return invalid('Invalid OCR language, whitelist, options or scaled region');
        return {ok:true,code:'ok',value:{region:region.value,language:language,psm:psm,scaleUp:scale,thresholdMode:threshold,whitelist:whitelist}};
    };
    api.screenDescribe = function (options) {
        var input=frameData(options===undefined?{}:options,['timeoutMs','maxOutputBytes','ocr','ocrTimeoutMs','foreground']);
        if (!input) return invalid('Expected data-only screen description options');
        var timeout=frameField(input,'timeoutMs',3000), output=frameField(input,'maxOutputBytes',65536);
        var raw=frameField(input,'ocr',null), ocrTimeout=frameField(input,'ocrTimeoutMs',1500), ocr=null;
        var foreground=frameField(input,'foreground',false);
        if (typeof foreground!=='boolean'||!scanInteger(timeout,50,4000)||!scanInteger(output,8192,65536)||!scanInteger(ocrTimeout,25,3000)||
            (raw===null&&jsonDescriptor(input,'ocrTimeoutMs'))) return invalid('Invalid description or optional OCR deadline/output bound');
        if (raw!==null) {
            var prepared=api.frameOCR(raw);if (!prepared.ok) return prepared;
            var r=prepared.value.region;
            if (r.x>=8192||r.y>=8192||r.width>8192-r.x||r.height>8192-r.y||(r.x+r.width)*(r.y+r.height)>16777216)
                return invalid('OCR ROI cannot fit a supported native frame');
            ocr=prepared.value;
        }
        // Keep the no-context native options byte-shape; only opt in when true.
        if (foreground) return {ok:true,code:'ok',value:{timeoutMs:timeout,maxOutputBytes:output,ocr:ocr,ocrTimeoutMs:ocrTimeout,foreground:true}};
        return {ok:true,code:'ok',value:{timeoutMs:timeout,maxOutputBytes:output,ocr:ocr,ocrTimeoutMs:ocrTimeout}};
    };
    // Toast is a bounded text-only effect. Validate Unicode scalars without coercion.
    api.feedbackToast = function (options) {
        function reject(message) {
            return {ok: false, code: 'invalid_argument', error: message, retryable: false, effect: 'none'};
        }
        var input;
        try { input = frameData(options, ['text', 'style', 'placement', 'durationMs', 'fontSize']); }
        catch (e) { return reject('Expected data-only toast options'); }
        if (!input) return reject('Expected data-only toast options');
        var text = frameField(input, 'text'), style = frameField(input, 'style', 'message'),
            placement = frameField(input, 'placement', 'top'), duration = frameField(input, 'durationMs', 2000),
            font = frameField(input, 'fontSize', 0);
        if (typeof text !== 'string' || !text.length || text.length > 256)
            return reject('Toast text must contain 1..128 Unicode scalars and at most 512 UTF-8 bytes');
        var bytes = 0, scalars = 0;
        for (var i = 0; i < text.length; ++i) {
            var c = ocrCode(text, i);
            if (c < 0x20 || (c >= 0x7f && c <= 0x9f)) return reject('Toast text contains a control character');
            if (c >= 0xd800 && c <= 0xdbff) {
                var low = ocrCode(text, ++i);
                if (!(low >= 0xdc00 && low <= 0xdfff)) return reject('Toast text contains an unpaired surrogate');
                bytes += 4;
            } else if (c >= 0xdc00 && c <= 0xdfff) return reject('Toast text contains an unpaired surrogate');
            else bytes += c < 0x80 ? 1 : c < 0x800 ? 2 : 3;
            if (++scalars > 128 || bytes > 512)
                return reject('Toast text must contain 1..128 Unicode scalars and at most 512 UTF-8 bytes');
        }
        if (jsonIndex(['message', 'success', 'warning', 'error'], style) < 0 ||
            jsonIndex(['top', 'bottom'], placement) < 0 || !scanInteger(duration, 250, 5000) ||
            (font !== 0 && !scanInteger(font, 12, 32)))
            return reject('Invalid toast style, placement, durationMs or fontSize');
        return {ok: true, code: 'ok', value: {text: text, style: style, placement: placement, durationMs: duration, fontSize: font}};
    };
    // Modal feedback uses strict text and dense own data choices. The native host
    // owns the fixed cancel action and supplies only a zero-based choice index.
    function modalText(text, maxScalars, maxBytes) {
        if (typeof text !== 'string' || !text.length || text.length > 2 * maxScalars) return false;
        var bytes = 0, scalars = 0;
        for (var i = 0; i < text.length; ++i) {
            var c = ocrCode(text, i);
            if (c < 0x20 || (c >= 0x7f && c <= 0x9f) || c === 0x061c || c === 0x200e || c === 0x200f ||
                (c >= 0x202a && c <= 0x202e) || (c >= 0x2066 && c <= 0x2069)) return false;
            if (c >= 0xd800 && c <= 0xdbff) {
                var low = ocrCode(text, ++i);
                if (!(low >= 0xdc00 && low <= 0xdfff)) return false;
                bytes += 4;
            } else if (c >= 0xdc00 && c <= 0xdfff) return false;
            else bytes += c < 0x80 ? 1 : c < 0x800 ? 2 : 3;
            if (++scalars > maxScalars || bytes > maxBytes) return false;
        }
        return true;
    }
    function feedbackModal(options, dialog) {
        function reject(message) {
            return {ok: false, code: 'invalid_argument', error: message, retryable: false, effect: 'none'};
        }
        try {
            var input = frameData(options, dialog ? ['text', 'choices', 'timeoutMs'] : ['text', 'timeoutMs']);
            if (!input) return reject('Expected data-only modal options');
            var text = frameField(input, 'text'), timeout = frameField(input, 'timeoutMs', 10000);
            if (!modalText(text, 128, 512) || !scanInteger(timeout, 1000, 30000))
                return reject('Invalid modal text or timeoutMs');
            if (!dialog) return {ok: true, code: 'ok', value: {text: text, timeoutMs: timeout}};
            var raw = frameField(input, 'choices'), choices = [];
            if (!jsonArray(raw) || (jsonSymbols && jsonSymbols(raw).length)) return reject('Expected dense dialog choices');
            var length = jsonDescriptor(raw, 'length');
            if (!length || !jsonOwn(length, 'value') || !scanInteger(length.value, 1, 2) ||
                jsonNames(raw).length !== length.value + 1) return reject('Expected 1..2 dense dialog choices');
            for (var i = 0; i < length.value; ++i) {
                var field = jsonDescriptor(raw, jsonIndexString(i));
                if (!field || !jsonOwn(field, 'value') || !field.enumerable || !modalText(field.value, 32, 128) ||
                    jsonIndex(choices, field.value) >= 0) return reject('Invalid or duplicate dialog choice');
                frameDefine(choices, jsonIndexString(i), {value: field.value, enumerable: true, writable: true, configurable: true});
            }
            return {ok: true, code: 'ok', value: {text: text, choices: choices, timeoutMs: timeout}};
        } catch (e) { return reject('Expected data-only modal options'); }
    }
    api.zoom = function (options) {
        function pair(value) {
            if (!jsonArray(value) || (jsonSymbols && jsonSymbols(value).length) || jsonNames(value).length !== 3) return null;
            var length = jsonDescriptor(value, 'length');
            if (!length || !jsonOwn(length, 'value') || length.value !== 2) return null;
            var prepared = [];
            for (var i=0;i<2;++i) {
                var field = jsonDescriptor(value, jsonIndexString(i));
                if (!field || !jsonOwn(field,'value') || !field.enumerable) return null;
                var p = frameData(field.value,['x','y','space']);
                if(!p || !jsonOwn(p,'x') || !jsonOwn(p,'y') || !jsonOwn(p,'space')) return null;
                if(p.space==='touch-pixels'){
                    if(!scanInteger(p.x,0,9999)||!scanInteger(p.y,0,9999))return null;
                }else if(p.space==='normalized'){
                    if(typeof p.x!=='number'||typeof p.y!=='number'||!jsonFinite(p.x)||!jsonFinite(p.y)||
                        p.x<0||p.y<0||p.x>=1||p.y>=1)return null;
                }else return null;
                frameDefine(prepared,jsonIndexString(i),{value:{x:p.x,y:p.y,space:p.space},enumerable:true,writable:true,configurable:true});
            }
            return prepared;
        }
        try{
            var input=frameData(options,['from','to','durationMs']);
            if(!input||!jsonOwn(input,'from')||!jsonOwn(input,'to'))return invalid('Expected two own-data zoom pairs');
            var from=pair(input.from),to=pair(input.to),duration=frameField(input,'durationMs',400);
            if(!from||!to||!scanInteger(duration,50,5000)||from[0].space!==from[1].space||
                from[0].space!==to[0].space||from[0].space!==to[1].space)return invalid('Expected explicit same-space touch-pixels or normalized pairs and bounded duration');
            return {ok:true,code:'ok',value:{from:from,to:to,durationMs:duration}};
        }catch(e){return invalid('Expected data-only zoom options');}
    };
    api.appOpen = function (options) {
        function reject() { return {ok:false,code:'invalid_argument',error:'Expected a single bundleId data option',retryable:false,effect:'none'}; }
        try {
            var input=frameData(options,['bundleId']);
            if(!input || !jsonOwn(input,'bundleId') || typeof input.bundleId!=='string' ||
                /[^A-Za-z0-9_.-]/.test(input.bundleId) || !bundleId(input.bundleId).ok) return reject();
            return {ok:true,code:'ok',value:{bundleId:input.bundleId}};
        } catch (e) { return reject(); }
    };
    api.feedbackAlert = function (options) { return feedbackModal(options, false); };
    api.feedbackDialog = function (options) { return feedbackModal(options, true); };
    api.screenScreenshot = function (options) {
        var input=frameData(options,['path','format','quality','region']);
        if (!input) return invalid('Expected data-only screenshot options');
        var path=storagePath(frameField(input,'path'));if (!path.ok) return path;
        var format=frameField(input,'format','png'), quality=frameField(input,'quality',85);
        if ((format!=='png'&&format!=='jpeg') ||
            (format==='png'&&(!ocrTest(/\.png$/,path.value)||jsonDescriptor(input,'quality'))) ||
            (format==='jpeg'&&(!ocrTest(/\.jpe?g$/,path.value)||!scanInteger(quality,1,100)))) return invalid('Screenshot format, filename extension or JPEG quality is invalid');
        var raw=frameField(input,'region',null),region=null;
        if (raw!==null) {
            var prepared=api.frameCrop(raw);if (!prepared.ok) return prepared;
            var r=prepared.value;
            if (r.x>=8192||r.y>=8192||r.width>8192-r.x||r.height>8192-r.y||r.width*r.height>4194304||(r.x+r.width)*(r.y+r.height)>8388608)
                return invalid('Screenshot ROI cannot fit bounded native pixels');
            region=r;
        }
        return {ok:true,code:'ok',value:{path:path.value,format:format,quality:quality,region:region}};
    };
    api.uiPoint = function(options) {
        var input=frameData(options,['x','y','space']);
        if(!input||!jsonOwn(input,'x')||!jsonOwn(input,'y')||input.space!=='ui-points'||
            typeof input.x!=='number'||typeof input.y!=='number'||!isFinite(input.x)||!isFinite(input.y)||
            input.x<0||input.y<0||input.x>=16384||input.y>=16384)return invalid('Expected bounded ui-points coordinates');
        return {ok:true,code:'ok',value:{x:input.x,y:input.y,space:'ui-points'}};
    };
    api.uiSelector = function (options) {
        try {
            var allowed=['role','text','identifier','match','caseSensitive','visibleOnly','clickableOnly','index'];
            var input=frameData(options,allowed);
            if(!input)return invalid('Expected typed selector data');
            var result={},known=false,roles=['element','button','link','image','heading','adjustable','search_field','text'];
            for(var i=0;i<allowed.length;++i){
                var key=allowed[i],field=jsonDescriptor(input,key);if(!field)continue;
                var value=field.value;
                if(key==='role'){
                    if(typeof value!=='string'||jsonIndex(roles,value)<0)return invalid('Invalid selector role');
                    known=true;
                }else if(key==='text'||key==='identifier'){
                    if(!ocrString(value,512,false))return invalid('Invalid bounded selector field');
                    known=true;
                }else if(key==='match'){
                    if(value!=='contains'&&value!=='exact'&&value!=='prefix')return invalid('Invalid selector match');
                }else if(key==='index'){
                    if(!scanInteger(value,0,127))return invalid('Invalid selector index');
                }else if(typeof value!=='boolean')return invalid('Expected selector Boolean');
                frameDefine(result,key,{value:value,enumerable:true,writable:true,configurable:true});
            }
            return known?{ok:true,code:'ok',value:result}:invalid('Selector requires role, text or identifier');
        }catch(e){return invalid('Expected own-data selector');}
    };
    api.visualTap = function (options) {
        var input=frameData(options,['x','y','space','durationMs']);
        if(!input||!jsonOwn(input,'x')||!jsonOwn(input,'y')||!jsonOwn(input,'space')||
            (input.space!=='touch-pixels'&&input.space!=='normalized'))
            return invalid('Visual tap requires an explicit touch-pixels or normalized point');
        var duration=frameField(input,'durationMs',50);
        if(!scanInteger(duration,1,500))return invalid('Visual tap duration must be 1..500 ms');
        var t=touch('tap',{x:input.x,y:input.y,space:input.space,durationMs:duration});
        if(!t.ok)return t;
        return {ok:true,code:'ok',value:{x:t.value.x,y:t.value.y,space:t.value.space,durationMs:t.value.durationMs}};
    };
    api.waitText = function (expected, options) {
        if (!ocrString(expected,512,false)) return invalid('Expected nonempty bounded UTF-8 literal text');
        var input = frameData(options, ['region','language','psm','scaleUp','thresholdMode','whitelist','matchMode','caseMode','minConfidence']);
        if (!input) return invalid('Expected data-only wait.text OCR and match options');
        var ocr = api.frameOCR({region:frameField(input,'region'),language:frameField(input,'language','eng'),
            psm:frameField(input,'psm',7),scaleUp:frameField(input,'scaleUp',2),thresholdMode:frameField(input,'thresholdMode',0),whitelist:frameField(input,'whitelist','')});
        if (!ocr.ok) return ocr;
        var r=ocr.value.region;
        if (r.x>=8192 || r.y>=8192 || r.width>8192-r.x || r.height>8192-r.y || (r.x+r.width)*(r.y+r.height)>16777216)
            return invalid('OCR ROI cannot fit a supported native frame');
        var mode=frameField(input,'matchMode','contains'), casing=frameField(input,'caseMode','exact'), confidence=frameField(input,'minConfidence',null);
        if ((mode!=='contains'&&mode!=='equals') || (casing!=='exact'&&casing!=='ascii-insensitive') ||
            (confidence!==null&&!scanInteger(confidence,0,100))) return invalid('Invalid literal match mode, case mode or confidence');
        return {ok:true,code:'ok',value:{ocr:ocr.value,search:{expected:expected,matchMode:mode,caseMode:casing,minConfidence:confidence}}};
    };
    api.frameMatch = function (options) {
        var input = frameData(options, ['region', 'minScorePermille', 'step']);
        if (!input) return invalid('Expected matchImage data options');
        var region = frameData(frameField(input, 'region'), ['x', 'y', 'width', 'height', 'space']);
        var score = frameField(input, 'minScorePermille', 900), step = frameField(input, 'step', 1);
        if (!region || frameField(region, 'space', 'frame-pixels') !== 'frame-pixels' ||
            !scanInteger(frameField(region, 'x'), 0, 2147483647) || !scanInteger(frameField(region, 'y'), 0, 2147483647) ||
            !scanInteger(frameField(region, 'width'), 1, 2147483647) || !scanInteger(frameField(region, 'height'), 1, 2147483647) ||
            !scanInteger(score, 0, 1000) || !scanInteger(step, 1, 1024)) return invalid('Expected integer frame ROI, permille and step');
        return {ok: true, code: 'ok', value: {region: {x: region.x, y: region.y, width: region.width, height: region.height},
            minScorePermille: score, step: step}};
    };
    api.imageAsset = function (value) {
        var prepared = storagePath(value);
        if (!prepared.ok) return prepared;
        return /\.(png|jpe?g)$/i.test(value) ? prepared : invalid('Expected a PNG or JPEG asset-relative path');
    };
    if (typeof module === 'object' && module.exports) module.exports = api;
    else global.__TLinkJSArguments = api;
}(this));
