// S2a opt-in observation only. No setting, audio session or orientation writes.
(function(){
    var report={schema:"tlink_device_settings_qualification_v1",status:"PARTIAL",device_verified:false,qualification_complete:false,errors:[],settings:null};
    function check(ok,message){if(!ok)throw new Error(message);}
    try{
        check(typeof device.settings==="function","settings API unavailable");
        var reply=device.settings();check(reply&&reply.ok&&reply.settings,"settings request failed");
        var value=reply.settings;
        check(value.schema==="device_settings_v1"&&value.version===1,"schema mismatch");
        check(value.readOnly===true&&value.atomic===false&&value.cache==="none"&&value.status==="partial","false settings completeness");
        check(value.completedMonoMs>=value.startedMonoMs,"invalid timestamps");
        ["brightness","lowPowerMode","absoluteVolume","rotationLock","autoBrightness","timezone"].forEach(function(key){
            var field=value[key];check(field&&field.writeSupported===false&&field.verified===false&&field.deviceQualified===false,"false settings verification");
            check(["available","unavailable","unsupported","inconsistent"].indexOf(field.status)!==-1,"unknown status");
            check(field.readSupported===(field.status!=="unsupported"),"read capability mismatch");
            if(field.status!=="available")check(field.value===null,"unavailable value fabricated");
            else check(field.readSupported===true&&field.samplesAgree===true,"missing read provenance");
            if(field.status==="inconsistent")check(field.samplesAgree===false,"inconsistent samples fabricated");
        });
        if(value.brightness.status==="available")check(typeof value.brightness.value==="number"&&isFinite(value.brightness.value)&&value.brightness.value>=0&&value.brightness.value<=1,"brightness range");
        check(value.brightness.unit==="normalized_0_1","brightness unit");
        if(value.lowPowerMode.status==="available")check(typeof value.lowPowerMode.value==="boolean","Low Power type");
        ["absoluteVolume","rotationLock","autoBrightness","timezone"].forEach(function(key){check(value[key].status==="unsupported"&&value[key].readSupported===false,"unsupported capability fabricated");});
        check(value.volumeKind==="unsupported_no_audio_route_or_category_observed","volume kind mismatch");
        report.settings=value;
    }catch(error){report.status="FAIL";report.errors.push(String(error.message||error).slice(0,160));}
    var saved=device.writeJSON("qualification/testhost-device-settings.json",report);
    if(!saved||!saved.ok)throw new Error("settings qualification report write failed");
    if(report.status==="FAIL")throw new Error(report.errors.join("; "));
    console.log("S2a read-only observation saved; independent comparison and device qualification pending.");
}());
