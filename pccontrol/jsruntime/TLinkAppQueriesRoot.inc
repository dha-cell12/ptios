// A2b2 typed local-script entry. This does not register a raw task route.
static NSDictionary *TLinkRootAppQuery(id<TLinkAppQueryActor> actor,NSString *boundRun,TLinkTaskExecutionContext *context,NSDictionary *request){
    @try{try{
        if(!actor||![actor respondsToSelector:@selector(running)]||![actor respondsToSelector:@selector(runId)]||
            ![actor respondsToSelector:@selector(isAborted)]||![boundRun isKindOfClass:NSString.class]||!boundRun.length||boundRun.length>96||
            !context||!context.cancellationToken)return TLinkAppQueryFailure(@"app_query_context_missing");
        NSString *run=[boundRun copy];__weak id<TLinkAppQueryActor> weakActor=actor;TLinkCancellationToken *token=context.cancellationToken;
        const std::function<bool()> stopped=[weakActor,run,token]{id<TLinkAppQueryActor> owner=weakActor;
            return !owner||![owner running]||[owner isAborted]||[token isCancelled]||![[owner runId] isEqual:run];};
        return TLinkInvokeAppQuery(request,TLinkTaskBudget(context),stopped,[]{
            NSString *denial=nil;return TLinkRootfullLicenseTaskAllowed(25,&denial)!=NO;
        });
    }catch(...){return TLinkAppQueryFailure(@"app_query_failed");}}@catch(NSException *exception){(void)exception;return TLinkAppQueryFailure(@"app_query_failed");}
}
