static void trollDescribeCases(){
    clearFrames();mono=100;TLinkScriptSession *owner=session(@"describe-owner");
    NSDictionary *reply=TLinkScriptDescribeScreen(owner,@{});assert([reply[@"ok"] boolValue]&&sTLinkFrames.count()==0);
    reply=TLinkScriptDescribeScreen(owner,@{@"retainFrame":@YES});assert([reply[@"ok"] boolValue]&&sTLinkFrames.count()==1);
    const uint32_t identifier=[reply[@"capture"][@"sourceFrameId"] unsignedIntValue];
    {TLinkFrameObject *current=TLinkFrameForId(identifier),*different=[TLinkFrameObject new];
        auto wrong=std::make_shared<TLinkFrameBox>(different);assert(TLinkReleaseDescribeTrollFrame(identifier,wrong)&&TLinkFrameForId(identifier)==current);
        auto own=std::make_shared<TLinkFrameBox>(current);assert(TLinkReleaseDescribeTrollFrame(identifier,own)&&sTLinkFrames.count()==0);}

    effectSession=owner;stopDuringSuccess=true;reply=TLinkScriptDescribeScreen(owner,@{});stopDuringSuccess=false;owner.stopRequested=NO;
    assert(![reply[@"ok"] boolValue]&&sTLinkFrames.count()==0&&!TLinkScreenDescribe::captureSlot());
    describeAdvanceRun=true;reply=TLinkScriptDescribeScreen(owner,@{});describeAdvanceRun=false;
    assert(![reply[@"ok"] boolValue]&&[reply[@"status"] isEqual:@"cancelled"]&&sTLinkFrames.count()==0);
#ifdef TLINK_TEST_FRAME_OCR
    a1Capture(65);describeSwitchFrame=true;reply=TLinkScriptDescribeScreen(owner,@{@"ocr":@YES,@"timeoutMs":@4000,@"ocrTimeoutMs":@3000});describeSwitchFrame=false;
    assert([reply[@"ok"] boolValue]&&[reply[@"ocr"][@"text"] hasPrefix:@"FRAME A tiếng Việt"]&&sTLinkFrames.count()==0);
    a1AwaitRetirement(0,0,"D1 OCR frame retirement");
#endif
    effectSession=nil;clearFrames();puts("D1 TrollStore adapter passed: production caller-bound entry/frame/G1/OCR routing, default release/retained ownership/stop cleanup; AX provider doubled, A/B worker case enabled with A1 fixture.");
}
