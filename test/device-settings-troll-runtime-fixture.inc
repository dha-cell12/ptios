static void trollDeviceSettingsCases(){
    TLinkScriptSession *owner=session(@"settings-owner");effectSession=owner;
    const auto before=sTLinkVisionMemory.stats();
    auto request=[&]{return TLinkSettingsDecode(TLinkScriptTaskResult(owner,25,@"settings_read_v1"));};
    NSDictionary *reply=request();assert([reply[@"ok"] boolValue]);
    assert([reply[@"settings"][@"runtime"] isEqual:@"streamd"]&&[reply[@"settings"][@"readOnly"] boolValue]);
    assert([reply[@"settings"][@"brightness"][@"status"] isEqual:@"unsupported"]&&![reply[@"settings"][@"brightness"][@"readSupported"] boolValue]);
    assert([TLinkScriptRunTaskForSession(owner,25,@"settings_read_v1") hasPrefix:@"0;;"]);
    stopDuringSuccess=true;reply=request();stopDuringSuccess=false;owner.stopRequested=NO;
    assert(![reply[@"ok"] boolValue]&&[reply[@"error"] isEqual:@"frame_cancelled"]&&!sTLinkFrameRequestOwner);
    owner.frameRunOpen=NO;assert(![request()[@"ok"] boolValue]);assert(TLinkOpenScriptFrameRun(owner,2));
    for(unsigned fault=1;fault<=3;++fault){successFault=fault;reply=request();successFault=0;assert(![reply[@"ok"] boolValue]&&!sTLinkFrameRequestOwner);}
    {auto parent=std::make_shared<TLinkNativeBudget>(nullptr,1,16384);TLinkNativeBudgetScope scope(parent);
        assert(![request()[@"ok"] boolValue]&&TLinkCurrentNativeBudget()==parent);}
    assert(sTLinkVisionMemory.stats().total==before.total&&!TLinkDeviceSettings::pending());effectSession=nil;
    puts("S2a TrollStore passed: current TaskResult/entry/settings branch, raw alias caller ownership, final-response stop, closed run/parent deadline/response faults and TLS/admission restoration. Device settings remain unqualified.");
}
