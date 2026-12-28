// S1 opt-in read-only qualification. Never changes monitoring or system settings.
(function(){
    var report={schema:"tlink_system_status_qualification_v1",status:"PARTIAL",device_verified:false,qualification_complete:false,errors:[],systemStatus:null};
    function check(condition,message){if(!condition)throw new Error(message);}
    try{
        check(typeof device.systemStatus==="function","systemStatus API unavailable");
        var reply=device.systemStatus();check(reply&&reply.ok&&reply.systemStatus,"systemStatus request failed");
        var value=reply.systemStatus;
        check(value.schema==="system_status_v1"&&value.version===1,"schema mismatch");
        check(value.atomic===false&&value.cache==="none"&&value.status==="partial","false completeness claim");
        check(value.completedMonoMs>=value.startedMonoMs,"invalid timestamps");
        check(value.byteEncoding==="uint64_decimal_string","byte encoding mismatch");
        [value.memory.physicalBytes].forEach(function(field){check(field.unit==="byte","memory unit");if(field.status==="available")check(typeof field.value==="string"&&/^[0-9]{1,20}$/.test(field.value),"memory precision");});
        check(value.memory.availableBytes.status==="unsupported"&&value.memory.availableBytes.value===null,"available RAM fabricated");
        check(value.uptime.unit==="second","uptime unit");
        if(value.storage.status==="available")["totalBytes","freeBytes","availableBytes"].forEach(function(key){check(typeof value.storage[key]==="string"&&/^[0-9]{1,20}$/.test(value.storage[key]),"disk precision");});
        check(value.storage.unit==="byte","disk unit");
        if(value.battery.monitoringEnabled.value===false)check(value.battery.levelPercent.value===null&&value.battery.charging.value===null,"disabled battery fabricated");
        value.services.forEach(function(service){if(service.source==="not_observed")check(service.status==="unknown"&&service.observedMonoMs===null&&!service.verified,"peer freshness fabricated");});
        function privacy(object){if(!object||typeof object!=="object")return;Object.keys(object).forEach(function(key){check(!/^(idfv|serial|serialNumber|identifierForVendor|imei|udid|account|hostName|userName|deviceName)$/i.test(key),"private identifier field");privacy(object[key]);});}
        privacy(value);report.systemStatus=value;
    }catch(error){report.status="FAIL";report.errors.push(String(error.message||error).slice(0,160));}
    var saved=device.writeJSON("qualification/testhost-system-status.json",report);
    if(!saved||!saved.ok)throw new Error("system status report write failed");
    if(report.status==="FAIL")throw new Error(report.errors.join("; "));
    console.log("S1 read-only observation saved; independent device comparison and qualification remain pending.");
}());
