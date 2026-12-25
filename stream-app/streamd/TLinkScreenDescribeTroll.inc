struct TLinkDescribeTrollAdoption {
    TLinkScreenDescribe::FrameLease *lease;
    __unsafe_unretained TLinkFrameObject *frame; // The lease snapshot owns this object.
    ~TLinkDescribeTrollAdoption(){if(lease&&frame.frameId)lease->set(frame.frameId);}
};
static bool TLinkReleaseDescribeTrollFrame(uint32_t identifier,const std::shared_ptr<const void> &snapshot){
    const auto box=static_cast<const TLinkFrameBox *>(snapshot.get());
    @synchronized([TLinkFrameObject class]){
        auto current=sTLinkFrames.snapshot(identifier,TLinkFrameNowMs());
        if(box&&current&&current->value==box->value)sTLinkFrames.release(identifier,false);
    }
    TLinkRearmFrameExpiry();return true;
}
static NSDictionary *TLinkScriptDescribeScreen(TLinkScriptSession *session,NSDictionary *options){
    TLinkFrameRequestOwner observationOwner(session);
    if(observationOwner.stopped())return TLinkDescribeFailure(@"cancelled");
    return TLinkDescribeRun(options,@"trollstore",[&](NSString *operation,NSDictionary *arguments,const TLinkNativeBudgetPtr &budget)->NSDictionary *{
        TLinkNativeBudgetScope scope(budget);
        if(observationOwner.stopped())return TLinkDescribeFailure(@"cancelled");
        if([operation isEqual:@"capture"]){
            NSDictionary *reply=TLinkScriptTaskResult(session,66,@"1;;1;;5000");
            if(![reply[@"ok"] boolValue])return reply;
            NSArray *parts=TLinkDescribeParts(reply);if(parts.count<14)return TLinkDescribeFailure(@"invalid_frame_metadata");
            return @{@"ok":@YES,@"width":@([parts[1] intValue]),@"height":@([parts[2] intValue])};
        }
        const uint32_t identifier=[arguments[@"frameId"] unsignedIntValue];
        if([operation isEqual:@"validate"])return @{@"ok":@YES};
        if([operation isEqual:@"retain"])return @{@"ok":@YES}; // Store owner/run + TTL already owns the retained frame.
        if([operation isEqual:@"geometry"])return TLinkGeometryDecodeResult(TLinkScriptTaskResult(session,25,TLinkGeometryBody(arguments)));
        if([operation isEqual:@"context"]||[operation isEqual:@"ax"]){
            const bool probe=[operation isEqual:@"context"];
            NSDictionary *request=probe?@{}:@{@"maxElements":arguments[@"maxElements"],@"queryTimeoutMs":@500,@"maxScannedElements":@1024};
            NSString *body=[[NSJSONSerialization dataWithJSONObject:request options:0 error:nil] base64EncodedStringWithOptions:0];
            NSDictionary *reply=TLinkDescribeJSONResult(TLinkScriptTaskResult(session,probe?77:78,body));
            return probe?([reply[@"foreground_context"] isKindOfClass:[NSDictionary class]]?reply[@"foreground_context"]:reply):reply;
        }
        if([operation isEqual:@"ocr"]){
            NSString *body=[@[[NSString stringWithFormat:@"%u",identifier],@"0",@"0",[arguments[@"width"] stringValue],
                [arguments[@"height"] stringValue],arguments[@"lang"],@"1",@"3",@"",@"1",@"0",@"pixel",@"5000"] componentsJoinedByString:@";;"];
            NSDictionary *reply=TLinkScriptTaskResult(session,91,body);if(![reply[@"ok"] boolValue])return reply;
            NSArray *parts=TLinkDescribeParts(reply);if(parts.count<6)return TLinkDescribeFailure(@"invalid_ocr_response");
            NSData *bytes=[[NSData alloc] initWithBase64EncodedString:parts[0] options:0];
            NSString *text=bytes&&bytes.length<=65536?[[NSString alloc] initWithData:bytes encoding:NSUTF8StringEncoding]:nil;
            if(!text)return TLinkDescribeFailure(@"invalid_ocr_response");
            return @{@"ok":@YES,@"text":text,@"confidence":@([parts[1] doubleValue])};
        }
        return TLinkDescribeFailure(@"unsupported");
    },TLinkReleaseDescribeTrollFrame);
}
