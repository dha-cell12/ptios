static void trollGeometryCases(){
    clearFrames();mono=100;TLinkScriptSession *owner=session(@"geometry-owner"),*other=session(@"geometry-other");
    NSDictionary *captured=TLinkScriptTaskResult(owner,66,@"1;;1;;5000");assert([captured[@"ok"] boolValue]);
    const uint32_t identifier=frameId(captured[@"raw"]);assert(identifier);
    TLinkFrameObject *held=TLinkFrameForId(identifier);assert(held&&held->geometry.captured&&held->geometry.pixels.width==2);
    NSString *body=TLinkGeometryBody(@{@"frameId":@(identifier),@"convert":@{@"from":@"normalized",@"to":@"capture_pixels",@"point":@[@0.5,@0.5]}});
    NSDictionary *result=TLinkGeometryDecodeResult(TLinkScriptTaskResult(owner,25,body));assert([result[@"ok"] boolValue]);
    assert([result[@"geometry"][@"converted"][0] intValue]==1&&[result[@"geometry"][@"converted"][1] intValue]==1);
    assert([result[@"geometry"][@"orientation"] isEqual:@"unknown"]);
    assert(![TLinkScriptTaskResult(other,25,body)[@"ok"] boolValue]);
    assert([TLinkScriptRunTask(25,body) containsString:@"frame_owner_mismatch"]);
    assert([TLinkScriptRunTaskForSession(owner,25,body) hasPrefix:@"0;;"]); // raw alias carries caller
    {TLinkNativeBudgetScope scope(std::make_shared<TLinkNativeBudget>(nullptr,0,32));
        assert(![TLinkScriptTaskResult(owner,25,body)[@"ok"] boolValue]);}
    {auto cancellation=std::make_shared<TLinkNativeCancellation>();cancellation->cancel();
        TLinkNativeBudgetScope scope(std::make_shared<TLinkNativeBudget>(cancellation,0,16384));
        assert(![TLinkScriptTaskResult(owner,25,body)[@"ok"] boolValue]);}
    effectSession=owner;stopDuringSuccess=true;result=TLinkScriptTaskResult(owner,25,body);stopDuringSuccess=false;
    assert(![result[@"ok"] boolValue]);owner.stopRequested=NO;
    for(unsigned fault=1;fault<=2;++fault){successFault=fault;result=TLinkScriptTaskResult(owner,25,body);successFault=0;
        assert(![result[@"ok"] boolValue]&&!sTLinkFrameRequestOwner&&!sTLinkFrameReadScope);}
    mono=1600;assert([TLinkScriptTaskResult(owner,25,body)[@"ok"] boolValue]);
    NSString *aged=TLinkGeometryBody(@{@"frameId":@(identifier),@"maxAgeMs":@1000});
    assert(![TLinkScriptTaskResult(owner,25,aged)[@"ok"] boolValue]);
    assert(TLinkOpenScriptFrameRun(owner,2));assert(![TLinkScriptTaskResult(owner,25,body)[@"ok"] boolValue]);
    mono=5100;assert(![TLinkScriptTaskResult(owner,25,body)[@"ok"] boolValue]);assert(held->geometry.pixels.width==2);
    clearFrames();held=nil;effectSession=nil;
    puts("G1 TrollStore adapter passed: production capture/entry/TaskResult/raw owner binding, stored pixels, generation/stop/TTL/max-age/output/faults and TLS restoration.");
}
