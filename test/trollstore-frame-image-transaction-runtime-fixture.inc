// A0: task 48 production branches, real CG crop/PNG decode/JSCore bindings;
// screen/render and response timing are controlled providers, not a new backend.
static unsigned a0DecodeFault=0,a0LateEffect=0;
static bool a0CloseOnDecode=false;
static dispatch_semaphore_t a0DecodeEntered,a0DecodeResume;
static NSString *a0ImagePath;
static void A0DecodeEffect(){
    if(a0DecodeEntered){dispatch_semaphore_signal(a0DecodeEntered);assert(dispatch_semaphore_wait(a0DecodeResume,dispatch_time(DISPATCH_TIME_NOW,2*NSEC_PER_SEC))==0);}
    if(a0DecodeFault==1)[NSException raise:@"fixture" format:@"decode"];
    if(a0DecodeFault==2)throw std::runtime_error("decode");
    if(a0CloseOnDecode){TLinkReleaseScriptFrameOwner(effectSession,YES,NO);assert(TLinkOpenScriptFrameRun(effectSession,effectSession.currentRun+1));}
}
static bool A0DecodeRefused(){return a0DecodeFault==3;}
@interface A0CommittedResponse:NSData
@property(nonatomic,strong) NSData *backing;
@property(nonatomic,strong) TLinkScriptSession *session;
@property(nonatomic,assign) unsigned effect;
@property(nonatomic,assign) BOOL fired;
@end
@implementation A0CommittedResponse
- (NSUInteger)length{
    // First response-length read occurs in the production script transport,
    // after the store callback and eviction committed, before scope returns.
    if(!self.fired&&self.effect){
        self.fired=YES;
        if(self.effect==1){@synchronized(self.session){self.session.stopRequested=YES;}}
        if(self.effect==2){TLinkReleaseScriptFrameOwner(self.session,YES,NO);assert(TLinkOpenScriptFrameRun(self.session,self.session.currentRun+1));}
    }
    return self.backing.length;
}
- (const void *)bytes{return self.backing.bytes;}
@end
static NSData *A0PrepareResponse(NSData *data){
    if(!a0LateEffect)return data;
    A0CommittedResponse *value=[A0CommittedResponse new];value.backing=data;value.session=effectSession;value.effect=a0LateEffect;return value;
}
static NSString *a0Body(unsigned action){
    return action==1?@"1;;0;;0;;2;;2":[@"2;;" stringByAppendingString:a0ImagePath];
}
static NSDictionary *a0Call(TLinkScriptSession *owner,unsigned action){return TLinkScriptTaskResult(owner,48,a0Body(action));}
static void a0AssertFailureAt(NSDictionary *reply,unsigned line,const char *call){
    const bool failed=![reply[@"ok"] boolValue];
    if(!failed)fprintf(stderr,"A0 expected failure at line %u (%s), received: %s\n",line,call,reply.description.UTF8String?:"<nil>");
    assert(failed);
}
#define a0AssertFailure(reply) a0AssertFailureAt((reply),__LINE__,#reply)
static void a0Reset(TLinkScriptSession *owner){
    successFault=0;renderFault=0;a0DecodeFault=0;a0LateEffect=0;
    failRGBA=false;stopDuringCapture=false;stopDuringRender=false;stopDuringSuccess=false;
    closeDuringCapture=false;advanceRunDuringCapture=false;a0CloseOnDecode=false;a0FailCrop=false;
    owner.stopRequested=NO;assert(TLinkOpenScriptFrameRun(owner,owner.currentRun));
}
static void a0CreatePNG(){
    a0ImagePath=[NSTemporaryDirectory() stringByAppendingPathComponent:[[NSUUID UUID].UUIDString stringByAppendingString:@".png"]];
    CGImageDestinationRef writer=CGImageDestinationCreateWithURL((__bridge CFURLRef)[NSURL fileURLWithPath:a0ImagePath],CFSTR("public.png"),1,nullptr);assert(writer);
    CGImageDestinationAddImage(writer,captureFixture.image.CGImage,nullptr);
    const bool wrote=CGImageDestinationFinalize(writer);CFRelease(writer);assert(wrote);
}
static void a0FailureCases(TLinkScriptSession *owner,unsigned action){
    const size_t before=sTLinkImages.count();const unsigned captures=captureCalls;
    owner.stopRequested=YES;a0AssertFailure(a0Call(owner,action));assert(captureCalls==captures);
    a0Reset(owner);
    if(action==1){
        stopDuringCapture=true;a0AssertFailure(a0Call(owner,action));a0Reset(owner);
        captureFixture.result=CaptureResultFail;a0AssertFailure(a0Call(owner,action));captureFixture.result=0;
        a0FailCrop=true;NSDictionary *cropFailed=a0Call(owner,action);a0AssertFailure(cropFailed);
        assert([cropFailed[@"raw"] containsString:@"crop_failed"]);a0Reset(owner);
    }else{
        for(unsigned fault=1;fault<=3;++fault){a0DecodeFault=fault;a0AssertFailure(a0Call(owner,action));a0Reset(owner);}
        a0AssertFailure(TLinkScriptTaskResult(owner,48,@"2;;/nonexistent/tlink-a0-test-image.png"));
    }
    for(unsigned fault=1;fault<=2;++fault){renderFault=fault;a0AssertFailure(a0Call(owner,action));a0Reset(owner);}
    failRGBA=true;a0AssertFailure(a0Call(owner,action));a0Reset(owner);
    stopDuringRender=true;a0AssertFailure(a0Call(owner,action));a0Reset(owner);
    for(unsigned fault=1;fault<=3;++fault){
        successFault=fault;NSDictionary *reply=a0Call(owner,action);a0AssertFailure(reply);
        if(fault!=3)assert([reply[@"raw"] containsString:@"frame_processing_failed"]);
        a0Reset(owner);
    }
    stopDuringSuccess=true;a0AssertFailure(a0Call(owner,action));a0Reset(owner);
    if(action==1){closeDuringCapture=true;advanceRunDuringCapture=true;}
    else a0CloseOnDecode=true;
    a0AssertFailure(a0Call(owner,action));a0Reset(owner);
    {
        auto cancellation=std::make_shared<TLinkNativeCancellation>();cancellation->cancel();
        auto parent=std::make_shared<TLinkNativeBudget>(cancellation,0,4096);
        TLinkNativeBudgetScope scope(parent);a0AssertFailure(a0Call(owner,action));assert(TLinkCurrentNativeBudget()==parent);
    }
    {
        auto parent=std::make_shared<TLinkNativeBudget>(nullptr,1,4096);
        TLinkNativeBudgetScope scope(parent);a0AssertFailure(a0Call(owner,action));assert(TLinkCurrentNativeBudget()==parent);
    }
    {
        cancelInRender=std::make_shared<TLinkNativeCancellation>();
        auto parent=std::make_shared<TLinkNativeBudget>(cancelInRender,0,4096);
        TLinkNativeBudgetScope scope(parent);a0AssertFailure(a0Call(owner,action));assert(TLinkCurrentNativeBudget()==parent);
        cancelInRender.reset();
    }
    assert(sTLinkImages.count()==before&&!sTLinkFrameRequestOwner&&!sTLinkFrameReadScope);
}
static void a0FullStoreCases(TLinkScriptSession *owner,unsigned action){
    @autoreleasepool{
        std::array<uint32_t,64> identifiers;
        imageRenderValue=0x5a;
        for(auto &identifier:identifiers){NSDictionary *r=a0Call(owner,action);assert([r[@"ok"] boolValue]);identifier=frameId(r[@"raw"]);}
        TLinkImageObject *held=TLinkImageForId(identifiers[0]);assert(held);
        const size_t baseline=sTLinkVisionMemory.stats().images;
        const uint8_t *original=(const uint8_t *)held.rgbaData.bytes;assert(original[0]==0x5a);
        imageRenderValue=0xa5;
        auto check=[&]{
            assert(sTLinkImages.count()==64&&sTLinkVisionMemory.stats().images==baseline);
            for(auto identifier:identifiers){TLinkImageObject *value=TLinkImageForId(identifier);assert(value&&((const uint8_t *)value.rgbaData.bytes)[0]==0x5a);}
        };
        {
            auto full=sTLinkVisionMemory.reserve(TLinkImageKind::Image,64*1024*1024-baseline);assert(full);
            a0AssertFailure(a0Call(owner,action));
            for(auto identifier:identifiers)assert(TLinkImageForId(identifier));
        }
        check();a0FailureCases(owner,action);check();
        a0LateEffect=1;
        NSDictionary *accepted=a0Call(owner,action);a0LateEffect=0;
        assert([accepted[@"ok"] boolValue]&&owner.stopRequested);
        TLinkImageObject *candidate=TLinkImageForId(frameId(accepted[@"raw"]));assert(candidate);
        assert(!TLinkImageForId(identifiers[0])&&TLinkImageForId(identifiers[1])); // Same clock: smallest ID loses.
        assert(original[0]==0x5a&&((const uint8_t *)candidate.rgbaData.bytes)[0]==0xa5);
        assert(sTLinkVisionMemory.stats().images==baseline+candidate->payloadCharge->bytes());
        assert([TLinkScriptTaskResult(owner,48,@"3;;all")[@"ok"] boolValue]);
        assert(sTLinkImages.count()==0&&held->payloadCharge&&candidate->payloadCharge);
        a0Reset(owner);
    }
    assert(sTLinkVisionMemory.stats().total==0);
}
static void a0InFlightGenerationCases(TLinkScriptSession *owner,unsigned action){
    dispatch_semaphore_t entered=dispatch_semaphore_create(0),resume=dispatch_semaphore_create(0);
    if(action==1){captureEntered=entered;captureResume=resume;}
    else {a0DecodeEntered=entered;a0DecodeResume=resume;}
    __strong NSDictionary *result=nil;
    std::thread request([&]{@autoreleasepool{result=a0Call(owner,action);}});
    assert(dispatch_semaphore_wait(entered,dispatch_time(DISPATCH_TIME_NOW,2*NSEC_PER_SEC))==0);
    TLinkReleaseScriptFrameOwner(owner,YES,NO);assert(TLinkOpenScriptFrameRun(owner,owner.currentRun));
    dispatch_semaphore_signal(resume);request.join();
    captureEntered=nil;captureResume=nil;a0DecodeEntered=nil;a0DecodeResume=nil;
    a0AssertFailure(result);assert(sTLinkImages.count()==0&&sTLinkVisionMemory.stats().images==0);
}
static void a0BindingAndCommitCases(TLinkScriptSession *owner){
    JSContext *context=[JSContext new];__weak TLinkScriptSession *weakSession=owner;
    NSMutableDictionary *device=[NSMutableDictionary dictionary];
#include "FrameImageBindingsUnderTest.inc"
    NSDictionary *(^openImage)(NSString *)=(NSDictionary *(^)(NSString *))device[@"openImage"];
    NSDictionary *(^captureImage)(double,double,double,double)=(NSDictionary *(^)(double,double,double,double))device[@"captureImage"];
    NSDictionary *(^releaseImage)(double)=(NSDictionary *(^)(double))device[@"releaseImage"];
    NSString *(^raw)(double,JSValue *)=(NSString *(^)(double,JSValue *))device[@"task"];
    NSDictionary *(^taskResult)(double,JSValue *)=(NSDictionary *(^)(double,JSValue *))device[@"taskResult"];
    NSDictionary *(^runTask)(double,JSValue *)=(NSDictionary *(^)(double,JSValue *))device[@"runTask"];
    @autoreleasepool{
        // Existing clamp policy accepts an origin beyond the image edge. It
        // produces the last pixel, rather than refusing this valid transaction.
        NSDictionary *clamped=captureImage(9,9,1,1);
        assert([clamped[@"ok"] boolValue]&&[clamped[@"width"] intValue]==1&&[clamped[@"height"] intValue]==1);
        assert([releaseImage([clamped[@"id"] doubleValue])[@"ok"] boolValue]);
    }
    for(unsigned action=1;action<=2;++action){
        for(unsigned effect=1;effect<=2;++effect){@autoreleasepool{
            a0LateEffect=effect;
            NSDictionary *reply=action==1?captureImage(0,0,2,2):openImage(a0ImagePath);
            a0LateEffect=0;assert([reply[@"ok"] boolValue]&&[reply[@"id"] unsignedIntValue]);
            assert([reply[@"width"] intValue]==2&&[reply[@"height"] intValue]==2);
            assert(TLinkImageForId([reply[@"id"] unsignedIntValue]));
            if(effect==1)assert(owner.stopRequested);
            assert([releaseImage([reply[@"id"] doubleValue])[@"ok"] boolValue]);a0Reset(owner);
        }}
        @autoreleasepool{
            JSValue *body=[JSValue valueWithObject:a0Body(action) inContext:context];
            NSString *reply=raw(48,body);const uint32_t identifier=frameId(reply);assert(identifier);
            assert(TLinkImageForId(identifier)->payloadCharge); // Legacy raw does not infer a global owner.
            owner.stopRequested=YES;
            JSValue *cleanup=[JSValue valueWithObject:@"3;;all" inContext:context];
            assert([raw(48,cleanup) containsString:@"script_stop_requested"]);
            a0AssertFailure(taskResult(48,cleanup));a0AssertFailure(runTask(48,cleanup));
            assert([releaseImage(identifier)[@"ok"] boolValue]);a0Reset(owner);
            assert([taskResult(48,body)[@"ok"] boolValue]&&[runTask(48,body)[@"ok"] boolValue]);
            assert([TLinkScriptTaskResult(owner,48,@"3;;scoped")[@"ok"] boolValue]);
        }
    }
    owner.stopRequested=YES;
    assert([TLinkScriptTaskResult(owner,67,@"all")[@"ok"] boolValue]);
    assert([TLinkScriptTaskResult(owner,67,@"scoped")[@"ok"] boolValue]);
    a0Reset(owner);assert(sTLinkImages.count()==0);
}
static void imageTransactionCases(){
    mono+=10000;TLinkScriptSession *owner=session(@"A0");effectSession=owner;a0CreatePNG();
    for(unsigned action=1;action<=2;++action){a0FullStoreCases(owner,action);a0InFlightGenerationCases(owner,action);}
    a0BindingAndCommitCases(owner);
    assert(sTLinkVisionMemory.stats().total==0);
    std::vector<std::thread> workers;
    for(unsigned n=0;n<8;++n)workers.emplace_back([n]{@autoreleasepool{
        TLinkScriptSession *value=session([NSString stringWithFormat:@"A0-%u",n]);
        for(unsigned i=0;i<32;++i){@autoreleasepool{
            NSDictionary *reply=a0Call(value,1+i%2);
            assert([reply[@"ok"] boolValue]||[reply[@"raw"] containsString:@"image_compute_busy"]);
        }}
    }});
    for(auto &worker:workers){worker.join();}
    sTLinkImages.release(0,true);assert(sTLinkVisionMemory.stats().total==0);
    assert([[NSFileManager defaultManager] removeItemAtPath:a0ImagePath error:nil]);
    a0ImagePath=nil;imageRenderValue=0;effectSession=nil;
    puts("A0 Image transaction Foundation: actual task-48 dispatcher/action 1+2, CG crop/PNG decode, real JSCore typed/raw cleanup contracts, pre/post-commit stop/generation, full 64-image quota/fault rollback, unchanged held pixels/charges and concurrent admission passed. UIKit/device qualification pending.");
}
#undef a0AssertFailure
