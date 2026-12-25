// G1 production task-25 adapter; the caller has already passed task policy.
NSString *TLinkRootScreenGeometry(NSString *body,TLinkTaskExecutionContext *context,NSError **error){
    auto fail=[&](NSString *code)->NSString *{if(error)*error=zx_frameError([NSString stringWithFormat:@"1;;%@\r\n",code]);return nil;};
    try{@try{
        TLinkImageWork work(gImageCompute);if(!work)return fail(@"image_compute_busy");
        if(TLinkNativeStopped())return fail(@"geometry_cancelled");
        TLinkGeometryQuery query;if(!TLinkGeometryReadBody(body,query))return fail(@"geometry_invalid_request");
        ZXFrameRef frame;TLinkScreenGeometry::Snapshot geometry;
        auto fresh=[&]{const uint64_t now=zx_nowMs();return frame&&now!=UINT64_MAX&&now>=frame->createdAtMs&&
            now<frame->expiresAtMs&&(!query.maxAgeMs||now-frame->createdAtMs<=query.maxAgeMs);};
        if(query.frameId){
            frame=zx_snapshotFrame(query.frameId);if(!frame)return fail(@"frame_not_found");
            // Unowned raw callers see only unowned frames, never an active script.
            if(frame->ownerSessionId!=std::string(context.ownerSessionId.UTF8String?:"")||
               frame->ownerRunId!=std::string(context.ownerRunId.UTF8String?:"")||
               frame->ownerRuntime!=std::string(context.ownerRuntime.UTF8String?:""))return fail(@"frame_owner_mismatch");
            if(!fresh())return fail(@"frame_too_old");
            geometry=frame->geometry;
        }else geometry=TLinkGeometryObserve();
        NSString *failure=nil,*encoded=TLinkGeometryEncode(geometry,query,@"springboard",&failure);
        if(!encoded)return fail(failure?:@"geometry_failed");
        if(frame&&!fresh())return fail(@"frame_too_old");
        if(TLinkNativeStopped())return fail(@"geometry_cancelled");
        if(!TLinkNativeOutputAllowed(encoded.length+7))return fail(@"geometry_response_too_large");
        return encoded;
    }@catch(NSException *exception){(void)exception;return fail(@"geometry_failed");}}
    catch(...){return fail(@"geometry_failed");}
}
