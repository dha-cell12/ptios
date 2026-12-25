#ifndef TLINK_CLIPBOARD_METADATA_BINDINGS_H
#define TLINK_CLIPBOARD_METADATA_BINDINGS_H
#include "TLinkClipboardMetadataNative.h"
#include "TLinkAppQueriesBindings.h" // Reuse the existing native script actor interface.

static inline NSDictionary *TLinkClipboardInfoFailure(NSString *code){return @{@"ok":@NO,@"error":code};}
static inline NSDictionary *TLinkClipboardInfoCapabilities(BOOL exposed){
    return @{@"schema":@"clipboard_info_v1",@"apiAvailable":@(exposed),@"transport":@"local_script_only",@"remoteSupported":@NO,
        @"metadataReadSupported":@NO,@"accessPolicy":@"runtime_context_unqualified",@"contentReadSupported":@NO,@"imageDimensionsSupported":@NO,
        @"postWriteVerificationSupported":@NO,@"typeScope":@"first_item",@"deviceQualified":@NO};
}
// A script process's activity is not evidence of a permitted foreground app.
// Never supply Allowed here, probe a board or fall back to clipboardd/content.
static inline NSDictionary *TLinkInvokeClipboardInfo(const TLinkNativeBudgetPtr &parent,
    const std::function<bool()> &actorStopped,const std::function<bool()> &authorize){
    @try{try{
        if(!parent||!actorStopped||!authorize)return TLinkClipboardInfoFailure(@"clipboard_info_context_missing");
        auto budget=std::make_shared<TLinkNativeBudget>(TLinkNativeDeadline(0.25),parent);TLinkNativeBudgetScope scope(budget);
        const auto cancelled=std::make_shared<std::atomic_bool>(false);
        const std::function<bool()> stop=[&]{if(cancelled->load()||actorStopped()){cancelled->store(true);return true;}return false;};
        const auto stopped=[&]()->NSString *{
            if(stop())return @"clipboard_info_cancelled";
            switch(budget->reason()){case TLinkNativeStop::Cancelled:return @"clipboard_info_cancelled";case TLinkNativeStop::Deadline:return @"clipboard_info_timeout";
                case TLinkNativeStop::OutputLimit:return @"clipboard_info_response_too_large";default:return nil;}
        };
        if(NSString *code=stopped())return TLinkClipboardInfoFailure(code);
        TLinkClipboardMetadata::BindingAdmission admission;if(!admission)return TLinkClipboardInfoFailure(@"clipboard_info_busy");
        const bool allowed=authorize();
        if(NSString *code=stopped())return TLinkClipboardInfoFailure(code);
        if(!allowed)return TLinkClipboardInfoFailure(@"clipboard_info_license_required");
        // Deliberately empty native access policy: the reader cannot acquire a
        // pasteboard. This is a truthful unsupported API, not an empty board.
        NSDictionary *reply=TLinkRunClipboardMetadata(stop);
        if(![reply[@"ok"] boolValue])return reply;
        NSMutableDictionary *metadata=[reply[@"clipboardInfo"] mutableCopy];
        metadata[@"accessPolicy"]=@"runtime_context_unqualified";
        metadata[@"availabilityReason"]=@"no_trusted_foreground_metadata_context";
        NSDictionary *result=@{@"ok":@YES,@"clipboardInfo":metadata};
        NSData *json=[NSJSONSerialization dataWithJSONObject:result options:0 error:nil];
        if(!json||json.length>4096||!budget->outputAllowed(json.length))return TLinkClipboardInfoFailure(@"clipboard_info_response_too_large");
        if(NSString *code=stopped())return TLinkClipboardInfoFailure(code);return result;
    }catch(...){return TLinkClipboardInfoFailure(@"clipboard_info_failed");}}@catch(NSException *exception){(void)exception;return TLinkClipboardInfoFailure(@"clipboard_info_failed");}
}
#endif
