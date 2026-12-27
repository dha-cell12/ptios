#pragma once
#include "TLinkJSFrameBindings.h"
#include "TLinkJSDescribeProbe.h"
#include "TLinkJSAppBindings.h"

namespace TLinkJSSDK { namespace Frame {
inline bool readDescribePlan(id arguments,DescribePlan &plan){
    if(![arguments isKindOfClass:NSDictionary.class]||([arguments count]!=4&&[arguments count]!=5))return false;
    id foreground=arguments[@"foreground"];
    if([arguments count]==5&&(![foreground isKindOfClass:NSNumber.class]||
        CFGetTypeID((__bridge CFTypeRef)foreground)!=CFBooleanGetTypeID()))return false;
    if([arguments count]==4&&foreground)return false;
    plan.foreground=foreground&&[foreground boolValue];
    int timeout=0,ocrTimeout=0,output=0;
    if(!readScanInt(arguments[@"timeoutMs"],50,4000,timeout)||!readScanInt(arguments[@"ocrTimeoutMs"],25,3000,ocrTimeout)||
        !readScanInt(arguments[@"maxOutputBytes"],int(MinDescribeBytes),int(MaxDescribeBytes),output)||!arguments[@"ocr"])return false;
    plan.timeoutMs=uint32_t(timeout);plan.ocrTimeoutMs=uint32_t(ocrTimeout);plan.outputBytes=size_t(output);
    plan.ocr=arguments[@"ocr"]!=NSNull.null;
    if(plan.ocr&&!readOCRPlan(arguments[@"ocr"],plan.text))return false;
    return validDescribePlan(plan);
}
inline NSDictionary *describeGeometryJSON(const TLinkScreenGeometry::Snapshot &geometry){
    const auto size=[](TLinkScreenGeometry::Size value)->NSDictionary *{return @{@"width":@(value.width),@"height":@(value.height)};};
    const auto &sample=geometry.sample;id unavailable=NSNull.null;
    return @{@"schema":@"screen_geometry_v2",@"source":@"stored_capture_snapshot",@"status":@"partial",
        @"capturePixels":size(geometry.pixels),@"uiPoints":sample.valid?(id)size(sample.ui):unavailable,
        @"referencePoints":sample.valid?(id)size(sample.fixed):unavailable,@"nativeDisplayPixels":sample.valid?(id)size(sample.nativePixels):unavailable,
        @"scale":sample.valid?(id)@(sample.scale):unavailable,@"nativeScale":sample.valid?(id)@(sample.nativeScale):unavailable,
        @"coordinateSpace":@"frame-pixels",@"origin":@"top_left",@"sampleAvailable":@(sample.valid),
        @"captureEndpointSamplesEqual":@(geometry.contextStable),@"pixelsVerified":@YES,@"verified":@NO,
        @"rotationTracked":@NO,@"orientation":@"unknown",@"uiMapping":@"unsupported",@"deviceQualified":@NO};
}
inline NSDictionary *describeOCRFailure(Code code){return @{@"ok":@NO,@"status":@"unavailable",@"code":[NSString stringWithUTF8String:App::name(code)],
    @"text":NSNull.null,@"confidence":NSNull.null,@"boxesStatus":@"unsupported"};}
inline NSDictionary *describeForegroundJSON(const DescribeForegroundEndpoint &endpoint){
    const bool ok=endpoint.code==Code::OK,observed=ok&&endpoint.sample.observed;id unavailable=NSNull.null;
    return @{@"ok":@(ok),@"code":[NSString stringWithUTF8String:App::name(endpoint.code)],
        @"status":ok?(observed?@"observed":@"unknown"):@"unavailable",
        @"bundleId":observed?(id)[NSString stringWithUTF8String:endpoint.sample.bundleId.c_str()]:unavailable,
        @"source":ok?(id)[NSString stringWithUTF8String:App::frontmostSourceName(endpoint.sample.source)]:unavailable,
        @"startedMonoMs":ok?(id)@(endpoint.startedMs):unavailable,
        @"firstObservedMonoMs":ok?(id)@(endpoint.firstObservedMs):unavailable,
        @"observedMonoMs":ok?(id)@(endpoint.observedMs):unavailable,
        @"completedMonoMs":ok?(id)@(endpoint.completedMs):unavailable};
}
inline NSString *describeContextConsistency(const DescribeContext &context){
    switch(context.consistency){
        case DescribeContextConsistency::EndpointsEqual:return @"endpoints_equal_unverified";
        case DescribeContextConsistency::Changed:return @"context_changed";
        case DescribeContextConsistency::Unknown:return @"unknown";
    }return @"unknown";
}
inline NSDictionary *describeContextJSON(const DescribeContext &context){
    return @{@"status":context.consistency==DescribeContextConsistency::Changed?@"context_changed":@"partial",
        @"consistency":describeContextConsistency(context),@"before":describeForegroundJSON(context.before),
        @"after":describeForegroundJSON(context.after),@"captureStartedMonoMs":@(context.captureStartedMs),
        @"captureCompletedMonoMs":@(context.captureCompletedMs),@"atomic":@NO,@"pixelOwnershipVerified":@NO,@"uiStateVerified":@NO};
}
inline NSDictionary *invokeDescribe(const std::shared_ptr<Run> &run,id arguments,TLinkJSManifest *bundle,const Stop &stop,
    const App::ProviderPtr &appProvider={},bool foregroundRunBound=false){
    @autoreleasepool{@try{try{
        DescribePlan plan;
        if(!run||!readDescribePlan(arguments,plan))return Frame::failure(Code::InvalidArgument);
        if(!bundle)return Frame::failure(Code::Unsupported);
        if(!stop)return Frame::failure(Code::Cancelled);
        Code code=stop();if(code!=Code::OK)return Frame::failure(code);
        const auto declared=[&](NSString *name){return [bundle.manifest[@"requiredCapabilities"] containsObject:name]||
            [bundle.manifest[@"optionalCapabilities"] containsObject:name];};
        if(!declared(@"screen.capture")||!declared(@"screen.describe")||(plan.ocr&&!declared(@"ocr.tesseract")))return Frame::failure(Code::PermissionDenied);
        if(plan.foreground&&!declared(@"app.frontmost"))return Frame::failure(Code::PermissionDenied);
        if(plan.foreground&&!foregroundRunBound)return Frame::failure(Code::OwnerMismatch);
        auto parent=TLinkCurrentNativeBudget();
        auto budget=std::make_shared<TLinkNativeBudget>(TLinkNativeBudget::IsolatedOutput{},TLinkNativeDeadline(double(plan.timeoutMs)/1000),plan.outputBytes,false,parent);
        TLinkNativeBudgetScope scope(budget);const Stop check=[&]{return budgetCode(stop,budget);};
        code=check();if(code!=Code::OK)return Frame::failure(code);
        if(!budget->outputAllowed(MinDescribeBytes))return Frame::failure(Code::OutputLimit);
        TLinkScreenDescribe::Admission admission;if(!admission)return Frame::failure(Code::Busy);
        const Stop admitForeground=[&]{
            Code state=check();if(state!=Code::OK)return state;
            state=App::availability(appProvider,Operation::AppFrontmost);return state==Code::OK?check():state;
        };
        const auto readForeground=[&](uint64_t token)->DescribeForegroundEndpoint{
            @try{try{
            DescribeForegroundEndpoint value;
            uint64_t ceiling=TLinkNativeDeadline(0.5);
            if(token){
                uint64_t leaseDeadline=0;value.code=run->ocrDeadline(token,leaseDeadline);if(value.code!=Code::OK)return value;
                ceiling=std::min(ceiling,leaseDeadline);
            }
            // Independent optional foreground child. A child deadline/output
            // refusal cannot shorten or mark the parent description budget.
            auto child=std::make_shared<TLinkNativeBudget>(TLinkNativeBudget::IsolatedOutput{},ceiling,1024,false,budget);
            TLinkNativeBudgetScope stage(child);
            const Stop childStop=[&]{return budgetCode(stop,child);};
            value.code=childStop();if(value.code!=Code::OK)return value;
            if(!appProvider){value.code=Code::Unsupported;return value;}
            auto result=describeForegroundFromResult(appProvider->frontmost(childStop));
            // A terminal provider error already observed must not be masked by a
            // later optional child timeout/output stop. The outer owner/budget is
            // rechecked separately by the description orchestration.
            if(result.code!=Code::OK&&!describeForegroundOptionalFailure(result.code))return result;
            const Code final=childStop();return final==Code::OK?result:describeForegroundFailure(final);
            }catch(...){return describeForegroundFailure(Code::BackendUnavailable);}}
            @catch(__unused NSException *exception){return describeForegroundFailure(Code::BackendUnavailable);}
        };
        auto result=describeObservation(*run,plan,check,
            [&]{
                // Capture admission may run on the main queue; no owner-thread state in this callback.
                return run->capture(MaxTTL,check);
            },[&](uint64_t token){
                OCRResult value;uint64_t leaseDeadline=0;
                value.code=run->ocrDeadline(token,leaseDeadline);if(value.code!=Code::OK)return value;
                auto child=std::make_shared<TLinkNativeBudget>(TLinkNativeBudget::IsolatedOutput{},
                    std::min(TLinkNativeDeadline(double(plan.ocrTimeoutMs)/1000),leaseDeadline),MaxOCRReplyBytes,false,budget);
                TLinkNativeBudgetScope stage(child);
                const Stop ocrStop=[&]{return budgetCode(stop,child);};
                return run->ocr(token,plan.text,ocrStop);
            },admission,App::nowMs,readForeground,admitForeground);
        if(result.code!=Code::OK)return Frame::failure(result.code);
        NSDictionary *ocr=@{@"ok":@YES,@"status":@"skipped",@"boxesStatus":@"unsupported"};
        NSMutableArray *warnings=[NSMutableArray arrayWithArray:plan.foreground?
            @[@"ui_state_not_atomic",@"ui_mapping_unverified",@"ax_unavailable",@"foreground_pixel_ownership_unverified"]:
            @[@"ui_state_not_atomic",@"ui_mapping_unverified",@"ax_context_unavailable"]];
        if(plan.foreground&&result.context.consistency==DescribeContextConsistency::Unknown)[warnings addObject:@"foreground_context_incomplete"];
        if(plan.foreground&&result.context.consistency==DescribeContextConsistency::Changed)[warnings addObject:@"foreground_context_changed"];
        if(!result.geometry.contextStable)[warnings addObject:@"capture_context_unverified"];
        if(plan.ocr){
            if(result.ocrCode==Code::OK){
                NSString *text=ocrText(result.ocr.text);if(!text)return Frame::failure(Code::BackendUnavailable);
                ocr=@{@"ok":@YES,@"status":@"success",@"code":@"ok",@"engine":@"tesseract",@"text":text,
                    @"confidence":result.ocr.confidence==-1?(id)NSNull.null:@(result.ocr.confidence),@"source":@"same_private_capture",
                    @"boxesStatus":@"unsupported"};
            }else{ocr=describeOCRFailure(result.ocrCode);[warnings addObject:@"ocr_incomplete"];}
        }
        NSMutableDictionary *value=[@{@"schema":@"screen_describe_v2",@"version":@2,@"status":@"partial",@"atomic":@NO,
            @"uiStateVerified":@NO,@"deviceQualified":@NO,@"consistency":@"unknown",@"startedMonoMs":@(result.startedMs),
            @"completedMonoMs":@(result.completedMs),@"capture":@{@"width":@(result.frame.width),@"height":@(result.frame.height),
                @"pixelFormat":result.frame.format==Format::BGRA?@"BGRA":@"RGBA",@"retained":@NO,@"released":@YES},
            @"geometry":describeGeometryJSON(result.geometry),@"context":@{@"status":@"unsupported"},
            @"ax":@{@"status":@"unsupported"},@"ocr":ocr,@"warnings":warnings,@"truncated":@NO,
            @"inlineImageStatus":@"unsupported"} mutableCopy];
        if(plan.foreground){
            value[@"context"]=describeContextJSON(result.context);
            if(result.context.consistency==DescribeContextConsistency::Changed){
                value[@"status"]=@"context_changed";value[@"consistency"]=@"context_changed";
            }else if(result.context.consistency==DescribeContextConsistency::EndpointsEqual){
                value[@"consistency"]=@"foreground_endpoints_equal_unverified";
            }
        }
        NSDictionary *reply=@{@"ok":@YES,@"code":@"ok",@"value":value};
        // Optional OCR (16KiB) is the only large variable-size field. Context
        // contains at most two separately bounded 255-byte ASCII identifiers.
        NSData *encoded=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];
        if(!encoded)return Frame::failure(Code::BackendUnavailable);
        if(encoded.length>budget->outputLimit()&&plan.ocr&&result.ocrCode==Code::OK){
            value[@"ocr"]=describeOCRFailure(Code::OutputLimit);value[@"truncated"]=@YES;[warnings addObject:@"output_truncated"];
            encoded=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];
        }
        if(!encoded||encoded.length>plan.outputBytes||!budget->outputAllowed(encoded.length)||
            (parent&&!parent->outputAllowed(encoded.length)))return Frame::failure(Code::OutputLimit);
        code=run->admitDescribe(check);if(code!=Code::OK)return Frame::failure(code);
        if(plan.ocr){code=run->admitOCRProbe(plan.text,check);if(code!=Code::OK)return Frame::failure(code);}
        if(plan.foreground){code=admitForeground();if(code!=Code::OK)return Frame::failure(code);}
        code=check();return code==Code::OK?reply:Frame::failure(code);
    }catch(...){return Frame::failure(Code::BackendUnavailable);}}
    @catch(__unused NSException *exception){return Frame::failure(Code::BackendUnavailable);}}
}
}}
