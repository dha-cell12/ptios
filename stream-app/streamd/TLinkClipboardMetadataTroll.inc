// C1b: reuse the current session/run/generation stop predicate, without setting
// the global frame-owner TLS slot or invoking any clipboard task/daemon.
static NSDictionary *TLinkScriptClipboardInfo(TLinkScriptSession *session,NSString *boundSession,NSInteger boundRun,uint64_t boundGeneration){
    @try{try{
        auto parent=TLinkCurrentNativeBudget();
        if(!parent)parent=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(0.25),4096);
        TLinkNativeBudgetScope scope(parent);
        if(!session||![boundSession isKindOfClass:NSString.class]||!boundSession.length||boundSession.length>96)return TLinkClipboardInfoFailure(@"clipboard_info_cancelled");
        @synchronized(session){if(![session.sessionId isEqual:boundSession])return TLinkClipboardInfoFailure(@"clipboard_info_cancelled");}
        TLinkFrameRequestOwner owner(session);
        if(!boundGeneration||owner.run!=boundRun||owner.generation!=boundGeneration)return TLinkClipboardInfoFailure(@"clipboard_info_cancelled");
        return TLinkInvokeClipboardInfo(parent,[&]{
            if(parent->reason()!=TLinkNativeStop::None)return false;
            @synchronized(session){if(![session.sessionId isEqual:boundSession])return true;}
            return owner.stopped();
        },[]{NSString *error=nil;return TLinkLicenseFeatureAllowed(@"automation",&error)!=NO;});
    }catch(...){return TLinkClipboardInfoFailure(@"clipboard_info_failed");}}@catch(NSException *exception){(void)exception;return TLinkClipboardInfoFailure(@"clipboard_info_failed");}
}
