// D1 reuses task policy, frame publication, native OCR and raw AX adapters.
- (NSDictionary *)screenDescription:(NSDictionary *)options context:(TLinkTaskExecutionContext *)context {
    return TLinkDescribeRun(options,@"springboard",[&](NSString *operation,NSDictionary *arguments,const TLinkNativeBudgetPtr &budget)->NSDictionary *{
        TLinkTaskExecutionContext *call=TLinkNativeCallContext(context,false,false);
        [call setNativeBudget:budget];call.defaultMaxOutputBytes=budget->outputLimit();
        TLinkNativeBudgetScope scope(budget);
        if([operation isEqual:@"capture"]){
            TLinkNativeFrameCaptureRequest request;request.gray=true;request.bgra=true;request.ttlMs=5000;
            if(context.ownerRuntime.length){request.sessionId=TLinkautoJSOwnerField(context.ownerSessionId).UTF8String?:"";
                request.runId=TLinkautoJSOwnerField(context.ownerRunId).UTF8String?:"";request.runtime=TLinkautoJSOwnerField(context.ownerRuntime).UTF8String?:"";}
            return TLinkExecuteNativeFrameCapture(request,call);
        }
        const uint32_t identifier=[arguments[@"frameId"] unsignedIntValue];
        if([operation isEqual:@"validate"])return @{@"ok":@YES};
        if([operation isEqual:@"retain"]){[(id<TLinkInProcessFacadeInterface>)self.host trackFrameId:(int)identifier];return @{@"ok":@YES};}
        if([operation isEqual:@"geometry"]){
            NSString *body=TLinkGeometryBody(arguments);
            return TLinkGeometryDecodeResult([self executeRawPayload:[@"25" stringByAppendingString:body] context:call]);
        }
        if([operation isEqual:@"context"]||[operation isEqual:@"ax"]){
            const bool probe=[operation isEqual:@"context"];
            NSDictionary *request=probe?@{}:@{@"maxElements":arguments[@"maxElements"],@"queryTimeoutMs":@500,@"maxScannedElements":@1024};
            NSData *json=[NSJSONSerialization dataWithJSONObject:request options:0 error:nil];
            NSString *wire=[NSString stringWithFormat:probe?@"77%@":@"78%@",[json base64EncodedStringWithOptions:0]];
            NSDictionary *reply=TLinkDescribeJSONResult([self executeRawPayload:wire context:call]);
            return probe?([reply[@"foreground_probe"] isKindOfClass:[NSDictionary class]]?reply[@"foreground_probe"]:reply):reply;
        }
        if([operation isEqual:@"ocr"]){
            TLinkNativeFrameOCRRequest request;request.frameId=identifier;request.width=[arguments[@"width"] intValue];request.height=[arguments[@"height"] intValue];
            request.lang=arguments[@"lang"];request.coord=@"pixel";request.scaleUp=1;request.psm=3;request.oem=1;request.maxAgeMs=5000;
            return TLinkExecuteNativeFrameOCR(request,call);
        }
        return TLinkDescribeFailure(@"unsupported");
    },[&](uint32_t identifier,const std::shared_ptr<const void> &snapshot)->bool{
        if(TLinkReleaseDescribeFrame(identifier,snapshot))[(id<TLinkInProcessFacadeInterface>)self.host untrackFrameId:(int)identifier];
        return true;
    });
}
