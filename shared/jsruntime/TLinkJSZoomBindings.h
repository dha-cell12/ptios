#pragma once
#include "TLinkJSZoomCore.h"
#include "TLinkJSTouchBindings.h"

namespace TLinkJSSDK { namespace Zoom {
inline bool readPair(id value,Touch::Pair &out){
    if(![value isKindOfClass:NSArray.class]||[value count]!=2)return false;
    NSArray *pair=value;
    return Touch::point(pair[0],out[0])&&Touch::point(pair[1],out[1]);
}
inline bool readRequest(id value,Request &out){
    if(!Touch::fields(value,@[@"from",@"to",@"durationMs"])||[value count]!=3)return false;
    NSDictionary *options=value;
    Request request;
    if(!readPair(options[@"from"],request.from)||!readPair(options[@"to"],request.to)||
        !Touch::integer(options[@"durationMs"],50,5000,request.durationMs))return false;
    out=std::move(request);return true;
}
inline Touch::Code nativeAvailability(const Touch::DriverPtr &driver){
    @try{try{
        if(!driver)return Touch::Code::Unsupported;
        Touch::SafeDriver safe(*driver);
        if(safe.remoteOperations()||!safe.atomicPairs())return Touch::Code::Unsupported;
        if(!safe.owner().valid())return Touch::Code::OwnerMismatch;
        return safe.availability();
    }catch(...){return Touch::Code::BackendUnavailable;}}
    @catch(__unused NSException *exception){return Touch::Code::BackendUnavailable;}
}
inline Touch::Code stopped(NSString *code){
    if(!code)return Touch::Code::OK;
    for(auto value:{Touch::Code::Cancelled,Touch::Code::Timeout,Touch::Code::OutputLimit,Touch::Code::LicenseRequired,
        Touch::Code::PermissionDenied,Touch::Code::OwnerMismatch,Touch::Code::ContextChanged,Touch::Code::BackendUnavailable}){
        if([code isEqual:[NSString stringWithUTF8String:Touch::name(value)]])return value;
    }
    return Touch::Code::Cancelled;
}
inline NSDictionary *failure(Touch::Code code){
    Touch::Result result;result.code=code;return Touch::reply(result);
}
inline NSDictionary *invoke(id input,const Touch::DriverPtr &driver){
    bool invoked=false;
    @try{try{
        Request request;if(!readRequest(input,request))return Zoom::failure(Touch::Code::InvalidArgument);
        const auto ready=nativeAvailability(driver);if(ready!=Touch::Code::OK)return Zoom::failure(ready);
        Touch::SafeDriver safe(*driver);
        // Observe only the actual injector raster. Never infer frame, physical,
        // UI or render mapping, and never send zoom down the helper RPC.
        const auto owner=safe.owner();
        const uint64_t generation=safe.geometryGeneration();
        double width=0,height=0;
        if(!generation||!safe.geometry(width,height))return Zoom::failure(Touch::Code::BackendUnavailable);
        Prepared plan;const auto prepared=prepare(request,width,height,plan);
        if(prepared!=Touch::Code::OK)return Zoom::failure(prepared);
        const auto admitted=safe.beginOperation(Operation::TouchZoom);
        if(admitted!=Touch::Code::OK)return Zoom::failure(admitted);
        struct OperationScope{Touch::SafeDriver &driver;~OperationScope(){try{driver.endOperation();}catch(...){}}} scope{safe};
        if(safe.geometryGeneration()!=generation||!Touch::same(owner,safe.owner()))return Zoom::failure(Touch::Code::ContextChanged);
        invoked=true;return Touch::reply(execute(plan,owner,safe));
    }catch(...){
        Touch::Result result;result.code=invoked?Touch::Code::OutcomeUncertain:Touch::Code::BackendUnavailable;
        result.started=invoked;result.cleanupComplete=!invoked;return Touch::reply(result);
    }}
    @catch(__unused NSException *exception){
        Touch::Result result;result.code=invoked?Touch::Code::OutcomeUncertain:Touch::Code::BackendUnavailable;
        result.started=invoked;result.cleanupComplete=!invoked;return Touch::reply(result);
    }
}
}}
