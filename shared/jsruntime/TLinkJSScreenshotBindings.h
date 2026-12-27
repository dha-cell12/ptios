#pragma once
#include "TLinkJSFrameBindings.h"
#include "TLinkJSScreenshotProbe.h"
#include "TLinkJSStorageWriteBindings.h"

namespace TLinkJSSDK { namespace Frame {
inline NSString *screenshotFormatName(ScreenshotFormat format){return format==ScreenshotFormat::PNG?@"png":@"jpeg";}
inline NSString *screenshotCode(Code code){return [NSString stringWithUTF8String:App::name(code)];}
inline bool readScreenshotPlan(id arguments,ScreenshotPlan &plan){
    if(![arguments isKindOfClass:NSDictionary.class]||[arguments count]!=4||
        ![arguments[@"path"] isKindOfClass:NSString.class]||![arguments[@"format"] isKindOfClass:NSString.class]||
        !readScanInt(arguments[@"quality"],1,100,plan.quality))return false;
    if([arguments[@"format"] isEqual:@"png"])plan.format=ScreenshotFormat::PNG;
    else if([arguments[@"format"] isEqual:@"jpeg"])plan.format=ScreenshotFormat::JPEG;
    else return false;
    id region=arguments[@"region"];plan.hasRegion=region!=NSNull.null;
    if(plan.hasRegion&&(![region isKindOfClass:NSDictionary.class]||[region count]!=4||
        !readScanInt(region[@"x"],0,INT_MAX,plan.region.x)||!readScanInt(region[@"y"],0,INT_MAX,plan.region.y)||
        !readScanInt(region[@"width"],1,INT_MAX,plan.region.width)||!readScanInt(region[@"height"],1,INT_MAX,plan.region.height)))return false;
    return validScreenshotProbePlan(plan);
}
inline NSDictionary *invokeScreenshot(const std::shared_ptr<Run> &run,id arguments,TLinkJSManifest *bundle,
    const std::shared_ptr<Storage::CreateRunQuota> &quota,const Stop &stop){
    @autoreleasepool{
    bool invoked=false;
    @try{try{
        ScreenshotPlan plan;
        if(!run||!readScreenshotPlan(arguments,plan))return Frame::failure(Code::InvalidArgument);
        if(!bundle||!quota)return Frame::failure(Code::Unsupported);
        if(!stop)return Frame::failure(Code::Cancelled);
        Code code=stop();if(code!=Code::OK)return Frame::failure(code);
        for(NSString *capability in @[@"screen.capture",@"screen.screenshot"])
            if(![bundle.manifest[@"requiredCapabilities"] containsObject:capability]&&![bundle.manifest[@"optionalCapabilities"] containsObject:capability])return Frame::failure(Code::PermissionDenied);
        auto parent=TLinkCurrentNativeBudget();const uint64_t deadline=TLinkNativeDeadline(5);
        auto budget=parent?std::make_shared<TLinkNativeBudget>(deadline,parent):std::make_shared<TLinkNativeBudget>(nullptr,deadline,512);
        TLinkNativeBudgetScope scope(budget);const Stop check=[&]{return budgetCode(stop,budget);};
        code=check();if(code!=Code::OK)return Frame::failure(code);
        if(!budget->outputAllowed(512))return Frame::failure(Code::OutputLimit);
        code=run->admitScreenshotProbe(plan,check);if(code!=Code::OK)return Frame::failure(code);
        Storage::Admission admission;if(!admission)return Frame::failure(Code::Busy);
        if(!quota->reserve())return Frame::failure(Code::OutputLimit);
        auto held=std::make_shared<ScreenshotValue>();auto called=std::make_shared<std::atomic_bool>(false);
        NSString *(^checkStop)(void)=^NSString *{const Code state=check();return state==Code::OK?nil:screenshotCode(state);};
        NSString *(^authorize)(void)=^NSString *{
            const Code state=run->admitScreenshotProbe(plan,check);return state==Code::OK?nil:screenshotCode(state);
        };
        NSData *(^produce)(NSError **)=^NSData *(NSError **error){
            const auto fail=[&](Code state)->NSData *{
                if(error)*error=[NSError errorWithDomain:@"com.tlinkauto.js-sdk-v2.screenshot" code:1 userInfo:@{@"code":screenshotCode(state)}];return nil;
            };
            if(called->exchange(true))return fail(Code::ContextChanged);
            const Stop producerStop=[&]{return budgetCode(stop,budget);};
            auto result=captureScreenshot(*run,plan,producerStop,
                [&]{
                    auto child=std::make_shared<TLinkNativeBudget>(TLinkNativeDeadline(5),budget);TLinkNativeBudgetScope stage(child);
                    // Native main-queue capture admission only reads caller stop and budget.
                    const Stop captureStop=[&]{return budgetCode(stop,child);};
                    return run->capture(MaxTTL,captureStop);
                },[&](uint64_t token){
                    // The pre-existing owner-thread frame lease deadline is shared with OCR.
                    uint64_t leaseDeadline=0;const Code state=run->ocrDeadline(token,leaseDeadline);
                    if(state!=Code::OK)return screenshotFailure(state);
                    auto child=std::make_shared<TLinkNativeBudget>(std::min(TLinkNativeDeadline(5),leaseDeadline),budget);
                    TLinkNativeBudgetScope stage(child);const Stop encodeStop=[&]{return budgetCode(stop,child);};
                    return run->encodeScreenshot(token,plan,encodeStop);
                });
            if(result.code!=Code::OK)return fail(result.code);
            *held=std::move(result.value);
            // A private NSData view retains the native charge and vector until its last consumer retires.
            NSData *data=[[NSData alloc] initWithBytesNoCopy:held->bytes.data() length:held->bytes.size()
                deallocator:^(void *bytes,NSUInteger length){(void)bytes;(void)length;(void)held->bytes.size();}];
            return data?:fail(Code::BackendUnavailable);
        };
        // Writer pins the destination and rejects existing/unauthorized paths BEFORE calling produce.
        // Its exclusive publication fence, not a cancelled reply, is the authority for file effects.
        invoked=true;
        NSDictionary *reply=[bundle createScreenshotAtRelativePath:arguments[@"path"] format:screenshotFormatName(plan.format)
            produce:produce authorize:authorize stop:checkStop];
        if(![reply isKindOfClass:NSDictionary.class])return Storage::createUncertain(NO);
        if(![reply[@"ok"] boolValue])return reply;
        NSDictionary *value=reply[@"value"];
        if(![reply[@"code"] isEqual:@"ok"]||![value isKindOfClass:NSDictionary.class]||!called->load()||
            !held->charge||held->bytes.empty()||held->format!=plan.format||![value[@"created"] boolValue]||
            ![value[@"mode"] isEqual:@"createExclusive"]||![value[@"atomic"] boolValue]||[value[@"crashDurable"] boolValue]||
            [value[@"bytesWritten"] unsignedLongLongValue]!=held->bytes.size())return Storage::createUncertain(NO);
        NSDictionary *output=@{@"ok":@YES,@"code":@"ok",@"value":@{@"format":screenshotFormatName(held->format),@"width":@(held->width),@"height":@(held->height),
            @"bytesWritten":@(held->bytes.size()),@"created":@YES,@"mode":@"createExclusive",@"atomic":@YES,@"crashDurable":@NO}};
        NSData *encoded=[NSJSONSerialization dataWithJSONObject:output options:0 error:nil];
        if(!encoded||encoded.length>512||!budget->outputAllowed(encoded.length)||authorize()||checkStop())return Storage::createUncertain(YES);
        return output;
    }catch(...){return invoked?Storage::createUncertain(NO):Frame::failure(Code::BackendUnavailable);}}
    @catch(__unused NSException *exception){return invoked?Storage::createUncertain(NO):Frame::failure(Code::BackendUnavailable);}
    }
}
}}
