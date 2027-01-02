// Private ES5 synchronous composition. The host clock is monotonic, never Date.now.
(function (host, prepare, requireCapabilities, device, imageGet) {
    'use strict';
    var deadlines = [], previous = null;
    var floor=Math.floor, min=Math.min, finite=isFinite, define=Object.defineProperty;
    var array=Array.isArray, indexOf=Function.prototype.call.bind(Array.prototype.indexOf);
    function fail(code, message) { return {ok: false, code: code, error: message, retryable: false}; }
    function clock() {
        var reply = host.waitClock();
        if (!reply || reply.ok !== true) return reply && reply.ok === false ? reply : fail('backend_unavailable', 'Wait clock unavailable');
        var now = reply.value;
        if (typeof now !== 'number' || !finite(now) || floor(now) !== now || now < 0 ||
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
        var deadline = parent === null ? start + options.timeoutMs : min(parent, start + options.timeoutMs);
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
        // A positive wait and a nested zero-probe use the same absolute
        // steady-clock epoch as the native budget. Top-level zero has no
        // wait deadline but still uses existing native operation ceilings.
        function probeDeadline() {
            var stop = stopped(); if (stop) return stop;
            var stamp = clock(); if (!stamp.ok) return stamp;
            var ceiling = options.timeoutMs === 0 ? parent : deadline;
            if (ceiling === null) return {ok:true,code:'ok',value:0};
            return stamp.value >= ceiling ? finish(false,stamp.value) : {ok:true,code:'ok',value:ceiling};
        }
        define(deadlines,deadlines.length,{value:deadline,writable:true,configurable:true,enumerable:true});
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
                var observed = predicate(attempts, boundary, probeDeadline); // Programming exceptions propagate unchanged.
                stop = stopped(); if (stop) return stop;
                stamp = clock(); if (!stamp.ok) return stamp;
                now = stamp.value;
                if (observed && observed.ok === false && typeof observed.code === 'string') {
                    // A native observation clipped by this wait's actual
                    // deadline yields the normal wait timeout, not a retry.
                    if ((kind === 'image' || kind === 'text' || kind === 'app' || kind === 'element' || kind === 'elementGone' || kind === 'visualText') && observed.code === 'timeout' &&
                        ((parent !== null && now >= parent) || (options.timeoutMs !== 0 && now >= deadline))) return finish(false,now);
                    return observed;
                }
                if (observed && observed.ok === true && typeof observed.value === 'boolean') observed = observed.value;
                if (typeof observed !== 'boolean') throw new TypeError('Wait predicate must return boolean or Result<boolean>');
                if ((parent !== null && now >= parent) || (options.timeoutMs !== 0 && now >= deadline)) return finish(false, now);
                if (observed) return finish(true, now);
                if (now >= deadline) return finish(false, now);
                var pause = min(options.intervalMs, deadline - now);
                var slept = host.sleep(pause);
                stop = stopped(); if (stop) return stop;
                if (!slept || slept.ok !== true) return slept && slept.ok === false ? slept : fail('backend_unavailable', 'Wait sleep unavailable');
                last = now; progress = true;
            }
        } finally { deadlines.length--; }
    }
    function until(predicate, options) {
        if (arguments.length < 1 || arguments.length > 2 || typeof predicate !== 'function')
            return fail('invalid_argument', 'wait.until requires a predicate and optional timing');
        var prepared = prepare.wait(options); if (!prepared.ok) return prepared;
        var admission = requireCapabilities(['wait.until']);
        return admission.ok ? run(function (attempt) { return predicate(attempt); }, prepared.value, 'until') : admission;
    }
    function declared(capability) {
        var manifest=host.info&&host.info.manifest;
        return !!manifest&&((array(manifest.requiredCapabilities)&&indexOf(manifest.requiredCapabilities,capability)>=0)||
            (array(manifest.optionalCapabilities)&&indexOf(manifest.optionalCapabilities,capability)>=0));
    }
    function app(bundleId, options) {
        if (arguments.length < 1 || arguments.length > 2) return fail('invalid_argument', 'wait.app requires a bundle identifier and optional timing/state');
        var bundle = prepare.bundleId(bundleId); if (!bundle.ok) return bundle;
        var prepared = prepare.waitApp(options); if (!prepared.ok) return prepared;
        var mode=prepared.value.state,capability=mode==='foreground'?'app.frontmost':'app.state';
        if (mode==='foreground'&&(!declared('wait.app')||!declared('app.frontmost')))
            return fail('permission_denied','Foreground wait requires explicit manifest declarations');
        var admission = requireCapabilities(['wait.app',capability]); if (!admission.ok) return admission;
        // The run-bound mode admission can be narrower than the aggregate
        // wait.app feature (which may be authorized via the other provider).
        var feature=host.capabilities&&host.capabilities.features&&host.capabilities.features['wait.app'];
        var modeFeature=feature&&feature.modes&&feature.modes[mode];
        if(modeFeature&&!modeFeature.backendAvailable)return fail('unsupported','App wait mode unavailable');
        if(modeFeature&&!modeFeature.authorized)return fail(modeFeature.authorizationCode||'permission_denied','App wait mode not authorized');
        if (typeof host.waitAppProbe!=='function') return fail('unsupported','Typed app wait provider unavailable');
        return run(function (attempt,boundary,probeDeadline) {
            var deadline=probeDeadline();if(!deadline.ok)return deadline;
            // Private native boolean only. Running uses app.state; foreground
            // uses two direct app.frontmost samples without process fallback.
            var observation=host.waitAppProbe(bundle.value,mode,deadline.value);
            if (!observation || observation.ok !== true) return observation && observation.ok===false?observation:fail('backend_unavailable','Invalid app observation');
            if (typeof observation.value!=='boolean') return fail('backend_unavailable','Invalid app observation');
            return observation.value;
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
    function image(handle, options, timing) {
        if (arguments.length < 2 || arguments.length > 3) return fail('invalid_argument', 'wait.image requires ImageHandle, scan options and optional timing');
        var scan = prepare.frameMatch(options); if (!scan.ok) return scan;
        var prepared = prepare.waitImageTiming(timing); if (!prepared.ok) return prepared;
        var admission = requireCapabilities(['wait.image', 'screen.capture', 'frame.matchImage']); if (!admission.ok) return admission;
        if (!imageGet || typeof host.waitImageProbe !== 'function') return fail('unsupported', 'Owned image wait provider unavailable');
        var token = handle && typeof handle === 'object' ? imageGet(handle) : undefined;
        if (token === undefined) return fail('owner_mismatch', 'Expected this run\'s ImageHandle');
        return run(function (attempt, boundary, probeDeadline) {
            var deadline = probeDeadline(); if (!deadline.ok) return deadline;
            // One private typed native probe: validates image first, owns exactly
            // one temporary frame, matches, retires it, returns only boolean.
            var result = host.waitImageProbe(token, scan.value, deadline.value);
            if (!result || result.ok !== true) return result && result.ok === false ? result : fail('backend_unavailable', 'Invalid image observation');
            if (typeof result.value !== 'boolean') return fail('backend_unavailable', 'Invalid image observation');
            return result.value;
        }, prepared.value, 'image');
    }
    function text(expected, options, timing) {
        if (arguments.length < 2 || arguments.length > 3) return fail('invalid_argument', 'wait.text requires literal text, OCR options and optional timing');
        var prepared = prepare.waitText(expected, options); if (!prepared.ok) return prepared;
        var wait = prepare.waitImageTiming(timing); if (!wait.ok) return wait;
        var admission = requireCapabilities(['wait.text','screen.capture','ocr.tesseract']); if (!admission.ok) return admission;
        if (typeof host.waitTextProbe !== 'function') return fail('unsupported', 'Owned Tesseract text wait unavailable');
        return run(function (attempt, boundary, probeDeadline) {
            var deadline=probeDeadline();if (!deadline.ok) return deadline;
            // One private typed capture/OCR/literal-match/close probe; no OCR text or handle leaves native.
            var result=host.waitTextProbe(prepared.value.ocr,prepared.value.search,deadline.value);
            if (!result || result.ok !== true) return result && result.ok === false ? result : fail('backend_unavailable', 'Invalid text observation');
            if (typeof result.value !== 'boolean') return fail('backend_unavailable', 'Invalid text observation');
            return result.value;
        },wait.value,'text');
    }
    // Stock-app visual controls are NOT an AX tree or an element/hit proof.
    // A bounded literal ROI is observed only between positive foreground checks.
    // All sub-probes inherit the same monotonic deadline and native authority.
    var visualCaps=['wait.app','app.frontmost','wait.text','screen.capture','ocr.tesseract'];
    function visualAdmission(extra) {
        var names=extra?visualCaps.concat([extra]):visualCaps;
        for(var i=0;i<names.length;i++) if(!declared(names[i]))
            return fail('permission_denied','Visual control requires explicit manifest declarations');
        var a=requireCapabilities(names);if(!a.ok)return a;
        var feature=host.capabilities&&host.capabilities.features&&host.capabilities.features['wait.app'];
        var mode=feature&&feature.modes&&feature.modes.foreground;
        if(mode&&!mode.backendAvailable)return fail('unsupported','Foreground wait mode unavailable');
        if(mode&&!mode.authorized)return fail(mode.authorizationCode||'permission_denied','Foreground wait mode not authorized');
        return a;
    }
    function boolReply(reply) {
        if(!reply||reply.ok!==true)return reply&&reply.ok===false?reply:fail('backend_unavailable','Invalid visual observation');
        return typeof reply.value==='boolean'?reply:fail('backend_unavailable','Invalid visual observation');
    }
    function foregroundGuard(bundle,deadline) {
        var r=boolReply(host.waitAppProbe(bundle,'foreground',deadline));
        if(!r.ok)return r;
        return r.value?null:fail('context_changed','Expected foreground app was not observed');
    }
    function visualPlan(bundleId,expected,options,timing) {
        var bundle=prepare.bundleId(bundleId);if(!bundle.ok)return bundle;
        if(bundle.value==='com.apple.springboard')return fail('invalid_argument','Expected an ordinary target app');
        var plan=prepare.waitText(expected,options);if(!plan.ok)return plan;
        var wait=prepare.waitImageTiming(timing);if(!wait.ok)return wait;
        return {ok:true,value:{bundle:bundle.value,ocr:plan.value.ocr,search:plan.value.search,timing:wait.value}};
    }
    function visualProbe(plan,probeDeadline) {
        var d=probeDeadline();if(!d.ok)return d;
        var guard=foregroundGuard(plan.bundle,d.value);if(guard)return guard;
        d=probeDeadline();if(!d.ok)return d;
        var observed=boolReply(host.waitTextProbe(plan.ocr,plan.search,d.value));if(!observed.ok)return observed;
        d=probeDeadline();if(!d.ok)return d;
        guard=foregroundGuard(plan.bundle,d.value);if(guard)return guard;
        return observed.value;
    }
    function visualWait(bundle,expected,options,timing,single) {
        var p=visualPlan(bundle,expected,options,single?{timeoutMs:0}:timing);if(!p.ok)return p;
        var a=visualAdmission();if(!a.ok)return a;
        return run(function(attempt,boundary,probeDeadline){return visualProbe(p.value,probeDeadline);},p.value.timing,'visualText');
    }
    function visualTap(bundle,expected,options,touchPoint) {
        // Explicit user-selected touch coordinates, never inferred from OCR ROI.
        // This is a guarded best-effort coordinate tap, not an atomic UI action.
        var p=visualPlan(bundle,expected,options,{timeoutMs:0});if(!p.ok)return p;
        var point=prepare.visualTap(touchPoint);if(!point.ok)return point;
        var a=visualAdmission('touch.tap');if(!a.ok)return a;
        if(!device||!device.touch||typeof device.touch.tap!=='function')return fail('unsupported','Touch provider unavailable');
        var t=clock();if(!t.ok)return t;
        var ceiling=t.value+2000;
        if(ceiling>9007199254740991)return fail('backend_unavailable','Visual deadline overflow');
        if(deadlines.length)ceiling=min(ceiling,deadlines[deadlines.length-1]);
        function deadline() {
            var stop=stopped();if(stop)return stop;
            var stamp=clock();if(!stamp.ok)return stamp;
            return stamp.value>=ceiling?fail('timeout','Visual tap preflight expired'):{ok:true,value:ceiling};
        }
        var match=visualProbe(p.value,deadline);
        if(match!==true)return match===false?fail('not_found','Literal not observed in the selected region'):match;
        var d=deadline();if(!d.ok)return d;
        var guard=foregroundGuard(p.value.bundle,d.value);if(guard)return guard;
        d=deadline();if(!d.ok)return d;
        // Native touch still validates current touch-driver generation and
        // admission. Do not re-submit even if its effect is uncertain.
        var result=device.touch.tap(point.value);
        if(!result||result.ok!==true)return result&&result.ok===false?result:fail('outcome_uncertain','Touch outcome unavailable');
        return {ok:true,code:'ok',value:{schema:'visual_tap_v1',matched:true,coordinateSource:'caller_touch_point',
            foregroundCheck:'endpoint_samples',atomic:false,elementVerified:false,physicalCompletionVerified:false,touch:result.value}};
    }
    // The typed native route is deliberately optional. Current shipping
    // hosts do not advertise it or install this callback. The methods must
    // remain absent, not merely return an error, until every gate is opened.
    function uiGate(name){
        var features=host.capabilities&&host.capabilities.features;
        var f=features&&features[name];
        return !!f&&f.apiAvailable===true&&f.backendAvailable===true&&
            !!f.readiness&&f.readiness.productionGateOpen===true;
    }
    function elementWait(gone,args){
        var kind=gone?'elementGone':'element',name='wait.'+kind;
        var targeted=typeof host.uiBatch==='function',offset=targeted?1:0;
        if(args.length<1+offset||args.length>2+offset)return fail('invalid_argument','Expected target, selector and optional timing');
        var target=targeted?prepare.bundleId(args[0]):null;
        if(targeted&&(!target.ok||target.value==='com.apple.springboard'))return fail('invalid_argument','Expected ordinary target app');
        if(targeted&&(!array(host.info.manifest.uiTargets)||indexOf(host.info.manifest.uiTargets,target.value)<0))
            return fail('permission_denied','Target is not declared in uiTargets');
        var selector=prepare.uiSelector(args[offset]);if(!selector.ok)return selector;
        var timing=prepare.wait(args[offset+1]);if(!timing.ok)return timing;
        if(!uiGate(name)||!uiGate('ui.find')||(!targeted&&typeof host.waitElementProbe!=='function'))
            return fail('unsupported','Typed UI provider unavailable');
        var caps=[name,'ui.find'];
        if(targeted)caps=caps.concat(['runtime.capabilities','app.frontmost','app.state']);
        for(var i=0;i<caps.length;++i)if(!declared(caps[i]))return fail('permission_denied','UI wait requires explicit manifest declarations');
        var admission=requireCapabilities(caps);if(!admission.ok)return admission;
        return run(function (attempt,boundary,probeDeadline){
            if(!uiGate(name)||!uiGate('ui.find'))return fail('unsupported','Typed UI provider unavailable');
            var deadline=probeDeadline();if(!deadline.ok)return deadline;
            // Only normalized selector + mode + monotonic absolute deadline.
            // Unknown is never success for either wait. A negative match can
            // satisfy disappearance only with an explicitly complete scope.
            var reply=targeted?host.uiBatch(gone?'waitElementGone':'waitElement',target.value,selector.value,deadline.value):
                host.waitElementProbe(selector.value,gone,deadline.value);
            if(!reply||reply.ok!==true)return reply&&reply.ok===false?reply:fail('backend_unavailable','Invalid UI observation');
            var v=reply.value;
            if(!v||typeof v.complete!=='boolean'||
                (v.state!=='present'&&v.state!=='absent_in_complete_scope'&&v.state!=='unknown')||
                (v.state==='absent_in_complete_scope'&&!v.complete)||(v.state==='unknown'&&v.complete))
                return fail('backend_unavailable','Invalid UI observation');
            return gone?v.state==='absent_in_complete_scope':v.state==='present';
        },timing.value,kind);
    }
    var api={until: until, app: app, color: color, image: image, text: text};
    if(typeof host.waitAppProbe==='function'&&typeof host.waitTextProbe==='function'){
        api.visual={
            findText:function(bundle,expected,options){
                if(arguments.length!==3)return fail('invalid_argument','Expected app, literal and OCR region');
                return visualWait(bundle,expected,options,undefined,true);
            },
            waitText:function(bundle,expected,options,timing){
                if(arguments.length<3||arguments.length>4)return fail('invalid_argument','Expected app, literal, OCR region and optional timing');
                return visualWait(bundle,expected,options,timing,false);
            },
            tapText:function(bundle,expected,options,point){
                if(arguments.length!==4)return fail('invalid_argument','Expected app, literal, OCR region and explicit touch point');
                return visualTap(bundle,expected,options,point);
            }
        };
    }

    if((typeof host.uiBatch==='function'||typeof host.waitElementProbe==='function')&&uiGate('ui.find')){
        if(uiGate('wait.element'))api.element=function(){return elementWait(false,arguments);};
        if(uiGate('wait.elementGone'))api.elementGone=function(){return elementWait(true,arguments);};
    }
    return api;
})
