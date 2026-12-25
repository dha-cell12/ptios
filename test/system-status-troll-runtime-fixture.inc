static void trollSystemStatusCases(){
    TLinkScriptSession *owner=session(@"status-owner");effectSession=owner;
    NSDictionary *transportReply=nil;
    auto request=[&]{transportReply=TLinkScriptTaskResult(owner,25,@"status_v1");return TLinkSystemStatusDecode(transportReply);};
    NSDictionary *reply=request();assert([reply[@"ok"] boolValue]);
    assert([reply[@"systemStatus"][@"runtime"][@"role"] isEqual:@"streamd"]&&!sTLinkFrameRequestOwner);
    const auto before=sTLinkVisionMemory.stats();
    stopDuringSuccess=true;reply=request();stopDuringSuccess=false;owner.stopRequested=NO;
    assert(![reply[@"ok"] boolValue]&&[reply[@"error"] isEqual:@"frame_cancelled"]&&!sTLinkFrameRequestOwner);
    // Keep the legacy raw TaskResult contract; only the typed status view is normalized.
    assert([transportReply[@"raw"] isEqual:@"-1;;frame_cancelled"]&&[transportReply[@"error"] isEqual:@";frame_cancelled"]);
    assert([reply[@"raw"] isEqual:transportReply[@"raw"]]&&[reply[@"payload"] isEqual:transportReply[@"payload"]]);
    owner.frameRunOpen=NO;assert(![request()[@"ok"] boolValue]);assert(TLinkOpenScriptFrameRun(owner,2));
    auto parent=std::make_shared<TLinkNativeBudget>(nullptr,1,16384);{
        TLinkNativeBudgetScope scope(parent);assert(![request()[@"ok"] boolValue]);assert(TLinkCurrentNativeBudget()==parent);
    }
    for(unsigned fault=1;fault<=3;++fault){successFault=fault;reply=request();successFault=0;assert(![reply[@"ok"] boolValue]&&!sTLinkFrameRequestOwner);}
    assert(sTLinkVisionMemory.stats().total==before.total&&!TLinkSystemStatus::pending());
    effectSession=nil;
    puts("S1 TrollStore passed: current TaskResult/entry/status branch with caller run ownership, final-response stop, closed run/parent deadline/response faults, no image charges or owner/admission leaks. Device pending.");
}
