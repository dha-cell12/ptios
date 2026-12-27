#pragma once
#include "TLinkJSFrameBindings.h"
#include "TLinkJSDescribeProbe.h"

namespace TLinkJSSDK { namespace Frame {
inline bool readDescribePlan(id arguments,DescribePlan &plan){
    if(![arguments isKindOfClass:NSDictionary.class]||[arguments count]!=4)return false;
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
inline NSDictionary *invokeDescribe(const std::shared_ptr<Run> &run,id arguments,TLinkJSManifest *bundle,const Stop &stop){
    @autoreleasepool{@try{try{
        DescribePlan plan;
        if(!run||!readDescribePlan(arguments,plan))return failure(Code::InvalidArgument);
        if(!bundle)return failure(Code::Unsupported);
        if(!stop)return failure(Code::Cancelled);
        Code code=stop();if(code!=Code::OK)return failure(code);
        const auto declared=[&](NSString *name){return [bundle.manifest[@"requiredCapabilities"] containsObject:name]||
            [bundle.manifest[@"optionalCapabilities"] containsObject:name];};
        if(!declared(@"screen.capture")||!declared(@"screen.describe")||(plan.ocr&&!declared(@"ocr.tesseract")))return failure(Code::PermissionDenied);
        auto parent=TLinkCurrentNativeBudget();
        auto budget=std::make_shared<TLinkNativeBudget>(TLinkNativeBudget::IsolatedOutput{},TLinkNativeDeadline(double(plan.timeoutMs)/1000),plan.outputBytes,false,parent);
        TLinkNativeBudgetScope scope(budget);const Stop check=[&]{return budgetCode(stop,budget);};
        code=check();if(code!=Code::OK)return failure(code);
        if(!budget->outputAllowed(MinDescribeBytes))return failure(Code::OutputLimit);
        TLinkScreenDescribe::Admission admission;if(!admission)return failure(Code::Busy);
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
            },admission);
        if(result.code!=Code::OK)return failure(result.code);
        NSDictionary *ocr=@{@"ok":@YES,@"status":@"skipped",@"boxesStatus":@"unsupported"};
        NSMutableArray *warnings=[NSMutableArray arrayWithArray:@[@"ui_state_not_atomic",@"ui_mapping_unverified",@"ax_context_unavailable"]];
        if(!result.geometry.contextStable)[warnings addObject:@"capture_context_unverified"];
        if(plan.ocr){
            if(result.ocrCode==Code::OK){
                NSString *text=ocrText(result.ocr.text);if(!text)return failure(Code::BackendUnavailable);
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
        NSDictionary *reply=@{@"ok":@YES,@"code":@"ok",@"value":value};
        // One bounded UTF-8 text value (16KiB) is the only variable-size component.
        NSData *encoded=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];
        if(!encoded)return failure(Code::BackendUnavailable);
        if(encoded.length>budget->outputLimit()&&plan.ocr&&result.ocrCode==Code::OK){
            value[@"ocr"]=describeOCRFailure(Code::OutputLimit);value[@"truncated"]=@YES;[warnings addObject:@"output_truncated"];
            encoded=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];
        }
        if(!encoded||encoded.length>plan.outputBytes||!budget->outputAllowed(encoded.length)||
            (parent&&!parent->outputAllowed(encoded.length)))return failure(Code::OutputLimit);
        code=run->admitDescribe(check);if(code!=Code::OK)return failure(code);
        if(plan.ocr){code=run->admitOCRProbe(plan.text,check);if(code!=Code::OK)return failure(code);}
        code=check();return code==Code::OK?reply:failure(code);
    }catch(...){return failure(Code::BackendUnavailable);}}
    @catch(__unused NSException *exception){return failure(Code::BackendUnavailable);}}
}
}}
