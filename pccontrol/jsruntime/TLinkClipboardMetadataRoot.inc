// C1b: local typed query, pinned to the device object's original script run.
static NSDictionary *TLinkRootClipboardInfo(id<TLinkAppQueryActor> actor,NSString *boundRun,TLinkTaskExecutionContext *context){
    @try{try{
        if(!actor||![actor respondsToSelector:@selector(running)]||![actor respondsToSelector:@selector(runId)]||
            ![actor respondsToSelector:@selector(isAborted)]||![boundRun isKindOfClass:NSString.class]||!boundRun.length||boundRun.length>96||
            !context||!context.cancellationToken)return TLinkClipboardInfoFailure(@"clipboard_info_context_missing");
        NSString *run=[boundRun copy];__weak id<TLinkAppQueryActor> weakActor=actor;TLinkCancellationToken *token=context.cancellationToken;
        return TLinkInvokeClipboardInfo(TLinkTaskBudget(context),[weakActor,run,token]{id<TLinkAppQueryActor> owner=weakActor;
            return !owner||![owner running]||[owner isAborted]||[token isCancelled]||![[owner runId] isEqual:run];
        },[]{NSString *denial=nil;return TLinkRootfullLicenseTaskAllowed(24,&denial)!=NO;});
    }catch(...){return TLinkClipboardInfoFailure(@"clipboard_info_failed");}}@catch(NSException *exception){(void)exception;return TLinkClipboardInfoFailure(@"clipboard_info_failed");}
}
