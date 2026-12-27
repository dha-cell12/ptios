// SDK v2 lab-only observation and report contract. ES5 CommonJS.
// No TestHost ground-truth, device identity, effect, or automatic qualification.
'use strict';
var MAX_REPORT_BYTES=32768, MAX_EXACT=9007199254740991, MAX_UINT64='18446744073709551615';
var CASES={
    DeviceSettings:{schema:'tlink_device_settings_qualification_v2',field:'settings',
        capability:'settings.read',path:'qualification/testhost-device-settings-v2.json'},
    SystemStatus:{schema:'tlink_system_status_qualification_v2',field:'systemStatus',
        capability:'system.status',path:'qualification/testhost-system-status-v2.json'},
    AppQueries:{schema:'tlink_app_queries_qualification_v2',field:'appQueries',
        capability:'app.running',path:'qualification/testhost-app-queries-v2.json'},
    ScreenGeometry:{schema:'tlink_screen_geometry_qualification_v2',field:'screenGeometry',
        capability:'screen.geometry',path:'qualification/testhost-screen-geometry-v2.json'}
};
Object.keys(CASES).forEach(function(name){Object.freeze(CASES[name]);});Object.freeze(CASES);
var ERRORS=['contract_mismatch','observation_exception','unsupported','invalid_argument','license_required',
    'permission_denied','backend_unavailable','busy','timeout','cancelled','output_limit','owner_mismatch',
    'context_changed','outcome_uncertain','not_found','expired','observer_failed'];
function Fault(field){this.field=field;}
function need(ok,field){if(!ok)throw new Fault(field);}
function object(value){return !!value&&typeof value==='object'&&!Array.isArray(value);}
function own(value,key){return Object.prototype.hasOwnProperty.call(value,key);}
function descriptor(value,key,field){var d=value&&Object.getOwnPropertyDescriptor(value,key);
    need(d&&d.enumerable&&own(d,'value'),field);return d.value;}
function exact(value,names,field){
    need(object(value),field);
    var keys=Object.keys(value).sort(),want=names.slice().sort();
    need(keys.length===want.length,field);
    for(var i=0;i<want.length;++i){need(keys[i]===want[i],field);descriptor(value,want[i],field);}
}
function array(value,expected,field){
    need(Array.isArray(value)&&value.length===expected.length,field);
    for(var i=0;i<expected.length;++i)need(descriptor(value,String(i),field)===expected[i],field);
}
function integer(v,min,max){return typeof v==='number'&&isFinite(v)&&Math.floor(v)===v&&v>=min&&v<=max;}
function finite(v,min,max){return typeof v==='number'&&isFinite(v)&&v>=min&&v<=max;}
function bool(v){return typeof v==='boolean';}
function uint64(v,positive){
    return typeof v==='string'&&/^(0|[1-9][0-9]{0,19})$/.test(v)&&
        (v.length<20||v<=MAX_UINT64)&&(!positive||v!=='0');
}
function compare(a,b){return a.length!==b.length?(a.length<b.length?-1:1):a===b?0:a<b?-1:1;}
function divide20(value){
    var carry=0,result='',n;
    for(var i=0;i<value.length;++i){n=carry*10+value.charCodeAt(i)-48;result+=String(Math.floor(n/20));carry=n%20;}
    return result.replace(/^0+(?=[0-9])/,'');
}
function clean(value,maxArray){
    // Copy only bounded own data into fresh values; never invoke a getter,
    // inherited toJSON or coerce an unexpected provider field.
    var nodes=0;
    function walk(v,depth){
        need(++nodes<=1024&&depth<=16,'data_bounds');
        if(v===null||typeof v==='boolean')return v;
        if(typeof v==='number'){need(isFinite(v),'data_number');return v;}
        if(typeof v==='string'){need(v.length<=256,'data_string');return v;}
        need(typeof v==='object','data_type');
        if(typeof Object.getOwnPropertySymbols==='function')need(!Object.getOwnPropertySymbols(v).length,'data_symbol');
        var out,keys=Object.keys(v),all=Object.getOwnPropertyNames(v),i,k;
        if(Array.isArray(v)){
            need(integer(v.length,0,maxArray||32)&&keys.length===v.length&&all.length===v.length+1,'data_array');
            out=[];for(i=0;i<v.length;++i)out.push(walk(descriptor(v,String(i),'data_array'),depth+1));
        }else{
            need(keys.length<=32&&all.length===keys.length,'data_object');out=Object.create(null);
            for(i=0;i<keys.length;++i){k=keys[i];
                need(/^[A-Za-z][A-Za-z0-9_]{0,63}$/.test(k)&&k!=='constructor'&&k!=='prototype'&&k!=='toJSON','data_key');
                out[k]=walk(descriptor(v,k,'data_descriptor'),depth+1);
            }
        }
        return out;
    }
    return walk(value,0);
}
function runtime(value,platform){
    exact(value,['platform','execution','source','deviceQualified'],'payload.runtime');
    need(value.platform===platform&&value.execution==='native'&&value.source==='registered_sdk_endpoint'&&
        value.deviceQualified===false,'payload.runtime');
}
function times(v,ceiling){
    need(integer(v.startedMonoMs,0,MAX_EXACT)&&integer(v.completedMonoMs,v.startedMonoMs,MAX_EXACT)&&
        v.completedMonoMs-v.startedMonoMs<ceiling,'payload.timestamps');
}
function clocks(v,ceiling,platform){
    times(v,ceiling);
    runtime(v.runtime,platform);
    need(v.status==='partial'&&v.atomic===false&&v.cache==='none'&&v.deviceQualified===false,'payload.completeness');
}
function settingsField(f,where,source,unit,allowed,test){
    exact(f,['status','value','readSupported','writeSupported','verified','deviceQualified','source','unit','reliability','samplesAgree'],where);
    need(allowed.indexOf(f.status)!==-1&&f.source===source&&f.unit===unit&&f.readSupported===(f.status!=='unsupported')&&
        f.writeSupported===false&&f.verified===false&&f.deviceQualified===false,where);
    var reported=f.status==='available';
    need(f.reliability===(reported?'reported':'unverified')&&
        f.samplesAgree===(reported?true:f.status==='inconsistent'?false:null),where+'.samples');
    need(reported?test(f.value):f.value===null,where+'.value');
}
function settings(v,platform){
    exact(v,['schema','version','status','readOnly','atomic','cache','runtime','startedMonoMs','completedMonoMs',
        'brightnessSampleTolerance','brightness','lowPowerMode','absoluteVolume','volumeKind','rotationLock','autoBrightness',
        'timezone','warnings','deviceQualified'],'settings');
    need(v.schema==='device_settings_v2'&&v.version===2&&v.readOnly===true&&v.brightnessSampleTolerance===0.000001&&
        v.volumeKind==='unsupported_no_audio_route_or_category_observed','settings.metadata');
    clocks(v,500,platform);
    var states=['available','unavailable','unsupported','inconsistent'];
    settingsField(v.brightness,'settings.brightness','UIScreen.mainScreen.brightness','normalized_0_1',states,function(x){return finite(x,0,1);});
    settingsField(v.lowPowerMode,'settings.lowPowerMode','NSProcessInfo.isLowPowerModeEnabled','boolean',states,bool);
    settingsField(v.absoluteVolume,'settings.absoluteVolume','no_verified_absolute_volume_provider','normalized_0_1',['unsupported'],bool);
    settingsField(v.rotationLock,'settings.rotationLock','no_rotation_lock_provider','boolean',['unsupported'],bool);
    settingsField(v.autoBrightness,'settings.autoBrightness','not_observed','boolean',['unsupported'],bool);
    settingsField(v.timezone,'settings.timezone','not_requested_no_use_case','iana_identifier',['unsupported'],bool);
    array(v.warnings,['non_atomic_observation','external_changes_not_prevented','stable_samples_do_not_prove_unchanged_between_reads',
        'device_qualification_pending'],'settings.warnings');
}
function statusField(f,where,unit,source,allowed,test){
    exact(f,['status','value','unit','source','supported','verified','reliability'],where);
    var reported=f.status==='available';
    need(allowed.indexOf(f.status)!==-1&&f.unit===unit&&f.source===source&&f.supported===(f.status!=='unsupported')&&
        f.verified===reported&&f.reliability===(reported?'reported':'unverified'),where+'.provenance');
    need(reported?test(f.value):f.value===null,where+'.value');
}
function software(field,where){statusField(field,where,'version','ptios_version_not_embedded',['unknown'],bool);}
function status(v,platform){
    exact(v,['schema','version','status','atomic','startedMonoMs','completedMonoMs','cache','byteEncoding','runtime','osVersion',
        'hardwareMachine','cpu','memory','storage','uptime','battery','lowPowerMode','softwareVersion','services','warnings','deviceQualified'],'systemStatus');
    need(v.schema==='system_status_v2'&&v.version===2&&v.byteEncoding==='uint64_decimal_string','systemStatus.metadata');
    clocks(v,2000,platform);
    var available=['available','unavailable'],optional=['available','unavailable','unsupported'];
    statusField(v.osVersion,'systemStatus.osVersion','version','NSProcessInfo.operatingSystemVersion',available,
        function(x){return typeof x==='string'&&/^[1-9][0-9]{0,2}\.(0|[1-9][0-9]{0,2})\.(0|[1-9][0-9]{0,2})$/.test(x);});
    // Only the declared model-code field, not a device name or unique ID.
    statusField(v.hardwareMachine,'systemStatus.hardwareMachine','model_code','uname.machine',available,
        function(x){return typeof x==='string'&&/^[A-Za-z0-9_,.-]{1,64}$/.test(x);});
    exact(v.cpu,['logicalCount','activeCount'],'systemStatus.cpu');
    statusField(v.cpu.logicalCount,'systemStatus.cpu.logicalCount','count','NSProcessInfo.processorCount',available,function(x){return integer(x,1,65536);});
    statusField(v.cpu.activeCount,'systemStatus.cpu.activeCount','count','NSProcessInfo.activeProcessorCount',available,function(x){return integer(x,1,65536);});
    if(v.cpu.activeCount.status==='available')need(v.cpu.logicalCount.status==='available'&&v.cpu.activeCount.value<=v.cpu.logicalCount.value,'systemStatus.cpu.order');
    exact(v.memory,['physicalBytes','availableBytes'],'systemStatus.memory');
    statusField(v.memory.physicalBytes,'systemStatus.memory.physicalBytes','byte','NSProcessInfo.physicalMemory',available,function(x){return uint64(x,true);});
    statusField(v.memory.availableBytes,'systemStatus.memory.availableBytes','byte','no_available_memory_provider',['unsupported'],bool);
    var d=v.storage;
    exact(d,['scope','status','supported','reliability','source','totalBytes','freeBytes','availableBytes','unit','condition','lowThresholdPercent','verified'],'systemStatus.storage');
    var reported=d.status==='available';
    need(available.indexOf(d.status)!==-1&&d.scope==='data_volume'&&d.source==='statfs.fixed_data_volume'&&d.unit==='byte'&&
        d.supported===true&&d.verified===reported&&d.reliability===(reported?'reported':'unverified')&&d.lowThresholdPercent===5,'systemStatus.storage.provenance');
    if(reported){
        need(uint64(d.totalBytes,true)&&uint64(d.freeBytes,false)&&uint64(d.availableBytes,false)&&
            compare(d.availableBytes,d.freeBytes)<=0&&compare(d.freeBytes,d.totalBytes)<=0,'systemStatus.storage.bytes');
        need(d.condition===(d.availableBytes==='0'?'full':compare(d.availableBytes,divide20(d.totalBytes))<=0?'low':'normal'),'systemStatus.storage.condition');
    }else need(d.totalBytes===null&&d.freeBytes===null&&d.availableBytes===null&&d.condition==='unknown','systemStatus.storage.null');
    statusField(v.uptime,'systemStatus.uptime','second','NSProcessInfo.systemUptime',available,function(x){return finite(x,0,18446744073709552);});
    exact(v.battery,['monitoringEnabled','levelPercent','charging'],'systemStatus.battery');
    var b=v.battery,m=b.monitoringEnabled;
    statusField(m,'systemStatus.battery.monitoringEnabled','boolean','UIDevice.isBatteryMonitoringEnabled',optional,bool);
    var allowed=m.status!=='available'?[m.status]:m.value===false?['unknown']:['available','unavailable','unknown'];
    statusField(b.levelPercent,'systemStatus.battery.levelPercent','percent','UIDevice.batteryLevel',allowed,function(x){return finite(x,0,100);});
    statusField(b.charging,'systemStatus.battery.charging','boolean','UIDevice.batteryState',allowed,bool);
    statusField(v.lowPowerMode,'systemStatus.lowPowerMode','boolean','NSProcessInfo.isLowPowerModeEnabled',optional,bool);
    software(v.softwareVersion,'systemStatus.softwareVersion');
    var peers=['springboard_bridge','streamd','tlinkautod','tlinkauto-jsd'];
    need(Array.isArray(v.services)&&v.services.length===peers.length,'systemStatus.services');
    for(var i=0;i<peers.length;++i){
        var peer=v.services[i];
        exact(peer,['name','status','verified','source','observedMonoMs','version','peerProbeSupported'],'systemStatus.service');
        need(peer.name===peers[i]&&peer.status==='unknown'&&peer.verified===false&&peer.source==='not_observed'&&
            peer.observedMonoMs===null&&peer.peerProbeSupported===false,'systemStatus.service.provenance');
        software(peer.version,'systemStatus.service.version');
    }
    array(v.warnings,['non_atomic_observation','peer_service_state_not_observed','ptios_version_unknown'],'systemStatus.warnings');
}
// Strict A2 native payload validation before projection. Never copy raw app
// identity fields into a report or log. The native inventory can return 64.
var appFlags=['status','complete','verified','deviceQualified','atomic','cache','source','startedMonoMs','completedMonoMs',
    'rejectedCount','ambiguousCount','truncated','warnings'];
function appMetadata(v,count){
    need(v.status==='partial'&&v.complete===false&&v.verified===false&&v.deviceQualified===false&&v.atomic===false&&
        v.cache==='none'&&v.source==='corroborated_registry_process_observation','appQueries.provenance');
    times(v,500);
    need(integer(count,0,64)&&integer(v.rejectedCount,0,1024)&&integer(v.ambiguousCount,0,1024)&&
        count+v.rejectedCount+v.ambiguousCount<=1024&&bool(v.truncated),'appQueries.counts');
    array(v.warnings,['incomplete_observation_not_absence','device_qualification_pending'],'appQueries.warnings');
}
function appProjection(v){
    exact(v,['schema','items'].concat(appFlags),'appQueries.raw');
    need(v.schema==='app_running_v2'&&Array.isArray(v.items),'appQueries.schema');
    appMetadata(v,v.items.length);
    var previous='',pids=Object.create(null);
    for(var i=0;i<v.items.length;++i){
        var row=descriptor(v.items,String(i),'appQueries.item');
        exact(row,['bundleId','pid','state'],'appQueries.item');
        need(typeof row.bundleId==='string'&&row.bundleId.length>=1&&row.bundleId.length<=255&&!/[^A-Za-z0-9_.-]/.test(row.bundleId)&&
            row.bundleId.charAt(0)!=='.'&&row.bundleId.charAt(row.bundleId.length-1)!=='.'&&row.bundleId.indexOf('..')===-1&&
            row.bundleId>previous&&integer(row.pid,1,2147483647)&&!own(pids,String(row.pid))&&row.state==='unknown','appQueries.item');
        previous=row.bundleId;pids[String(row.pid)]=true;
    }
    // Counts alone; absence, foreground, URL handling, executable details and
    // independent comparison have not been established by this query.
    var summary={schema:'app_running_summary_v2',providerSchema:'app_running_v2',itemCount:v.items.length,
        urlHandler:'not_run_unsupported_v2',foreground:'not_observed'};
    for(i=0;i<appFlags.length;++i)summary[appFlags[i]]=v[appFlags[i]];
    return summary;
}
function appSummary(v){
    exact(v,['schema','providerSchema','itemCount','urlHandler','foreground'].concat(appFlags),'appQueries.summary');
    need(v.schema==='app_running_summary_v2'&&v.providerSchema==='app_running_v2'&&
        v.urlHandler==='not_run_unsupported_v2'&&v.foreground==='not_observed','appQueries.summary');
    appMetadata(v,v.itemCount);
}
function geometrySize(v,pixels){
    exact(v,['width','height'],'screenGeometry.size');
    need(finite(v.width,0,32768)&&finite(v.height,0,32768)&&v.width>0&&v.height>0,'screenGeometry.size');
    if(pixels)need(integer(v.width,1,32768)&&integer(v.height,1,32768)&&v.width*v.height<=16777216,'screenGeometry.pixelExtent');
}
function geometry(v){
    exact(v,['schema','version','status','source','mode','origin','coordinates','uiPoints','referencePoints',
        'nativeDisplayPixels','referenceSource','scale','nativeScale','scaleSource','nativeScaleSource','capturePixels',
        'capturePoints','pixelsVerified','orientation','orientationSource','rotationTracked','uiMapping','contextStable',
        'verified','deviceQualified','atomic','cache','consistency','startedMonoMs','completedMonoMs'],'screenGeometry');
    need(v.schema==='screen_geometry_v2'&&v.version===2&&v.status==='partial'&&v.source==='UIScreen.mainScreen'&&
        v.mode==='liveDisplay'&&v.origin==='top_left'&&v.coordinates==='continuous_edges'&&
        v.referenceSource==='UIScreen.fixedCoordinateSpace'&&v.scaleSource==='UIScreen.scale'&&v.nativeScaleSource==='UIScreen.nativeScale'&&
        v.atomic===false&&v.cache==='none'&&v.consistency==='endpoint_samples_equal','screenGeometry.provenance');
    times(v,2000);
    geometrySize(v.uiPoints,false);geometrySize(v.referencePoints,false);geometrySize(v.nativeDisplayPixels,true);
    need(finite(v.scale,1,8)&&finite(v.nativeScale,1,8),'screenGeometry.scale');
    need(v.capturePixels===null&&v.capturePoints===null&&v.pixelsVerified===false&&v.orientation==='unknown'&&
        v.orientationSource==='unavailable'&&v.rotationTracked===false&&v.uiMapping==='unsupported'&&v.contextStable===false&&
        v.verified===false&&v.deviceQualified===false,'screenGeometry.unverifiedMapping');
}
function configuration(name){need(own(CASES,name),'case');return CASES[name];}
function runIdentity(info){
    need(object(info)&&descriptor(info,'apiVersion','runtime.apiVersion')===2&&descriptor(info,'engine','runtime.engine')==='JavaScriptCore','runtime.version');
    var platform=descriptor(info,'runtime','runtime.platform'),execution=descriptor(info,'execution','runtime.execution'),
        id=descriptor(info,'runId','runtime.runId');
    need((platform==='rootfull'||platform==='trollstore')&&execution==='native'&&typeof id==='string'&&/^[A-Za-z0-9._-]{1,128}$/.test(id),'runtime.identity');
    return {apiVersion:2,platform:platform,execution:'native',runId:id,source:'sdk_runtime_info'};
}
function validIdentity(r){
    exact(r,['apiVersion','platform','execution','runId','source'],'report.runtime');
    need(r.apiVersion===2&&(r.platform==='rootfull'||r.platform==='trollstore')&&r.execution==='native'&&
        typeof r.runId==='string'&&/^[A-Za-z0-9._-]{1,128}$/.test(r.runId)&&r.source==='sdk_runtime_info','report.runtime');
}
function validateValue(name,value,platform){
    if(name==='DeviceSettings')settings(value,platform);
    else if(name==='SystemStatus')status(value,platform);
    else if(name==='AppQueries')appSummary(value);
    else if(name==='ScreenGeometry')geometry(value);
    else need(false,'case');
}
function validateReport(name,input){
    var cfg=configuration(name),report=clean(input);
    exact(report,['schema','status','device_verified','qualification_complete','runtime_sha_verified',
        'testhost_ground_truth','independent_comparison','runtime','errors',cfg.field],'report');
    need(report.schema===cfg.schema&&report.device_verified===false&&report.qualification_complete===false&&report.runtime_sha_verified===false&&
        report.testhost_ground_truth==='not_observed'&&report.independent_comparison==='pending','report.qualification');
    validIdentity(report.runtime);
    need(Array.isArray(report.errors),'report.errors');
    if(report.status==='PARTIAL'){
        need(report.errors.length===0,'report.partial');validateValue(name,report[cfg.field],report.runtime.platform);
    }else{
        need(report.status==='FAIL'&&report[cfg.field]===null&&report.errors.length===1&&ERRORS.indexOf(report.errors[0])!==-1,'report.failure');
    }
    return report;
}
function run(device,logger,name){
    var cfg=configuration(name), identity;
    try{
        need(device&&device.runtime&&device.runtime.apiVersion===2,'runtime.version');
        var info=device.runtime.info();need(info&&info.ok===true&&info.code==='ok','runtime.info');
        identity=runIdentity(info.value);
    }catch(e){throw new Error('testhost_v2_native_runtime_required');}
    // Refuse stale reports before observing system fields. This is not an
    // overwrite race guard: the existing storage transaction still owns it.
    var exists=device.storage.exists(cfg.path);
    if(!exists||exists.ok!==true||exists.code!=='ok'||typeof exists.value!=='boolean')throw new Error('report_destination_unavailable');
    if(exists.value)throw new Error('report_exists_use_fresh_bundle');
    var report={schema:cfg.schema,status:'PARTIAL',device_verified:false,qualification_complete:false,runtime_sha_verified:false,
        testhost_ground_truth:'not_observed',independent_comparison:'pending',runtime:identity,errors:[]};
    report[cfg.field]=null;
    var reply;
    try{
        if(name==='DeviceSettings')reply=device.settings.read();
        else if(name==='SystemStatus')reply=device.system.status();
        else if(name==='AppQueries')reply=device.app.running({limit:64});
        else if(name==='ScreenGeometry')reply=device.screen.geometry();
        if(!reply||reply.ok!==true||reply.code!=='ok'){
            var code=reply&&typeof reply.code==='string'&&ERRORS.indexOf(reply.code)!==-1?reply.code:'observer_failed';
            report.errors=[code];report.status='FAIL';
        }else{
            var value=clean(reply.value,name==='AppQueries'?64:32);
            if(name==='AppQueries')value=appProjection(value);
            validateValue(name,value,identity.platform);report[cfg.field]=value;
        }
    }catch(e){
        report.status='FAIL';report[cfg.field]=null;
        report.errors=[e instanceof Fault?'contract_mismatch':'observation_exception'];
        if(e instanceof Fault)logger.log('Observation contract mismatch at '+e.field); // fixed field label only
    }
    var approved=validateReport(name,report);
    // Exact fields use ASCII and bounded values; serialization is data-only.
    // The native SDK independently enforces create-exclusive and byte bounds.
    var expectedBytes=JSON.stringify(approved).length;
    if(!integer(expectedBytes,1,MAX_REPORT_BYTES))throw new Error('report_size_limit');
    var saved;
    try{saved=device.storage.writeJSON(cfg.path,approved);}
    catch(e){throw new Error('report_publication_unconfirmed_do_not_retry');}
    if(!saved||saved.ok!==true||saved.code!=='ok'){
        if(saved&&saved.code==='context_changed'&&saved.reason==='destination_exists')throw new Error('report_exists_use_fresh_bundle');
        if(saved&&saved.code==='outcome_uncertain')throw new Error('report_publication_unconfirmed_do_not_retry');
        throw new Error('report_publication_failed_do_not_retry');
    }
    var receipt=saved.value;
    if(!receipt||receipt.created!==true||receipt.mode!=='createExclusive'||receipt.atomic!==true||receipt.crashDurable!==false||
        receipt.bytesWritten!==expectedBytes)throw new Error('report_publication_unconfirmed_do_not_retry');
    if(approved.status==='FAIL')throw new Error('observation_'+approved.errors[0]+'_failure_report_saved');
    logger.log('SDK v2 '+name+' PARTIAL observation report created; independent device comparison and qualification remain pending.');
    return {status:'PARTIAL',device_verified:false,qualification_complete:false,reportPath:cfg.path};
}
module.exports={run:run,validateReport:validateReport,configuration:configuration,MAX_REPORT_BYTES:MAX_REPORT_BYTES};
