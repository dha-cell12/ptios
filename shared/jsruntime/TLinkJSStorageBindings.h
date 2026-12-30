#pragma once
#include "TLinkJSStorageCore.h"
#include "../TLinkNativeBudget.h"
#import "TLinkJSManifest.h"
#include <functional>
namespace TLinkJSSDK { namespace Storage {
using Stop=std::function<NSString *()>;
inline NSDictionary *failure(NSString *code){return @{@"ok":@NO,@"code":code,@"error":@"Storage observation unavailable",@"retryable":@NO};}
inline NSDictionary *invoke(Operation operation,id path,TLinkJSManifest *bundle,const Stop &stop){
    @autoreleasepool {
    @try{try{
        if(!readOperation(operation)||![path isKindOfClass:NSString.class])return failure(@"invalid_argument");
        if(!stop)return failure(@"cancelled");
        if(NSString *code=stop())return failure(code);
        if(!bundle)return failure(@"unsupported");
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
        NSString *name=operation==Operation::StorageReadText?@"readText":operation==Operation::StorageReadJSON?@"readJSON":operation==Operation::StorageExists?@"exists":operation==Operation::StorageStat?@"stat":@"sha256";
        NSDictionary *reply=[bundle storageAtRelativePath:path operation:name stop:check];
        if(NSString *code=check())return failure(code);
        if(![reply[@"ok"] boolValue])return reply?:failure(@"backend_unavailable");
        NSData *encoded=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];
        if(!encoded||encoded.length>MaxReplyBytes||!budget->outputAllowed(encoded.length))return failure(@"output_limit");
        if(NSString *code=check())return failure(code);
        return reply;
    }catch(...){return failure(@"backend_unavailable");}}
    @catch(__unused NSException *exception){return failure(@"backend_unavailable");}
    }
}
}}
