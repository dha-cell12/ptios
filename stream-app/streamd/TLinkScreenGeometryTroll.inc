// G1 uses the existing frame snapshot/TTL, exact script owner, and parent scope.
static NSData *TLinkHandleScreenGeometry(NSString *body){
    TLinkImageWork work(sTLinkVisionCompute);if(!work)return TLinkError(@"image_compute_busy");
    if(TLinkFrameStopped())return TLinkError(@"geometry_cancelled");
    TLinkGeometryQuery query;if(!TLinkGeometryReadBody(body,query))return TLinkError(@"geometry_invalid_request");
    TLinkFrameObject *frame=nil;TLinkScreenGeometry::Snapshot geometry;NSString *error=nil;
    if(query.frameId){
        frame=TLinkFrameForId(query.frameId);if(!frame)return TLinkError(@"frame_not_found");
        const auto caller=TLinkCurrentFrameOwner();
        const uint64_t generation=sTLinkFrameRequestOwner?sTLinkFrameRequestOwner->generation:0;
        if(frame->owner.session!=caller.session||frame->owner.run!=caller.run||frame->owner.runtime!=caller.runtime||
           frame.ownerGeneration!=generation)return TLinkError(@"frame_owner_mismatch");
        if(TLinkFrameTooOld(frame,query.maxAgeMs,&error))return TLinkError(error);
        geometry=frame->geometry;
    }else geometry=TLinkGeometryObserve();
    TLinkFrameReadScope read(frame,query.maxAgeMs);
    NSString *encoded=TLinkGeometryEncode(geometry,query,@"trollstore",&error);
    if(!encoded)return TLinkError(error?:@"geometry_failed");
    if(!TLinkNativeOutputAllowed(encoded.length+7))return TLinkError(@"geometry_response_too_large");
    NSData *response=TLinkSuccess(encoded);
    if(frame&&TLinkFrameTooOld(frame,query.maxAgeMs,&error))return TLinkError(error);
    if(TLinkFrameStopped())return TLinkError(@"geometry_cancelled");
    return response;
}
