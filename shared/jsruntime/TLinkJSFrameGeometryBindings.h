#pragma once
#include "TLinkJSFrameBindings.h"

namespace TLinkJSSDK { namespace Frame {
inline NSDictionary *frameGeometryJSON(const GeometryResult &result){
    const auto &geometry=result.snapshot;
    const auto &sample=geometry.sample;
    const auto size=[](TLinkScreenGeometry::Size value)->NSDictionary *{
        return @{@"width":@(value.width),@"height":@(value.height)};
    };
    id unavailable=NSNull.null;
    return @{@"schema":@"frame_geometry_v2",@"source":@"stored_capture_snapshot",@"status":@"partial",
        @"coordinateSpace":@"frame-pixels",@"origin":@"top_left",
        @"capturePixels":@{@"width":@(result.frame.width),@"height":@(result.frame.height)},
        @"pixelFormat":result.frame.format==Format::BGRA?@"BGRA":@"RGBA",
        @"sampleAvailable":@(sample.valid),@"uiPoints":sample.valid?(id)size(sample.ui):unavailable,
        @"referencePoints":sample.valid?(id)size(sample.fixed):unavailable,
        @"nativeDisplayPixels":sample.valid?(id)size(sample.nativePixels):unavailable,
        @"scale":sample.valid?(id)@(sample.scale):unavailable,
        @"nativeScale":sample.valid?(id)@(sample.nativeScale):unavailable,
        @"geometryGeneration":@(geometry.generation),@"observedMonoMs":@(geometry.observedMs),
        @"captureEndpointSamplesEqual":@(geometry.contextStable),@"orientation":@"unknown",
        @"rotationTracked":@NO,@"pixelsVerified":@NO,@"verified":@NO,@"uiMapping":@"unsupported",
        @"touchMappingVerified":@NO,@"captureMappingVerified":@NO,@"atomic":@NO,@"deviceQualified":@NO};
}
inline NSDictionary *invokeFrameGeometry(const std::shared_ptr<Run> &frames,id tokenValue,const Stop &stop){
    @autoreleasepool{@try{try{
        double token=0;
        if(!frames||!Storage::integerNumber(tokenValue,1,double(MaxToken),token))return Frame::failure(Code::InvalidArgument);
        if(!stop)return Frame::failure(Code::Cancelled);
        auto parent=TLinkCurrentNativeBudget();
        auto budget=parent?std::make_shared<TLinkNativeBudget>(TLinkNativeDeadline(2),parent):
            std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(2),MaxFrameGeometryReplyBytes);
        TLinkNativeBudgetScope scope(budget);
        const Stop check=[&]{return budgetCode(stop,budget);};
        Code code=check();if(code!=Code::OK)return Frame::failure(code);
        if(!budget->outputAllowed(512))return Frame::failure(Code::OutputLimit);
        // geometry() rejoins both the exact stored native owner and local TTL;
        // the initial snapshot is validated before any Objective-C boxing.
        const auto value=frames->geometry(uint64_t(token),check);
        if(value.code!=Code::OK)return Frame::failure(value.code);
        NSDictionary *reply=@{@"ok":@YES,@"code":@"ok",@"value":frameGeometryJSON(value)};
        NSData *encoded=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];
        if(!encoded)return Frame::failure(Code::BackendUnavailable);
        if(encoded.length>MaxFrameGeometryReplyBytes||!budget->outputAllowed(encoded.length))return Frame::failure(Code::OutputLimit);
        // Re-read only immutable stored geometry through the native owner
        // adapter. No recapture, pixel delivery, live display query or token
        // returned; a replaced/expired frame or changed snapshot cannot escape.
        code=frames->admitGeometryPublication(uint64_t(token),value,check);
        return code==Code::OK?reply:Frame::failure(code);
    }catch(...){return Frame::failure(Code::BackendUnavailable);}}
    @catch(__unused NSException *exception){return Frame::failure(Code::BackendUnavailable);}}
}
}}
