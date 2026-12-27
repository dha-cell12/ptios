#pragma once
#include "TLinkJSImageCore.h"
#include "TLinkJSFrameBindings.h"
#import "TLinkJSManifest.h"

namespace TLinkJSSDK { namespace Image {
inline NSDictionary *failure(NSString *code){return @{@"ok":@NO,@"code":code,@"error":@"Owned image unavailable",@"retryable":@NO};}
inline NSDictionary *failure(Code code){return Image::failure([NSString stringWithUTF8String:App::name(code)]);}
inline NSDictionary *invokeOpen(const std::shared_ptr<Run> &run,TLinkJSManifest *bundle,id input,const Stop &stop){
    @autoreleasepool{
    @try{try{
        if(!run||!bundle||![input isKindOfClass:NSString.class])return Image::failure(Code::InvalidArgument);
        NSString *path=input;NSString *extension=path.pathExtension.lowercaseString;
        Encoding encoding;
        if([extension isEqual:@"png"])encoding=Encoding::PNG;
        else if([extension isEqual:@"jpg"]||[extension isEqual:@"jpeg"])encoding=Encoding::JPEG;
        else return Image::failure(Code::InvalidArgument);
        auto parent=TLinkCurrentNativeBudget();
        auto budget=parent?std::make_shared<TLinkNativeBudget>(TLinkNativeDeadline(5),parent):
            std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(5),512);
        TLinkNativeBudgetScope scope(budget);
        const Stop check=[&]{return Frame::budgetCode(stop,budget);};
        Code code=check();if(code!=Code::OK)return Image::failure(code);
        if(!budget->outputAllowed(256))return Image::failure(Code::OutputLimit);
        NSString *fileError=nil;
        const Result result=run->open([&](const Driver &driver,Payload &payload,const Stop &checked){
            NSError *error=nil;
            __attribute__((objc_precise_lifetime)) NSData *encoded=[bundle imageAssetAtRelativePath:path stop:^NSString *{
                const Code stopped=checked();return stopped==Code::OK?nil:[NSString stringWithUTF8String:App::name(stopped)];
            } error:&error];
            if(!encoded){
                fileError=error.userInfo[@"code"]?:@"backend_unavailable";
                const Code stopped=checked();return stopped==Code::OK?Code::BackendUnavailable:stopped;
            }
            return driver.decode(static_cast<const uint8_t *>(encoded.bytes),encoded.length,encoding,payload,checked);
        },check);
        if(result.code!=Code::OK)return fileError&&result.code==Code::BackendUnavailable?Image::failure(fileError):Image::failure(result.code);
        struct Guard{Run &run;uint64_t token;bool keep=false;~Guard(){if(!keep)run.close(token);}} guard{*run,result.token,false};
        NSDictionary *reply=@{@"ok":@YES,@"code":@"ok",@"value":@{@"token":@(result.token),@"width":@(result.width),
            @"height":@(result.height),@"deviceQualified":@NO}};
        NSData *encoded=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];
        if(!encoded||encoded.length>256||!budget->outputAllowed(encoded.length))return Image::failure(Code::OutputLimit);
        code=run->admitPublication(result.token,check);if(code!=Code::OK)return Image::failure(code);
        guard.keep=true;return reply;
    }catch(...){return Image::failure(Code::BackendUnavailable);}}
    @catch(__unused NSException *exception){return Image::failure(Code::BackendUnavailable);}
    }
}
inline NSDictionary *invokeClose(const std::shared_ptr<Run> &run,id input){
    @try{try{
        double token=0;if(!run||!Storage::integerNumber(input,1,double(MaxToken),token))return Image::failure(Code::InvalidArgument);
        const CloseResult result=run->close(uint64_t(token));
        return result.code==Code::OK?@{@"ok":@YES,@"code":@"ok",@"value":@{@"closed":@YES,@"alreadyClosed":@(result.already)}}:Image::failure(result.code);
    }catch(...){return Image::failure(Code::BackendUnavailable);}}
    @catch(__unused NSException *exception){return Image::failure(Code::BackendUnavailable);}
}
}}
