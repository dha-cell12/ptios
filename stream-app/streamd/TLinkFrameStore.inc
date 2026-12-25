// Store metadata and timer mutations never hold the task/main queue. Payload
// charges live in the ARC objects, including readers after removal from a store.
static const NSUInteger kTLinkMaxImageObjects=64,kTLinkMaxFrameObjects=4;
static const uint64_t kTLinkDefaultFrameTtlMs=1000,kTLinkHardFrameTtlMs=5000;
struct TLinkFrameBox {__strong TLinkFrameObject *value;explicit TLinkFrameBox(TLinkFrameObject *v):value(v){}};
struct TLinkImageBox {__strong TLinkImageObject *value;explicit TLinkImageBox(TLinkImageObject *v):value(v){}};
static TLinkFrameLifecycle::Store<std::shared_ptr<TLinkFrameBox>> sTLinkFrames(kTLinkMaxFrameObjects);
static TLinkFrameLifecycle::Store<std::shared_ptr<TLinkImageBox>> sTLinkImages(kTLinkMaxImageObjects);
static TLinkImageMemory sTLinkVisionMemory(96*1024*1024,64*1024*1024,128*1024*1024);
static TLinkImageComputeGate sTLinkVisionCompute;
static uint64_t TLinkFrameNowMs(){return TLinkHelperIO::nowMs();}
struct TLinkFrameRequestOwner {
    TLinkFrameLifecycle::Owner owner;
    __strong TLinkScriptSession *session;
    NSInteger run;
    uint64_t generation;
    bool imagePublicationCommitted=false;
    TLinkFrameLifecycle::RequestStop stop;
    explicit TLinkFrameRequestOwner(TLinkScriptSession *value):session(value),run(0),generation(0),stop(TLinkCurrentNativeBudget()){
        if(value){@synchronized(value){
            owner.session=[value.sessionId UTF8String]?:"";run=value.currentRun;
            owner.run=std::to_string((long long)run);owner.runtime="trollstore";
            generation=value.frameRunGeneration;
        }}
    }
    bool stopped(){return stop.stopped([&]{
        if(!session)return true;
        @synchronized(session){return !owner.valid()||!generation||!session.frameRunOpen||session.stopRequested||
            session.currentRun!=run||session.frameRunGeneration!=generation;}
    });}
};
static thread_local TLinkFrameRequestOwner *sTLinkFrameRequestOwner=nullptr;
struct TLinkFrameReadScope;
static thread_local TLinkFrameReadScope *sTLinkFrameReadScope=nullptr;
struct TLinkFrameReadScope {
    __strong TLinkFrameObject *frame;uint64_t maxAgeMs;TLinkFrameReadScope *previous;bool expired=false;
    TLinkFrameReadScope(TLinkFrameObject *value,uint64_t age):frame(value),maxAgeMs(age),previous(sTLinkFrameReadScope){sTLinkFrameReadScope=this;}
    ~TLinkFrameReadScope(){sTLinkFrameReadScope=previous;}
    TLinkFrameReadScope(const TLinkFrameReadScope &)=delete;
    TLinkFrameReadScope &operator=(const TLinkFrameReadScope &)=delete;
};
static BOOL TLinkFrameStopped(){
    for(auto read=sTLinkFrameReadScope;read;read=read->previous){
        if(read->frame&&!TLinkFrameLifecycle::fresh(read->frame.createdMonoMs,read->frame.expiresMonoMs,TLinkFrameNowMs(),read->maxAgeMs))read->expired=true;
        if(read->expired)return YES;
    }
    return (sTLinkFrameRequestOwner&&sTLinkFrameRequestOwner->stopped())||TLinkNativeStopped();
}
static BOOL TLinkOpenScriptFrameRun(TLinkScriptSession *session,NSInteger run){
    @synchronized(session){
        if(session.stopRequested||session.frameRunGeneration==UINT64_MAX){session.frameRunOpen=NO;return NO;}
        ++session.frameRunGeneration;session.currentRun=run;session.frameRunOpen=YES;return YES;
    }
}
static NSString *TLinkScriptRunOwnedFrameTask(TLinkScriptSession *session,int task,NSString *body){
    try{@try{
        TLinkFrameRequestOwner owner(session);const auto previous=sTLinkFrameRequestOwner;
        sTLinkFrameRequestOwner=&owner;
        @try{
            const BOOL cleanup=TLinkFrameCleanupTask(task,body);
            if(!cleanup&&TLinkFrameStopped())return @"-1;;frame_cancelled";
            NSString *result=nil;
            if(TLinkSystemStatusTask(task,body))result=TLinkScriptRunTask(task,body);
            else if(TLinkDeviceSettingsTask(task,body))result=TLinkScriptRunTask(task,body);
            else if(TLinkGeometryTask(task,body))result=TLinkScriptRunTask(task,body);
            else result=task==91?TLinkScriptRunTask(task,body):TLinkScriptRunTaskForSession(session,task,body);
            // Frame capture and image action 1/2 commit a prepared response with
            // eviction. A later stop cannot revoke that completed publication.
            const bool committed=task==66||(task==48&&owner.imagePublicationCommitted);
            if(!cleanup&&!committed&&TLinkFrameStopped())return @"-1;;frame_cancelled";
            return result;
        }
        @finally{sTLinkFrameRequestOwner=previous;}
    }@catch(NSException *exception){(void)exception;return @"-1;;frame_processing_failed";}}
    catch(...){return @"-1;;frame_processing_failed";}
}
static TLinkFrameLifecycle::Owner TLinkCurrentFrameOwner(){return sTLinkFrameRequestOwner?sTLinkFrameRequestOwner->owner:TLinkFrameLifecycle::Owner{};}
static void TLinkRearmFrameExpiry();
static dispatch_source_t sTLinkFrameExpiryTimer;
static BOOL TLinkEnsureFrameTimer(){
    @synchronized([TLinkFrameObject class]){
        if(sTLinkFrameExpiryTimer)return YES;
        dispatch_queue_t queue=dispatch_queue_create("com.tlinkauto.streamd.frame-expiry",DISPATCH_QUEUE_SERIAL);
        dispatch_source_t timer=dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER,0,0,queue);
        if(!timer)return NO;
        dispatch_source_set_event_handler(timer,^{@autoreleasepool{
            sTLinkFrames.expire(TLinkFrameNowMs());TLinkRearmFrameExpiry();
        }});
        dispatch_source_set_timer(timer,DISPATCH_TIME_FOREVER,DISPATCH_TIME_FOREVER,NSEC_PER_MSEC);
        sTLinkFrameExpiryTimer=timer;dispatch_resume(timer);return YES;
    }
}
static void TLinkRearmFrameExpiry(){
    @synchronized([TLinkFrameObject class]){
        if(!sTLinkFrameExpiryTimer)return;
        const uint64_t next=sTLinkFrames.nextExpiry(),now=TLinkFrameNowMs();
        const bool empty=sTLinkFrames.count()==0;
        const uint64_t delay=next<=now?0:std::min(next-now,kTLinkHardFrameTtlMs);
        dispatch_source_set_timer(sTLinkFrameExpiryTimer,empty?DISPATCH_TIME_FOREVER:
            dispatch_time(DISPATCH_TIME_NOW,(int64_t)delay*NSEC_PER_MSEC),DISPATCH_TIME_FOREVER,NSEC_PER_MSEC);
    }
}
static NSUInteger TLinkReleaseScriptFrameOwner(TLinkScriptSession *session,BOOL closeRun,BOOL allRuns){
    if(!session)return 0;
    try{@try{
        TLinkFrameLifecycle::Owner owner;
        @synchronized(session){
            if(closeRun){session.frameRunOpen=NO;if(session.frameRunGeneration!=UINT64_MAX)++session.frameRunGeneration;}
            owner.session=[session.sessionId UTF8String]?:"";
            owner.run=std::to_string((long long)session.currentRun);owner.runtime="trollstore";
        }
        const size_t removed=sTLinkFrames.release(0,true,&owner,allRuns);
        TLinkRearmFrameExpiry();return removed;
    }@catch(NSException *exception){(void)exception;return NSNotFound;}}
    catch(...){return NSNotFound;}
}
static void TLinkEnsureVisionStores(){} // Stores are constructed once, not lazily raced.
static TLinkImageObject *TLinkImageForId(uint32_t imageId){auto value=sTLinkImages.snapshot(imageId,TLinkFrameNowMs());return value?value->value:nil;}
static TLinkFrameObject *TLinkFrameForId(uint32_t frameId){
    @synchronized([TLinkFrameObject class]){auto value=sTLinkFrames.snapshot(frameId,TLinkFrameNowMs());return value?value->value:nil;}
}
static BOOL TLinkFrameTooOld(TLinkFrameObject *frame,uint64_t maxAgeMs,NSString **error){
    if(!frame){if(error)*error=@"frame_not_found";return YES;}
    if(!TLinkFrameLifecycle::fresh(frame.createdMonoMs,frame.expiresMonoMs,TLinkFrameNowMs(),maxAgeMs)){
        if(error)*error=@"frame_too_old";return YES;
    }
    return NO;
}
static NSData *TLinkFrameSuccess(TLinkFrameObject *frame,uint64_t maxAgeMs,NSString *body){
    NSData *response=TLinkSuccess(body);
    NSString *error=nil;
    if(TLinkFrameTooOld(frame,maxAgeMs,&error))return TLinkError(error);
    if(TLinkFrameStopped())return TLinkError(@"frame_cancelled");
    return response;
}
static uint64_t TLinkFrameAge(TLinkFrameObject *frame){const uint64_t now=TLinkFrameNowMs();return now>=frame.createdMonoMs?now-frame.createdMonoMs:0;}
static BOOL TLinkReserveVisionPayload(UIImage *image,NSData *rgba,TLinkImageKind kind,std::shared_ptr<TLinkImageCharge> &charge){
    CGImageRef cg=image.CGImage;size_t bytes=0;
    if(!cg||!TLinkFrameLifecycle::payloadBytes(CGImageGetWidth(cg),CGImageGetHeight(cg),CGImageGetBytesPerRow(cg),rgba.length,bytes))return NO;
    // Expiry is independent housekeeping. Never evict a valid entry to fund a
    // request that may still fail admission, render, allocation or publication.
    if(kind==TLinkImageKind::Frame){sTLinkFrames.expire(TLinkFrameNowMs());TLinkRearmFrameExpiry();}
    charge=sTLinkVisionMemory.reserve(kind,bytes);return bool(charge);
}
template<class Commit>static uint32_t TLinkStoreFrameObject(TLinkFrameObject *frame,Commit commit){
    if(!frame||!frame.image||frame.frameId||!frame.expiresMonoMs||!frame->payloadCharge||!TLinkEnsureFrameTimer()||TLinkFrameStopped())return 0;
    TLinkScriptSession *session=sTLinkFrameRequestOwner?sTLinkFrameRequestOwner->session:nil;
    uint32_t frameId=0;
    id ownerLock=session?session:(id)[TLinkFrameObject class];
    @synchronized(ownerLock){
        if(TLinkFrameStopped())return 0;
        @synchronized([TLinkFrameObject class]){
            frameId=sTLinkFrames.publishIf(std::make_shared<TLinkFrameBox>(frame),frame->owner,
                frame.createdMonoMs,frame.expiresMonoMs,TLinkFrameNowMs(),[&](uint32_t candidate){
                    @try{
                        if(!commit(candidate))return false;
                        NSString *error=nil;
                        return !TLinkFrameStopped()&&!TLinkFrameTooOld(frame,0,&error);
                    }@catch(NSException *exception){(void)exception;return false;}
                });frame.frameId=frameId;
        }
    }
    TLinkRearmFrameExpiry();return frameId;
}
template<class Action>static NSData *TLinkFrameGuarded(Action action){
    NSData *result=nil;
    try{@try{@autoreleasepool{result=action();}return result;}@catch(NSException *exception){(void)exception;return TLinkError(@"frame_processing_failed");}}
    catch(...){return TLinkError(@"frame_processing_failed");}
}
