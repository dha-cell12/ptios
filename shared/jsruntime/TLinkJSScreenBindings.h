#pragma once
#include "TLinkJSDeviceBindings.h"

namespace TLinkJSSDK { namespace Device {
inline NSDictionary *geometryValue(const ScreenResult &result){
    const auto &s=result.screen;
    const auto size=[](TLinkScreenGeometry::Size value)->NSDictionary *{return @{@"width":@(value.width),@"height":@(value.height)};};
    const auto extent=[](Coordinate::Extent value)->id{
        return Coordinate::validPixels(value)?(id)@{@"width":@(value.width),@"height":@(value.height)}:NSNull.null;
    };
    const bool render=Coordinate::validPixels(result.renderPixels),touch=Coordinate::validTouchPixels(result.touchPixels);
    const bool generation=s.geometryGeneration>0&&s.geometryGeneration<=9007199254740991ULL;
    return @{@"schema":@"screen_geometry_v2",@"version":@2,@"status":@"partial",@"source":@"UIScreen.mainScreen",
        @"mode":@"liveDisplay",@"origin":@"top_left",@"coordinates":@"continuous_edges",
        @"uiPoints":size(s.ui),@"referencePoints":size(s.fixed),@"nativeDisplayPixels":size(s.nativePixels),
        @"referenceSource":@"UIScreen.fixedCoordinateSpace",@"scale":@(s.scale),@"nativeScale":@(s.nativeScale),
        @"scaleSource":@"UIScreen.scale",@"nativeScaleSource":@"UIScreen.nativeScale",
        @"renderPixels":extent(result.renderPixels),@"renderPixelsSource":render?@"UIScreen.bounds*UIScreen.scale":@"unavailable",
        @"renderPixelsVerified":@NO,@"touchPixels":extent(result.touchPixels),
        @"touchPixelsSource":touch?@"numeric_touch_endpoint":@"unavailable",@"touchMapping":@"unverified",
        @"touchGeometryGeneration":touch?(id)@(result.touchGeometryGeneration):NSNull.null,
        @"geometryGeneration":generation?(id)@(s.geometryGeneration):NSNull.null,
        @"capturePixels":NSNull.null,@"capturePoints":NSNull.null,@"pixelsVerified":@NO,
        @"orientation":@"unknown",@"orientationSource":@"unavailable",@"rotationTracked":@NO,
        @"uiMapping":@"unsupported",@"contextStable":@NO,@"verified":@NO,@"deviceQualified":@NO,
        @"atomic":@NO,@"cache":@"none",@"consistency":@"endpoint_samples_equal",
        @"startedMonoMs":@(result.startedMs),@"completedMonoMs":@(result.completedMs)};
}
// The operation is selected by trusted host wrappers; JS cannot supply it.
inline NSDictionary *invokeScreen(id arguments,const ProviderPtr &provider,const Stop &stop,Operation operation=Operation::ScreenSize){
    @try{try{
        const bool geometry=operation==Operation::ScreenGeometry;
        if(!geometry&&operation!=Operation::ScreenSize)return Device::failure(Code::InvalidArgument);
        if(![arguments isKindOfClass:NSArray.class]||[arguments count]!=0)return Device::failure(Code::InvalidArgument);
        if(!stop)return Device::failure(Code::Cancelled);
        Code code=stop();if(code!=Code::OK)return Device::failure(code);if(!provider)return Device::failure(Code::Unsupported);
        const size_t maxBytes=geometry?4096:2048;auto parent=TLinkCurrentNativeBudget();
        auto budget=parent?std::make_shared<TLinkNativeBudget>(TLinkNativeDeadline(2),parent):
            std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(2),maxBytes);
        TLinkNativeBudgetScope scope(budget);
        const Stop check=[&]{
            const Code caller=stop();if(caller!=Code::OK)return caller;
            switch(budget->reason()){
                case TLinkNativeStop::Cancelled:return Code::Cancelled;case TLinkNativeStop::Deadline:return Code::Timeout;
                case TLinkNativeStop::OutputLimit:return Code::OutputLimit;case TLinkNativeStop::None:return Code::OK;
            }return Code::Cancelled;
        };
        TLinkSystemStatus::Admission admission;if(!admission)return Device::failure(Code::Busy);
        const ScreenResult result=geometry?provider->geometryUnderAdmission(check,App::nowMs,admission):provider->screenUnderAdmission(check,App::nowMs,admission);
        if(result.code!=Code::OK)return Device::failure(result.code);
        const auto &s=result.screen;
        NSDictionary *value=geometry?geometryValue(result):@{
            @"schema":@"screen_size_v2",@"status":@"partial",@"source":@"UIScreen.nativeBounds",@"coordinateSpace":@"native-pixels",
            @"reference":@"native-display",@"width":@(s.nativePixels.width),@"height":@(s.nativePixels.height),
            @"scale":@(s.scale),@"nativeScale":@(s.nativeScale),@"orientation":@"unknown",@"rotationTracked":@NO,
            @"capturePixels":NSNull.null,@"uiMapping":@"unsupported",@"verified":@NO,@"deviceQualified":@NO,
            @"atomic":@NO,@"cache":@"none",@"consistency":@"endpoint_samples_equal",
            @"startedMonoMs":@(result.startedMs),@"completedMonoMs":@(result.completedMs)};
        NSDictionary *reply=@{@"ok":@YES,@"code":@"ok",@"value":value};
        code=check();if(code!=Code::OK)return Device::failure(code);
        code=availability(provider,operation);if(code!=Code::OK)return Device::failure(code);
        NSData *encoded=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];
        if(!encoded||encoded.length>maxBytes||!budget->outputAllowed(encoded.length))return Device::failure(Code::OutputLimit);
        code=availability(provider,operation);if(code!=Code::OK)return Device::failure(code);
        code=check();return code==Code::OK?reply:Device::failure(code);
    }catch(...){return Device::failure(Code::BackendUnavailable);}}
    @catch(__unused NSException *exception){return Device::failure(Code::BackendUnavailable);}
}
inline NSDictionary *invokeGeometry(id arguments,const ProviderPtr &provider,const Stop &stop){
    @autoreleasepool {return invokeScreen(arguments,provider,stop,Operation::ScreenGeometry);}
}
}}
