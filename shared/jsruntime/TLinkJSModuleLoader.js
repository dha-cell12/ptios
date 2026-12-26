// Evaluates to a factory; the native installer supplies a private descriptor
// reader. No loader callbacks, path APIs or legacy globals are exported.
(function (read, entry, device) {
    'use strict';
    if (typeof read !== 'function') throw new Error('Bundle reader is required');
    var cache = Object.create(null), modules = 0, bytes = 0;
    function normalize(base, request) {
        if (typeof request !== 'string' || !request || request.length > 1024 ||
            request.charAt(0) === '/' || /[\\:\x00-\x1f\x7f]/.test(request)) throw new Error('Invalid bundle module path');
        var input = request;
        if (request.indexOf('./') === 0 || request.indexOf('../') === 0) {
            var slash = base.lastIndexOf('/');
            input = (slash < 0 ? '' : base.slice(0, slash + 1)) + request;
        }
        var out = [], parts = input.split('/');
        for (var i = 0; i < parts.length; ++i) {
            if (!parts[i] || parts[i] === '.') continue;
            if (parts[i] === '..') {
                if (!out.length) throw new Error('Module path escapes bundle');
                out.pop();
            } else out.push(parts[i]);
        }
        if (!out.length) throw new Error('Module path is empty');
        return out.join('/');
    }
    function requireFrom(base) {
        return function (request) {
            var id = normalize(base, request);
            var extension = /\.[^/]+$/.exec(id);
            if (extension && !/\.(js|json)$/.test(id)) throw new Error('Module extension must be .js or .json');
            var candidates = extension ? [id] : [id + '.js', id + '.json', id + '/index.js'];
            var record, resolved;
            for (var i = 0; i < candidates.length; ++i) {
                resolved = candidates[i];
                if (cache[resolved]) return cache[resolved].exports;
                record = read(resolved);
                if (record && record.ok) break;
                if (!record || record.code !== 'not_found') throw new Error(record && record.error || 'Module read failed');
                record = null;
            }
            if (!record) throw new Error('Module not found: ' + id);
            if (record.id !== resolved || typeof record.source !== 'string') throw new Error('Invalid native module record');
            // Native limits are bytes. This secondary UTF-16 bound is never a
            // substitute for the descriptor reader's 512-KiB transfer check.
            if (record.source.length > 524288 || modules >= 128 || bytes + record.source.length > 4194304)
                throw new Error('Bundle module budget exceeded');
            modules++; bytes += record.source.length;
            var module = {id: resolved, exports: {}};
            cache[resolved] = module; // Publish before evaluate for circular dependencies.
            try {
                if (/\.json$/.test(resolved)) module.exports = JSON.parse(record.source);
                else {
                    var localRequire = requireFrom(resolved);
                    var fn = new Function('exports', 'module', 'require', 'device',
                        record.source + '\n//# sourceURL=ptios-bundle:///' + encodeURI(resolved));
                    fn(module.exports, module, localRequire, device);
                }
            } catch (error) {
                delete cache[resolved];
                // Keep attempted source/evaluation charged. Requiring a failing
                // module repeatedly must not defeat the per-run budget.
                throw error;
            }
            return module.exports;
        };
    }
    var mainRequire = requireFrom('');
    return {require: mainRequire, run: function () { return mainRequire(entry); }};
})
