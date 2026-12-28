static NSString *a1Request(uint32_t frame,NSString *tail=@"0;;0;;0;;0;;eng;;1;;7;;;;1;;0;;pixel;;0"){
    return [NSString stringWithFormat:@"%u;;%@",frame,tail];
}
static NSString *a1Text(NSDictionary *result){
    NSArray *parts=[result[@"payload"] componentsSeparatedByString:@";;"];
    if(![result[@"ok"] boolValue]||parts.count!=7)return @"";
    NSData *data=[[NSData alloc] initWithBase64EncodedString:parts[0] options:0];return [[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding];
}
static void a1Capture(unsigned first=65,bool patterned=false){
    NSMutableData *gray=[NSMutableData dataWithLength:16];memset(gray.mutableBytes,first,16);
    if(patterned)for(unsigned i=0;i<16;++i)static_cast<uint8_t *>(gray.mutableBytes)[i]=uint8_t(first+i);
    TLinkOCRFrameTransport::Header header;header.width=4;header.height=4;header.stride=4;
    captureFixture.image=TLinkFrameOCR::image(gray,header);assert(captureFixture.image);
    captureFixture.width=4;captureFixture.height=4;captureFixture.bytesPerRow=16;captureFixture.rgbaData=[NSMutableData dataWithLength:64];
}
static void a1AwaitRetirement(size_t helpers,size_t imageBytes,const char *phase){
    // Owner retires its GCD source asynchronously. The source's handler may
    // still retain Resources (including Image charge and compute admission)
    // after the child has been reaped and the request has returned.
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
    for(;;){
        const size_t pending=TLinkVPNHelperChild::pending().load();
        const auto memory=sTLinkVisionMemory.stats();
        if(pending==helpers&&memory.images==imageBytes)return;
        if(std::chrono::steady_clock::now()>=deadline){
            fprintf(stderr,"A1 retirement timeout (%s): helpers=%zu expected=%zu, images=%zu expected=%zu, frames=%zu total=%zu\n",
                phase,pending,helpers,memory.images,imageBytes,memory.frames,memory.total);
            std::abort();
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}
static void a1DeferredRetirementCase(size_t helpers){
    a1AwaitRetirement(helpers,0,"before controlled deferred retirement");
    const size_t baseline=sTLinkVisionMemory.stats().total;
    std::atomic<bool> reaped{false};
    auto charge=sTLinkVisionMemory.reserve(TLinkImageKind::Image,4096);assert(charge);
    auto ops=TLinkVPNHelperChild::posixOps();ops.context=&reaped;
    // Exercise the actual GCD Owner/reaper with a controlled child observation.
    // No system call probes or signals the fixture's synthetic PID.
    ops.probe=[](void *context,int pid,int &status,int &error){
        assert(pid==42);error=0;status=0;
        return static_cast<std::atomic<bool> *>(context)->load()?TLinkVPNHelperChild::Probe::Reaped:TLinkVPNHelperChild::Probe::Running;
    };
    ops.signal=[](void *,int pid,TLinkVPNHelperChild::Signal){assert(pid==42);return 0;};
    {
        TLinkVPNHelperChild::Owner child(ops,charge);assert(child.admitted()&&child.ready());child.adopted(42);
    }
    charge.reset();
    assert(TLinkVPNHelperChild::pending().load()==helpers+1&&sTLinkVisionMemory.stats().images==4096);
    assert(!sTLinkVisionMemory.reserve(TLinkImageKind::Image,64*1024*1024));
    reaped.store(true);
    a1AwaitRetirement(helpers,0,"controlled deferred retirement");
    {
        auto full=sTLinkVisionMemory.reserve(TLinkImageKind::Image,64*1024*1024);assert(full);
    }
    assert(sTLinkVisionMemory.stats().total==baseline);
}
static void ocrFrameCases(){
    using namespace TLinkOCRFrameTransport;
    clearFrames();sTLinkImages.release(0,true);mono+=10000;
    const size_t helpers=TLinkVPNHelperChild::pending().load();
    a1DeferredRetirementCase(helpers);
    TLinkScriptSession *a=session(@"ocr-a"),*b=session(@"ocr-b");
    @autoreleasepool{
        // Typed SDK provider reuses the isolated transport but refuses global
        // wire IDs, invalid ROIs, and results from an evicted snapshot.
        {
            using namespace TLinkJSSDK::Frame;
            a1Capture();
            auto sdkDriver=TLinkSDKFrameDriver(a);assert(sdkDriver&&sdkDriver->ocr&&sdkDriver->validateOCR);
            Run sdk(sdkDriver);const TLinkJSSDK::Frame::Stop okay=[] {return Code::OK;};
            auto first=sdk.capture(5000,okay);assert(first.code==Code::OK);
            const unsigned originalCaptures=captureCalls;
            OCRPlan plan;plan.region={0,0,1,1};plan.scaleUp=1;plan.psm=7;
            const auto recognized=sdk.ocr(first.token,plan,okay);
            assert(recognized.code==Code::OK&&recognized.value.text.find("FRAME A")==0&&recognized.value.confidence==98.25);
            assert(captureCalls==originalCaptures);
            a1AwaitRetirement(helpers,0,"typed OCR success");
            const std::pair<const char *,Code> failures[]={
                {"ocr_model_missing",Code::OCRModelMissing},{"ocr_model_corrupt",Code::OCRModelCorrupt},
                {"ocr_language_unsupported",Code::OCRLanguageUnsupported},{"ocr_engine_init_failed",Code::OCREngineInitFailed}};
            for(const auto &failure:failures){
                setenv("TLINK_A1_FIXTURE_MANAGED_OCR",failure.first,1);
                const auto denied=sdk.ocr(first.token,plan,okay);
                assert(denied.code==failure.second&&denied.value.text.empty()&&captureCalls==originalCaptures);
                a1AwaitRetirement(helpers,0,"typed OCR managed failure");
            }
            unsetenv("TLINK_A1_FIXTURE_MANAGED_OCR");
            OCRPlan invalid=plan;invalid.region.width=5;
            assert(sdk.ocr(first.token,invalid,okay).code==Code::InvalidArgument&&captureCalls==originalCaptures);
            sdkFrameLicensed=NO;assert(sdk.ocr(first.token,plan,okay).code==Code::LicenseRequired);sdkFrameLicensed=YES;
            a1PrepareFault=6;const auto discarded=sdk.ocr(first.token,plan,okay);a1PrepareFault=0;
            assert(discarded.code==Code::Expired&&discarded.value.text.empty()&&captureCalls==originalCaptures);
            sdk.closeAll();a1AwaitRetirement(helpers,0,"typed OCR evicted before publication");
            clearFrames();
        }
        a1Capture();const uint32_t identifier=frameId(TLinkScriptRunOwnedFrameTask(a,66,@"1;;0;;5000"));assert(identifier);
        a1Capture(66);const unsigned captured=captureCalls;
        NSDictionary *reply=TLinkScriptTaskResult(a,91,a1Request(identifier));
        assert([a1Text(reply) hasPrefix:@"FRAME A tiếng Việt 🚦 eng"]&&captureCalls==captured);
        assert([TLinkScriptTaskResult(b,91,a1Request(identifier))[@"raw"] containsString:@"frame_owner_mismatch"]);
        assert([wire(TLinkHandleTesseractOCRCompat(a1Request(identifier))) containsString:@"frame_owner_mismatch"]);
        // Raw entry binds this caller too, never the globally active session.
        assert([a1Text(TLinkTaskResultFromResponseString(TLinkScriptRunTaskForSession(a,91,a1Request(identifier)))) hasPrefix:@"FRAME A"]);
        NSString *whitelist=TLinkBase64String(@"tiếng Việt 🚦");
        NSString *tail=[NSString stringWithFormat:@"1;;1;;1;;1;;vie;;2;;6;;%@;;3;;2;;point;;1000",whitelist];
        UIScreen.mainScreen.scale=3;
        reply=TLinkScriptTaskResult(a,91,a1Request(identifier,tail));
        assert([a1Text(reply) containsString:@"vie tiếng Việt 🚦"]&&[reply[@"raw"] containsString:@"fixture:2:6:3:2:2:2"]);
        UIScreen.mainScreen.scale=2;
        // maxAge=0 retains the OCR-specific 1000ms default; generic frame 0
        // still disables only the extra age limit. TTL is always enforced.
        mono+=1001;assert([TLinkScriptTaskResult(a,91,a1Request(identifier))[@"raw"] containsString:@"frame_too_old"]);
        reply=TLinkScriptTaskResult(a,91,a1Request(identifier,@"0;;0;;1;;1;;eng;;1;;7;;;;1;;0;;pixel;;4000"));assert([reply[@"ok"] boolValue]);
        assert(TLinkOpenScriptFrameRun(a,a.currentRun));
        assert([TLinkScriptTaskResult(a,91,a1Request(identifier))[@"raw"] containsString:@"frame_owner_mismatch"]);
        clearFrames();
        const uint32_t raw=capture(@"1;;0;;5000");assert(raw);
        assert([wire(TLinkHandleTesseractOCRCompat(a1Request(raw))) hasPrefix:@"0;;"]);
        assert([TLinkScriptTaskResult(a,91,a1Request(raw))[@"raw"] containsString:@"frame_owner_mismatch"]);clearFrames();
        a1Capture();const uint32_t fresh=frameId(TLinkScriptRunOwnedFrameTask(a,66,@"1;;0;;5000"));assert(fresh);
        for(NSString *bad in @[@"0;;0;;1;;1;;../eng;;1;;7;;;;1;;0;;pixel;;0",@"2147483648;;0;;1;;1;;eng;;1;;7;;;;1;;0;;pixel;;0",@"0;;0;;1;;1;;eng;;1;;7;;???;;1;;0;;pixel;;0",@"0;;0;;1;;1;;eng;;1;;7;;;;1;;3;;pixel;;0",@"0;;0;;1;;1;;eng;;1;;7;;;;1;;0;;point;;-1"]){
            assert(![TLinkScriptTaskResult(a,91,a1Request(fresh,bad))[@"ok"] boolValue]);
        }
        assert(![TLinkScriptTaskResult(a,91,a1Request(INT_MAX))[@"ok"] boolValue]&&captureCalls==captured+2);
        // Spatial ground truth in addition to the uniform A/B provenance marker:
        // stored point (1,1) at 2x is pixel (2,2), byte 65+2*4+2='K'.
        a1Capture(65,true);const uint32_t patterned=frameId(TLinkScriptRunOwnedFrameTask(a,66,@"1;;0;;5000"));assert(patterned);
        UIScreen.mainScreen.scale=3;
        reply=TLinkScriptTaskResult(a,91,a1Request(patterned,@"1;;1;;1;;1;;eng;;1;;7;;;;1;;0;;point;;1000"));
        UIScreen.mainScreen.scale=2;assert([a1Text(reply) hasPrefix:@"FRAME K"]&&[reply[@"raw"] containsString:@":2:2"]);a1Capture();
        auto cancellation=std::make_shared<TLinkNativeCancellation>();a1Cancellation=cancellation;
        for(unsigned fault=1;fault<=6;++fault){
            if(fault==2)continue;
            a1PrepareFault=fault;
            TLinkNativeBudgetScope scope(std::make_shared<TLinkNativeBudget>(cancellation,0,MaxResult));
            reply=TLinkScriptTaskResult(a,91,a1Request(fresh));
            assert([reply[@"ok"] boolValue]==(fault==6));a1PrepareFault=0;
            cancellation=std::make_shared<TLinkNativeCancellation>();a1Cancellation=cancellation;
        }
        // Release while prepare holds the snapshot leaves source pixels valid.
        assert(!TLinkFrameForId(fresh));
        const uint32_t retained=frameId(TLinkScriptRunOwnedFrameTask(a,66,@"1;;0;;5000"));assert(retained);
        a1AwaitRetirement(helpers,0,"before full Image quota reservation");
        const size_t baseline=sTLinkVisionMemory.stats().total;
        {
            auto full=sTLinkVisionMemory.reserve(TLinkImageKind::Image,64*1024*1024);assert(full);
            assert([TLinkScriptTaskResult(a,91,a1Request(retained))[@"raw"] containsString:@"image_memory_limit"]&&TLinkFrameForId(retained));
        }
        a1AwaitRetirement(helpers,0,"after quota refusal");
        assert(sTLinkVisionMemory.stats().total==baseline);
        {
            NSString *saved=a1Executable;a1Executable=@"/no/such/tlink-a1-worker";
            assert([TLinkScriptTaskResult(a,91,a1Request(retained))[@"raw"] containsString:@"ocr_worker_spawn_failed"]);a1Executable=saved;
        }
        a1AwaitRetirement(helpers,0,"after spawn failure");
        assert(sTLinkVisionMemory.stats().total==baseline);
        for(unsigned fault=1;fault<=2;++fault){
            a1TransportFault=fault;TLinkNativeBudgetScope scope(std::make_shared<TLinkNativeBudget>(cancellation,0,MaxResult));
            assert(![TLinkScriptTaskResult(a,91,a1Request(retained))[@"ok"] boolValue]);a1TransportFault=0;
            cancellation=std::make_shared<TLinkNativeCancellation>();a1Cancellation=cancellation;
        }
        for(const char *mode:{"bad","large","empty","crash"}){
            setenv("TLINK_A1_FIXTURE_WORKER",mode,1);
            assert(![TLinkScriptTaskResult(a,91,a1Request(retained))[@"ok"] boolValue]);
            a1AwaitRetirement(helpers,0,mode);
            assert(sTLinkVisionMemory.stats().total==baseline);
        }
        unsetenv("TLINK_A1_FIXTURE_WORKER");
        a1FinalCancel=true;
        {TLinkNativeBudgetScope scope(std::make_shared<TLinkNativeBudget>(cancellation,0,MaxResult));assert(![TLinkScriptTaskResult(a,91,a1Request(retained))[@"ok"] boolValue]);}
        a1AwaitRetirement(helpers,0,"after final response cancellation");
        a1FinalCancel=false;cancellation=std::make_shared<TLinkNativeCancellation>();a1Cancellation=cancellation;
        setenv("TLINK_A1_FIXTURE_WORKER","hang",1);
        std::thread cancel([cancellation]{std::this_thread::sleep_for(std::chrono::milliseconds(100));cancellation->cancel();});
        {TLinkNativeBudgetScope scope(std::make_shared<TLinkNativeBudget>(cancellation,0,MaxResult));assert(![TLinkScriptTaskResult(a,91,a1Request(retained))[@"ok"] boolValue]);}cancel.join();
        a1AwaitRetirement(helpers,0,"after wait cancellation");
        cancellation=std::make_shared<TLinkNativeCancellation>();a1Cancellation=cancellation;
        {TLinkNativeBudgetScope scope(std::make_shared<TLinkNativeBudget>(cancellation,TLinkNativeDeadline(0.05),MaxResult));assert(![TLinkScriptTaskResult(a,91,a1Request(retained))[@"ok"] boolValue]);}
        a1AwaitRetirement(helpers,0,"after parent deadline");
        const auto began=std::chrono::steady_clock::now();
        assert(![TLinkScriptTaskResult(a,91,a1Request(retained))[@"ok"] boolValue]);
        assert(std::chrono::steady_clock::now()-began>=std::chrono::seconds(2));
        unsetenv("TLINK_A1_FIXTURE_WORKER");
        a1AwaitRetirement(helpers,0,"after local timeout");
        assert(TLinkVPNHelperChild::pending().load()==helpers&&sTLinkVisionMemory.stats().total==baseline);
        a1Cancellation.reset();
        a1PrepareFault=2;reply=TLinkScriptTaskResult(a,91,a1Request(retained));a1PrepareFault=0;assert(![reply[@"ok"] boolValue]);
        mono+=5000;assert(![TLinkScriptTaskResult(a,91,a1Request(retained))[@"ok"] boolValue]);
        assert([TLinkScriptTaskResult(a,91,@"check_langs")[@"payload"] isEqualToString:@"check_langs;;ZW5nLHZpZQ=="]);
        clearFrames();
        // Eviction during preparation holds the exact image/charge as a reader.
        a1Capture();const uint32_t evicted=frameId(TLinkScriptRunOwnedFrameTask(a,66,@"1;;0;;5000"));assert(evicted);
        a1Capture(66);a1PrepareFault=7;
        assert([a1Text(TLinkScriptTaskResult(a,91,a1Request(evicted))) hasPrefix:@"FRAME A"]&&!TLinkFrameForId(evicted));a1PrepareFault=0;clearFrames();
        a1AwaitRetirement(helpers,0,"after eviction with reader");
        // Session generation changes while a real child is alive invalidate the
        // originating request even if its numeric run is immediately reused.
        const uint32_t changing=frameId(TLinkScriptRunOwnedFrameTask(a,66,@"1;;0;;5000"));assert(changing);
        setenv("TLINK_A1_FIXTURE_WORKER","hang",1);
        std::thread reopen([a]{std::this_thread::sleep_for(std::chrono::milliseconds(100));@autoreleasepool{assert(TLinkOpenScriptFrameRun(a,a.currentRun));}});
        assert(![TLinkScriptTaskResult(a,91,a1Request(changing))[@"ok"] boolValue]);reopen.join();unsetenv("TLINK_A1_FIXTURE_WORKER");clearFrames();
    }
    a1AwaitRetirement(helpers,0,"after generation change and pool drain");
    assert(!sTLinkVisionMemory.stats().total&&TLinkVPNHelperChild::pending().load()==helpers);
    // Direct worker ingress tests use real anonymous descriptors and the actual
    // production decoder, before an engine can run.
    for(unsigned fault=0;fault<4;++fault){
        File input,output;assert(input.create()&&output.create());Header h;h.width=2;h.height=2;h.stride=2;h.pixels=4;h.metadata=10;
        uint8_t bytes[HeaderBytes];encode(h,bytes);if(fault==1)bytes[4]=99;
        assert(writeAll(input.get(),bytes,fault==0?8:sizeof(bytes),[]{return false;}));
        if(fault>=2){uint8_t rest[14]={};assert(writeAll(input.get(),rest,fault==2?13:14,[]{return false;}));}
        posix_spawn_file_actions_t actions;assert(!posix_spawn_file_actions_init(&actions));
        assert(!posix_spawn_file_actions_adddup2(&actions,input.get(),InputFD));assert(!posix_spawn_file_actions_adddup2(&actions,output.get(),OutputFD));
        char *const argv[]={(char *)a1Executable.fileSystemRepresentation,(char *)"--tesseract-ocr-worker",nullptr};pid_t pid=-1;
        assert(!posix_spawn(&pid,a1Executable.fileSystemRepresentation,&actions,nullptr,argv,environ));posix_spawn_file_actions_destroy(&actions);
        int status=0;assert(waitpid(pid,&status,0)==pid&&WIFEXITED(status)&&WEXITSTATUS(status)==65);
    }
    initializeCapture();puts("A1 Apple production adapter cases passed: stored FRAME A after B, stored scale, Unicode/options/golden, raw/typed owner and generation isolation, age/TTL, anonymous descriptor faults, prepare/transport/wait/final stop, malformed/oversized/crashed worker and retained resources.");
}
