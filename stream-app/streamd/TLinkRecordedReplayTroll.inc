// S5c: local native playback of admitted recorder artifacts only. The
// existing script and automation license gates and process-wide input broker
// own all physical frames. No task string, generic RAW parser or JavaScript.
static void TLinkRecordedReplayIndicator(const TLinkTouchPoint &point,int width,int height){
    @synchronized(TLinkVisualFeedbackLock()){
        if(!sTLinkTouchIndicatorEnabled)return;
        if(!sTLinkVisualEvents)sTLinkVisualEvents=[NSMutableArray array];
        uint64_t eventId=sTLinkNextVisualEventId++;
        sTLinkLastVisualEventId=eventId;
        [sTLinkVisualEvents addObject:@{@"id":@(eventId),@"kind":@"touch",@"x":@(point.x),@"y":@(point.y),
            @"type":@(point.type),@"screen_width":@(width),@"screen_height":@(height),
            @"source":@"native-recorded-replay",@"ts_ms":@(TLinkNowMs())}];
        while(sTLinkVisualEvents.count>80)[sTLinkVisualEvents removeObjectAtIndex:0];
    }
}
static TLinkJSSDK::Touch::Result TLinkRunRecordedReplay(TLinkScriptSession *session,NSInteger run){
    using namespace TLinkJSSDK::Touch;
    Result failure;failure.code=Code::BackendUnavailable;
    @try{try{
        if(!session){failure.code=Code::OwnerMismatch;return failure;}
        const auto plan=session->recordedReplay;
        if(!plan){failure.code=Code::InvalidArgument;return failure;}
        uint64_t generation=0;NSString *sessionId=nil;double speed=1;
        @synchronized(session){generation=session.frameRunGeneration;sessionId=[session.sessionId copy];speed=session.speed;}
        if(!generation||sessionId.length==0||run<1){failure.code=Code::OwnerMismatch;return failure;}
        const auto endpoint=nativeEndpointSnapshot();
        if(endpoint.platform!=NativePlatform::TrollStore||!endpoint.authorize||!endpoint.geometry||!endpoint.emit){
            failure.code=Code::Unsupported;return failure;
        }
        // Final dispatch gate does not query geometry or re-enter the broker.
        const auto admission=[&]()->Code{
            @try{
                if(TLinkCurrentScriptSession()!=session)return Code::OwnerMismatch;
                @synchronized(session){
                    if(session.licenseRevoked)return Code::LicenseRequired;
                    if(session.stopRequested)return Code::Cancelled;
                    if(!session.frameRunOpen||session.frameRunGeneration!=generation||
                        session.currentRun!=run||![session.sessionId isEqualToString:sessionId])return Code::OwnerMismatch;
                }
                const Code policy=endpoint.authorize();
                if(policy!=Code::OK)return policy;
                if(TLinkCurrentScriptSession()!=session)return Code::OwnerMismatch;
                @synchronized(session){
                    if(session.licenseRevoked)return Code::LicenseRequired;
                    if(session.stopRequested)return Code::Cancelled;
                    return session.frameRunOpen&&session.frameRunGeneration==generation&&session.currentRun==run&&
                        [session.sessionId isEqualToString:sessionId]?Code::OK:Code::OwnerMismatch;
                }
            }@catch(__unused NSException *exception){return Code::BackendUnavailable;}
        };
        const auto check=[&]()->Code{
            @try{
                const Code code=admission();if(code!=Code::OK)return code;
                double w=0,h=0;
                if(!endpoint.geometry(w,h))return Code::BackendUnavailable;
                if(w!=plan->width||h!=plan->height)return Code::ContextChanged;
                return admission();
            }@catch(__unused NSException *exception){return Code::BackendUnavailable;}
        };
        TLinkRecordedReplay::Callbacks callbacks;
        callbacks.check=check;callbacks.dispatchGate=admission;callbacks.nowNs=nativeNow;
        callbacks.waitUntil=[&](uint64_t target)->Code{
            for(;;){
                const Code code=check();if(code!=Code::OK)return code;
                const uint64_t now=nativeNow();if(now>=target)return Code::OK;
                const uint64_t slice=std::min<uint64_t>(target-now,5000000);
                std::this_thread::sleep_for(std::chrono::nanoseconds(slice));
            }
        };
        callbacks.emit=[&](const TLinkTouchPoint &point,bool)->bool{
            bool accepted=false;
            @try{accepted=POCPerformTouchFrame(&point,1);}
            @catch(__unused NSException *exception){recordDispatch(Delivery::Uncertain);return false;}
            // Diagnostic-only indicator publication must not alter the proven
            // injector admission/delivery outcome or query UIKit off-main.
            if(accepted){@try{TLinkRecordedReplayIndicator(point,plan->width,plan->height);}
                @catch(__unused NSException *exception){}}
            return accepted;
        };
        return TLinkRecordedReplay::execute(*plan,speed,newNativeOwner(),processInputBroker(),callbacks);
    }catch(...){return failure;}}
    @catch(__unused NSException *exception){return failure;}
}
