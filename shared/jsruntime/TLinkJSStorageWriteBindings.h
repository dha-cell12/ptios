#pragma once
#include "TLinkJSStorageBindings.h"

namespace TLinkJSSDK { namespace Storage {
inline NSDictionary *createUncertain(BOOL cleanup){
    return @{@"ok":@NO,@"code":@"outcome_uncertain",@"error":@"Storage publication may have completed",
        @"effect":@"maybe_created",@"cleanupComplete":@(cleanup),@"retryable":@NO};
}
inline NSDictionary *invokeCreate(Operation operation,id path,id text,TLinkJSManifest *bundle,const std::shared_ptr<CreateRunQuota> &quota,const Stop &stop){
    @autoreleasepool{
    bool invoked=false;
    @try{try{
        if(!createOperation(operation)||![path isKindOfClass:NSString.class]||![text isKindOfClass:NSString.class])return failure(@"invalid_argument");
        if(!stop)return failure(@"cancelled");if(NSString *code=stop())return failure(code);
        if(!bundle||!quota)return failure(@"unsupported");
        NSString *capability=operation==Operation::StorageWriteJSON?@"storage.writeJSON":@"storage.writeText";
        if(![bundle.manifest[@"requiredCapabilities"] containsObject:capability]&&
            ![bundle.manifest[@"optionalCapabilities"] containsObject:capability])return failure(@"permission_denied");
        if([text length]>MaxTransferBytes)return failure(@"output_limit");
        auto parent=TLinkCurrentNativeBudget();auto budget=parent?std::make_shared<TLinkNativeBudget>(TLinkNativeDeadline(5),parent):
            std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(5),MaxReplyBytes);
        TLinkNativeBudgetScope scope(budget);
        NSString *(^check)(void)=^NSString *{
            if(NSString *code=stop())return code;
            switch(budget->reason()){
                case TLinkNativeStop::Cancelled:return @"cancelled";case TLinkNativeStop::Deadline:return @"timeout";
                case TLinkNativeStop::OutputLimit:return @"output_limit";case TLinkNativeStop::None:return nil;
            }return @"cancelled";
        };
        if(NSString *code=check())return failure(code);
        Admission admission;if(!admission)return failure(@"busy");
        NSData *data=[text dataUsingEncoding:NSUTF8StringEncoding allowLossyConversion:NO];
        if(!data)return failure(@"invalid_argument");
        if(data.length>MaxTransferBytes)return failure(@"output_limit");
        // Reserve a bounded result envelope before any staging or publication.
        if(!budget->outputAllowed(512))return failure(@"output_limit");
        if(NSString *code=check())return failure(code);
        if(!quota->reserve())return failure(@"output_limit");
        invoked=true;
        NSDictionary *reply=[bundle createStorageAtRelativePath:path data:data requireJSON:(operation==Operation::StorageWriteJSON) stop:check];
        if(![reply isKindOfClass:NSDictionary.class])return createUncertain(NO);
        // The writer owns the publication fence. Preserve its typed refusal or
        // uncertain outcome, rather than converting an effect into cancellation.
        if(![reply[@"ok"] boolValue])return reply;
        NSDictionary *value=reply[@"value"];
        if(![reply[@"code"] isEqual:@"ok"]||![value isKindOfClass:NSDictionary.class]||
            ![value[@"created"] boolValue]||![value[@"mode"] isEqual:@"createExclusive"]||
            ![value[@"atomic"] boolValue]||[value[@"crashDurable"] boolValue]||
            [value[@"bytesWritten"] unsignedLongLongValue]!=data.length)return createUncertain(NO);
        NSData *encoded=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];
        if(!encoded||encoded.length>512||!budget->outputAllowed(encoded.length)||check())return createUncertain(YES);
        return reply;
    }catch(...){return uncertainAfterInvocation(invoked,false)?createUncertain(NO):failure(@"backend_unavailable");}}
    @catch(__unused NSException *exception){return uncertainAfterInvocation(invoked,false)?createUncertain(NO):failure(@"backend_unavailable");}
    }
}
}}
