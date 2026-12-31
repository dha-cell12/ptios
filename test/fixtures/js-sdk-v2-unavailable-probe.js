// Test-only entry. No backend query, capture, clipboard, AX, input, storage or device effect.
this.blockedProbeStarted=true;
var probeGlobal=this;
(function () {
    'use strict';
    var fixture=require('./blocked.json'),own=Object.prototype.hasOwnProperty;
    function check(condition,label){if(!condition)throw new Error('Blocked capability fixture: '+label);}
    function namedMethod(path){
        var parts=path.split('.'),value=device;
        for(var i=0;i<parts.length;++i){
            if(!value||!own.call(value,parts[i]))return undefined;
            value=value[parts[i]];
        }
        return value;
    }
    function denied(result,name){
        check(result&&result.ok===false&&result.code==='unsupported'&&result.retryable===false&&
            !own.call(result,'value')&&typeof result.error==='string',name+' must remain unsupported');
    }
    var info=device.runtime.info(),caps=device.runtime.capabilities();
    check(info.ok===true&&info.value.apiVersion===2&&caps.ok===true&&caps.value.contractVersion===2,'runtime metadata');
    check(Object.isFrozen(device)&&Object.isFrozen(caps.value)&&Object.isFrozen(caps.value.features),'frozen surface');
    check(device.runtime.require(fixture.base).ok===true,'unrelated shared capabilities remain available');
    var names=[],waitCalls=0;
    fixture.blocked.forEach(function (row) {
        var name=row.capability,feature=caps.value.features[name];
        check(own.call(caps.value.features,name)&&feature&&feature.apiAvailable===false&&feature.backendAvailable===false&&
            feature.authorized===false&&feature.qualification==='not_run'&&feature.reason==='provider_not_migrated'&&
            feature.authorizationCode==='permission_denied',name+' metadata');
        var readiness=feature.readiness,expected=row.readiness;
        check(readiness&&Object.isFrozen(readiness)&&Object.isFrozen(readiness.requiredProofs)&&
            readiness.schema===expected.schema&&readiness.version===expected.version&&readiness.contract===expected.contract&&
            readiness.prerequisite===expected.prerequisite&&readiness.productionGateOpen===false&&readiness.controlledFixtureOnly===true&&
            readiness.noFallback===true&&readiness.deviceQualified===false&&
            readiness.requiredProofs.join(',')===expected.requiredProofs.join(','),name+' exact closed readiness model');
        var bounds=readiness.controlledBounds,expectedBounds=expected.controlledBounds;
        check(bounds&&Object.isFrozen(bounds)&&Object.keys(bounds).length===Object.keys(expectedBounds).length&&
            Object.keys(expectedBounds).every(function(k){return bounds[k]===expectedBounds[k];}),name+' controlled model bounds only');
        if(expected.legacyReadLane){
            var lane=readiness.legacyReadLane,expectedLane=expected.legacyReadLane;
            check(lane&&Object.isFrozen(lane)&&Object.keys(lane).length===Object.keys(expectedLane).length&&
                Object.keys(expectedLane).every(function(k){return lane[k]===expectedLane[k];}),name+' exact unlinked probe evidence');
        }else check(!own.call(readiness,'legacyReadLane'),name+' no unrelated probe');
        var readinessMutated=false;
        try{readiness.productionGateOpen=true;readinessMutated=true;}catch(e){}
        check(!readinessMutated&&readiness.productionGateOpen===false,name+' readiness cannot grant authority');
        check(Object.isFrozen(feature)&&namedMethod(name)===undefined,name+' has no callable or fallback');
        var mutated=false;
        try{feature.authorized=true;mutated=true;}catch(e){}
        check(!mutated&&feature.authorized===false,name+' authority immutable');
        denied(device.runtime.require([name]),name);
        denied(device.runtime.require(['runtime.info',name]),name+' mixed require');
        // General wait is not a replacement for AX SmartWait. If a predicate
        // receives an unavailable capability Result, it propagates it once.
        var attempts=0;
        var refused=device.wait.until(function(){++attempts;return device.runtime.require([name]);},{timeoutMs:5000,intervalMs:1});
        denied(refused,name+' wait');
        check(attempts===1,name+' no retry/fallback/success');waitCalls+=attempts;
        names.push(name);
    });
    // Typed API wiring is not a universal backend. In these controlled hosts
    // no UI or app-launch endpoint is installed. This probe never invokes effects.
    var wiredUnavailable=[];
    fixture.wiredUnavailable.forEach(function(row){
        var name=row.capability,feature=caps.value.features[name],
            reason=row.reasons[info.value.runtime+'/'+info.value.execution];
        check(reason&&feature&&feature.apiAvailable===true&&feature.backendAvailable===false&&
            feature.authorized===false&&feature.qualification==='not_run'&&feature.reason===reason&&
            Object.isFrozen(feature)&&typeof namedMethod(name)==='function',name+' wired backend unavailable for this host');
        var mutated=false;
        try{feature.authorized=true;mutated=true;}catch(e){}
        check(!mutated&&feature.authorized===false,name+' authority immutable');
        denied(device.runtime.require([name]),name);
        denied(device.runtime.require(['runtime.info',name]),name+' mixed require');
        var attempts=0;
        var refused=device.wait.until(function(){++attempts;return device.runtime.require([name]);},{timeoutMs:5000,intervalMs:1});
        denied(refused,name+' wait');
        check(attempts===1,name+' no retry/fallback');waitCalls+=attempts;
        wiredUnavailable.push(name);
    });
    fixture.legacyAliases.forEach(function(name){check(!own.call(device,name),'legacy alias absent '+name);});
    check(!own.call(device,'ui')&&!own.call(device,'clipboard'),'unimplemented namespaces/methods absent');
    check(typeof include==='undefined'&&typeof TLinkauto==='undefined'&&typeof manifest==='undefined'&&
        typeof sleep==='undefined','no legacy global bridge');
    var hard=caps.value.features[fixture.hardStop];
    check(hard&&Object.isFrozen(hard)&&hard.apiAvailable===false&&hard.backendAvailable===false&&hard.authorized===false&&
        hard.qualification==='not_run'&&hard.reason==='actual_runner_watchdog_not_qualified'&&namedMethod(fixture.hardStop)===undefined, 'hard stop intentionally unqualified');
    denied(device.runtime.require([fixture.hardStop]),'unqualified hard stop');
    var hardAttempts=0;var hardRefused=device.wait.until(function(){++hardAttempts;return device.runtime.require([fixture.hardStop]);},{timeoutMs:5000,intervalMs:1});
    denied(hardRefused,'hard stop wait');check(hardAttempts===1,'no hard stop fallback');waitCalls+=hardAttempts;
    check(device.runtime.shouldStop()===false,'cooperative stop query is separate');
    denied(device.runtime.require(names.concat(wiredUnavailable,[fixture.hardStop])), 'batch require');
    denied(device.runtime.require([fixture.unknown]), 'unknown require');
    check(device.runtime.require([names[0],names[0]]).code==='invalid_argument','duplicate names not accepted');
    var goodCalls=0,good=device.wait.until(function(){++goodCalls;return true;},{timeoutMs:0,intervalMs:1});
    check(good.ok===true&&good.value.schema==='wait_v2'&&good.value.kind==='until'&&good.value.matched===true&&
        good.value.attempts===1&&goodCalls===1,'unrelated shared wait still works');
    var summary={schema:'sdk_v2_unavailable_component_fixture_v1',blockedCount:names.length,blocked:names,
        waitRefusals:waitCalls,sharedWaitControl:true,hardStopBlocked:true,wiredUnavailable:wiredUnavailable,componentOnly:true,device_verified:false,qualification_complete:false};
    probeGlobal.blockedProbe=summary;module.exports=summary;
}());
