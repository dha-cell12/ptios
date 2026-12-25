#ifndef TLINK_SCREEN_DESCRIBE_NATIVE_H
#define TLINK_SCREEN_DESCRIBE_NATIVE_H
#include "TLinkScreenDescribe.h"
#include "TLinkScreenGeometryNative.h"
#import "TLinkAXJSONOutput.h"

using TLinkDescribeReleaser=std::function<bool(uint32_t,const std::shared_ptr<const void> &)>;
using TLinkDescribeExecutor=std::function<NSDictionary *(NSString *,NSDictionary *,const TLinkNativeBudgetPtr &)>;
static inline NSDictionary *TLinkDescribeFailure(NSString *code){return @{@"ok":@NO,@"status":code,@"error":code};}
static inline bool TLinkDescribeBool(id value,bool &out){
    if(![value isKindOfClass:[NSNumber class]]||CFGetTypeID((__bridge CFTypeRef)value)!=CFBooleanGetTypeID())return false;
    out=[value boolValue];return true;
}
static inline bool TLinkDescribeOptions(NSDictionary *input,TLinkScreenDescribe::Options &out,NSString **language){
    if(!TLinkGeometryKeys(input,@[@"timeoutMs",@"maxOutputBytes",@"maxElements",@"ax",@"ocr",@"retainFrame",@"ocrTimeoutMs",@"ocrLanguage"]))return false;
    TLinkScreenDescribe::Options value;
    for(NSString *key in @[@"timeoutMs",@"maxOutputBytes",@"maxElements",@"ocrTimeoutMs"]){
        if(!input[key])continue;double number=0;
        if(!TLinkGeometryNumber(input[key],number)||number<0||number>131072||std::floor(number)!=number)return false;
        if([key isEqual:@"timeoutMs"])value.timeoutMs=(uint64_t)number;
        else if([key isEqual:@"ocrTimeoutMs"])value.ocrTimeoutMs=(uint64_t)number;
        else if([key isEqual:@"maxOutputBytes"])value.outputBytes=(size_t)number;else value.maxElements=(size_t)number;
    }
    if(input[@"ax"]&&!TLinkDescribeBool(input[@"ax"],value.ax))return false;
    if(input[@"ocr"]&&!TLinkDescribeBool(input[@"ocr"],value.ocr))return false;
    if(input[@"retainFrame"]&&!TLinkDescribeBool(input[@"retainFrame"],value.retainFrame))return false;
    NSString *lang=input[@"ocrLanguage"]?:@"eng";
    if(![lang isKindOfClass:[NSString class]]||!lang.length||lang.length>64)return false;
    for(NSUInteger i=0;i<lang.length;++i){const unichar c=[lang characterAtIndex:i];
        if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='+'||c=='-'))return false;}
    if(!TLinkScreenDescribe::valid(value))return false;out=value;if(language)*language=lang;return true;
}
static inline NSArray *TLinkDescribeParts(NSDictionary *result){
    NSString *raw=result[@"raw"];if(![raw isKindOfClass:[NSString class]]||raw.length>131072)return @[];
    NSArray *parts=[[raw stringByTrimmingCharactersInSet:[NSCharacterSet newlineCharacterSet]] componentsSeparatedByString:@";;"];
    return parts.count&&[parts[0] isEqual:@"0"]?[parts subarrayWithRange:NSMakeRange(1,parts.count-1)]:@[];
}
static inline NSDictionary *TLinkDescribeJSONResult(NSDictionary *result){
    if(![result[@"ok"] boolValue])return result;
    NSArray *parts=TLinkDescribeParts(result);NSData *json=parts.count==1?[[NSData alloc] initWithBase64EncodedString:parts[0] options:0]:nil;
    id value=json&&json.length<=98304?[NSJSONSerialization JSONObjectWithData:json options:0 error:nil]:nil;
    return [value isKindOfClass:[NSDictionary class]]?value:TLinkDescribeFailure(@"invalid_component_response");
}
static inline NSString *TLinkDescribeString(id value,NSUInteger maximum){return [value isKindOfClass:[NSString class]]&&[value length]<=maximum?value:@"";}
static inline NSString *TLinkDescribeCode(NSDictionary *value){
    NSString *code=TLinkDescribeString(value[@"error"],160);
    if(!code.length){NSString *raw=TLinkDescribeString(value[@"raw"],512);code=raw?:@"";}
    for(NSString *word in @[@"context_changed",@"expired",@"too_old",@"not_found",@"timeout",@"timed_out",@"cancel",@"too_large",@"unsupported",@"unavailable",@"license"])
        if([code rangeOfString:word options:NSCaseInsensitiveSearch].location!=NSNotFound)return word;
    return @"component_failed";
}
static inline TLinkScreenDescribe::Context TLinkDescribeContext(NSDictionary *value){
    TLinkScreenDescribe::Context result;
    NSString *bundle=TLinkDescribeString(value[@"bundle_id"],256),*generation=nil;double pid=0;
    if([value[@"generation"] isKindOfClass:[NSNumber class]])generation=[value[@"generation"] stringValue];
    else generation=TLinkDescribeString(value[@"generation"],64);
    result.bundle=bundle.UTF8String?:"";result.generation=generation.UTF8String?:"";
    result.valid=[value[@"ok"] boolValue]&&bundle.length&&TLinkGeometryNumber(value[@"pid"],pid)&&pid>=1&&pid<=INT32_MAX&&std::floor(pid)==pid;
    result.pid=result.valid?(int64_t)pid:0;result.changed=[value[@"context_changed"] boolValue]||[TLinkDescribeCode(value) isEqual:@"context_changed"];return result;
}
static inline NSDictionary *TLinkDescribeContextJSON(NSDictionary *value){
    const auto context=TLinkDescribeContext(value);
    return @{@"ok":@(context.valid),@"bundle_id":TLinkDescribeString(value[@"bundle_id"],256),@"pid":@(context.pid),
        @"generation":[NSString stringWithUTF8String:context.generation.c_str()],@"source":TLinkDescribeString(value[@"source"],160),
        @"context_changed":@(context.changed)};
}
// Keep only bounded AX rows, with explicit omissions rather than repaired text.
static inline NSDictionary *TLinkDescribeAX(NSDictionary *value,size_t maximum){
    if(![value[@"ok"] boolValue])return TLinkDescribeFailure(TLinkDescribeCode(value));
    NSMutableArray *rows=[NSMutableArray array];bool omitted=false;
    NSArray *source=[value[@"elements"] isKindOfClass:[NSArray class]]?value[@"elements"]:@[];
    for(id item in source){
        if(TLinkNativeStopped())return TLinkDescribeFailure(@"cancelled_or_timed_out");
        if(rows.count>=maximum){omitted=true;break;}
        if(![item isKindOfClass:[NSDictionary class]]){omitted=true;continue;}
        NSMutableDictionary *row=[NSMutableDictionary dictionary];bool oversized=false;
        for(NSString *key in @[@"label",@"value",@"identifier",@"role"]){id text=item[key];if(!text)continue;
            if(![text isKindOfClass:[NSString class]]||[text length]>1024){oversized=true;break;}row[key]=text;}
        if(oversized){omitted=true;continue;}
        NSDictionary *frame=[item[@"frame"] isKindOfClass:[NSDictionary class]]?item[@"frame"]:@{};
        NSMutableDictionary *rect=[NSMutableDictionary dictionary];
        for(NSString *key in @[@"x",@"y",@"width",@"height"]){double n=0;if(TLinkGeometryNumber(frame[key],n)&&std::abs(n)<=1e7)rect[key]=@(n);}
        row[@"frame"]=rect;[rows addObject:row];
    }
    const bool partial=omitted||!value[@"partial"]||[value[@"partial"] boolValue]||!value[@"truncated"]||[value[@"truncated"] boolValue];
    return @{@"ok":@YES,@"status":partial?@"partial":@"success",@"partial":@(partial),@"truncated":@(omitted||[value[@"truncated"] boolValue]),
        @"elements":rows,@"context":TLinkDescribeContextJSON(value),@"coordinateSpace":@"ui_points",@"hierarchy":@"unsupported"};
}
static inline NSDictionary *TLinkDescribeRunImpl(NSDictionary *input,NSString *runtime,const TLinkDescribeExecutor &execute,const TLinkDescribeReleaser &release){
    using namespace TLinkScreenDescribe;
    Options options;NSString *language=nil;if(!TLinkDescribeOptions(input,options,&language))return TLinkDescribeFailure(@"invalid_options");
    auto caller=TLinkCurrentNativeBudget();
    if(const char *code=stopCode(caller))return TLinkDescribeFailure([NSString stringWithUTF8String:code]);
    const uint64_t startedMonoMs=TLinkGeometryNowMs();
    Admission admission;if(!admission)return TLinkDescribeFailure(@"describe_busy");
    auto budget=std::make_shared<TLinkNativeBudget>(TLinkNativeBudget::IsolatedOutput{},TLinkNativeDeadline(double(options.timeoutMs)/1000),options.outputBytes,false,caller);
    if(budget->outputLimit()<8192)return TLinkDescribeFailure(@"response_too_large");
    TLinkNativeBudgetScope observationScope(budget);Work work;bool workExceeded=false,actorStopped=false;
    auto cleanup=std::make_shared<TLinkNativeBudget>(nullptr,0,1024,true,true);
    FrameLease lease([&](uint32_t frame)->bool{
        @try{try{
            TLinkNativeBudgetScope scope(cleanup);return release(frame,lease.snapshot());
        }catch(...){return false;}}@catch(NSException *exception){(void)exception;return false;}
    });
    auto stopped=[&]()->NSDictionary *{if(actorStopped)return TLinkDescribeFailure(@"cancelled");const char *code=stopCode(budget);return code?TLinkDescribeFailure([NSString stringWithUTF8String:code]):nil;};
    auto call=[&](NSString *operation,NSDictionary *arguments,uint64_t timeout)->NSDictionary *{
        if(stopped())return stopped();
        if(workExceeded)return TLinkDescribeFailure(@"work_limit");
        auto child=std::make_shared<TLinkNativeBudget>(TLinkNativeBudget::IsolatedOutput{},timeout?TLinkNativeDeadline(double(timeout)/1000):0,options.outputBytes,false,budget);
        NSDictionary *result=nil;
        @try{try{@autoreleasepool{
            TLinkNativeBudgetScope scope(child);result=execute(operation,arguments,child);
            if(![result isKindOfClass:[NSDictionary class]])result=TLinkDescribeFailure(@"invalid_component_response");
            BOOL tooLarge=false,stop=false;NSData *encoded=TLinkAXBoundedJSONDataWithStop(result,&tooLarge,&stop);
            if(!encoded)result=TLinkDescribeFailure(@"component_payload_limit");
            else if(!work.admit(encoded.length)){workExceeded=true;result=TLinkDescribeFailure(@"work_limit");}
        }}catch(...){result=TLinkDescribeFailure(@"component_failed");}}@catch(NSException *exception){(void)exception;result=TLinkDescribeFailure(@"component_failed");}
        if(const char *code=stopCode(child))return TLinkDescribeFailure([NSString stringWithUTF8String:code]);
        if(![result[@"ok"] boolValue]&&[TLinkDescribeCode(result) isEqual:@"cancel"])actorStopped=true;
        return result;
    };
    @try{try{
        if(stopped())return stopped();
        NSDictionary *before=call(@"context",@{},0),*geoBefore=call(@"geometry",@{},0);
        NSDictionary *frame=nil;{CaptureScope scope(&lease);frame=call(@"capture",@{},0);}
        if(stopped())return stopped();
        if(![frame[@"ok"] boolValue]||!lease.value())return TLinkDescribeFailure(@"capture_failed");
        const uint32_t identifier=lease.value();double width=0,height=0;
        if(identifier>INT32_MAX||!TLinkGeometryNumber(frame[@"width"],width)||!TLinkGeometryNumber(frame[@"height"],height)||
           !TLinkScreenGeometry::validPixels(TLinkScreenGeometry::Size{width,height}))return TLinkDescribeFailure(@"invalid_frame_metadata");
        NSDictionary *reference=@{@"frameId":@(identifier)};
        NSDictionary *geometry=call(@"geometry",reference,0);
        if(stopped())return stopped();
        NSDictionary *storedGeometry=[geometry[@"geometry"] isKindOfClass:[NSDictionary class]]?geometry[@"geometry"]:@{};
        NSDictionary *pixels=[storedGeometry[@"capturePixels"] isKindOfClass:[NSDictionary class]]?storedGeometry[@"capturePixels"]:@{};
        if(![geometry[@"ok"] boolValue]||![storedGeometry[@"pixelsVerified"] boolValue]||
           [storedGeometry[@"frameId"] unsignedIntValue]!=identifier||[pixels[@"width"] doubleValue]!=width||[pixels[@"height"] doubleValue]!=height)
            return TLinkDescribeFailure(@"frame_geometry_unavailable");
        NSDictionary *ax=options.ax?TLinkDescribeAX(call(@"ax",@{@"maxElements":@(options.maxElements)},0),options.maxElements):@{@"ok":@YES,@"status":@"skipped"};
        NSDictionary *ocr=@{@"ok":@YES,@"status":@"skipped"};
        if(options.ocr){
            ocr=call(@"ocr",@{@"frameId":@(identifier),@"width":@(width),@"height":@(height),@"lang":language},options.ocrTimeoutMs);
            if(![ocr[@"ok"] boolValue])ocr=TLinkDescribeFailure(TLinkDescribeCode(ocr));
            else{NSString *text=TLinkDescribeString(ocr[@"text"],16384);const bool truncated=![text isEqual:ocr[@"text"]];double confidence=0;
                const bool validConfidence=TLinkGeometryNumber(ocr[@"confidence"],confidence)&&confidence>=0&&confidence<=100;
                ocr=@{@"ok":@YES,@"status":truncated?@"partial":@"success",@"truncated":@(truncated),@"text":text,
                    @"confidence":validConfidence?(id)@(confidence):[NSNull null],@"sourceFrameId":@(identifier),@"boxesStatus":@"unsupported"};}
        }
        NSDictionary *after=call(@"context",@{},0),*geoAfter=call(@"geometry",@{},0);
        // Revalidate the actual retained frame after all potentially opaque work.
        NSDictionary *fresh=call(@"geometry",reference,0);
        if(stopped())return stopped();
        if(workExceeded)return TLinkDescribeFailure(@"work_limit");
        if(![fresh[@"ok"] boolValue])return TLinkDescribeFailure(@"expired");
        auto a=TLinkDescribeContext(before),b=TLinkDescribeContext(after);
        NSDictionary *ga=geoBefore[@"geometry"],*gb=geoAfter[@"geometry"];
        const bool known=[ga[@"sampleVerified"] boolValue]&&[gb[@"sampleVerified"] boolValue];
        const bool changed=known&&![ga[@"generation"] isEqual:gb[@"generation"]];
        auto consistency=compare(a,b,known,changed);
        if(consistency==Consistency::EndpointsEqual&&![storedGeometry[@"contextStable"] boolValue])consistency=Consistency::Unknown;
        if([ax[@"error"] isEqual:@"context_changed"])consistency=Consistency::Changed;
        NSDictionary *axContext=ax[@"context"];
        if(options.ax&&[ax[@"ok"] boolValue]&&compare(a,TLinkDescribeContext(axContext),true,false)==Consistency::Changed)consistency=Consistency::Changed;
        NSMutableDictionary *capture=[@{@"ok":@YES,@"status":@"success",@"sourceFrameId":@(identifier),@"width":@(width),@"height":@(height),
            @"retained":@(options.retainFrame),@"ttlMs":@5000,@"lifetime":options.retainFrame?@"caller_release_ttl_eviction_or_run_stop":@"released_before_return"} mutableCopy];
        NSMutableArray *warnings=[NSMutableArray arrayWithObject:@"ui_state_not_atomic"];
        if(![storedGeometry[@"verified"] boolValue])[warnings addObject:@"ui_mapping_unverified"];
        if(![storedGeometry[@"contextStable"] boolValue])[warnings addObject:@"capture_context_unverified"];
        if(consistency==Consistency::Unknown)[warnings addObject:@"context_unverified"];
        if(consistency==Consistency::Changed)[warnings addObject:@"context_changed"];
        if(options.ax&&(![ax[@"ok"] boolValue]||[ax[@"partial"] boolValue]))[warnings addObject:@"ax_incomplete"];
        if(options.ocr&&(![ocr[@"ok"] boolValue]||[ocr[@"truncated"] boolValue]))[warnings addObject:@"ocr_incomplete"];
        NSMutableDictionary *result=[@{@"ok":@YES,@"schema":@"screen_describe_v1",@"version":@1,@"runtime":runtime,
            @"startedMonoMs":@(startedMonoMs),@"componentsFinishedMonoMs":@(TLinkGeometryNowMs()),
            @"status":consistency==Consistency::Changed?@"context_changed":@"partial",@"atomic":@NO,@"uiStateVerified":@NO,
            @"consistency":consistency==Consistency::Changed?@"context_changed":consistency==Consistency::EndpointsEqual?@"endpoints_equal_unverified":@"unknown",
            @"context":@{@"before":TLinkDescribeContextJSON(before),@"after":TLinkDescribeContextJSON(after)},
            @"capture":capture,@"geometry":[geometry[@"ok"] boolValue]?(geometry[@"geometry"]?:@{}):TLinkDescribeFailure(TLinkDescribeCode(geometry)),
            @"ax":ax,@"ocr":ocr,@"warnings":warnings,@"truncated":@NO,@"workBytes":@(work.used()),@"inlineImageStatus":@"unsupported"} mutableCopy];
        if(!options.retainFrame&&!lease.reset()&&!lease.reset())return TLinkDescribeFailure(@"cleanup_failed");
        NSData *encoded=nil;
        for(unsigned attempt=0;attempt<3;++attempt){
            auto output=std::make_shared<TLinkNativeBudget>(TLinkNativeBudget::IsolatedOutput{},0,options.outputBytes,false,budget);
            TLinkNativeBudgetScope scope(output);BOOL tooLarge=false,stop=false;encoded=TLinkAXBoundedJSONDataWithStop(result,&tooLarge,&stop);
            if(encoded)break;
            result[@"truncated"]=@YES;
            if(!attempt)[warnings addObject:@"output_truncated"];
            if(attempt==0&&options.ax)result[@"ax"]=@{@"ok":@YES,@"status":@"partial",@"truncated":@YES,@"elements":@[],@"error":@"output_limit"};
            else result[@"ocr"]=@{@"ok":@NO,@"status":@"partial",@"truncated":@YES,@"sourceFrameId":@(identifier),@"error":@"output_limit"};
        }
        if(stopped())return stopped();
        if(!encoded||!budget->outputAllowed(encoded.length)||(caller&&!caller->outputAllowed(encoded.length)))return TLinkDescribeFailure(@"response_too_large");
        NSDictionary *validation=call(@"validate",reference,0);if(stopped())return stopped();
        if(![validation[@"ok"] boolValue])return TLinkDescribeFailure(TLinkDescribeCode(validation));
        if(options.retainFrame){
            NSDictionary *retained=call(@"retain",reference,0);if(stopped())return stopped();
            if(![retained[@"ok"] boolValue])return TLinkDescribeFailure(@"retain_failed");
            lease.transfer(); // Prepared native result is the ownership handoff boundary.
        }
        return result;
    }catch(...){return TLinkDescribeFailure(@"describe_failed");}}@catch(NSException *exception){(void)exception;return TLinkDescribeFailure(@"describe_failed");}
}
static inline NSDictionary *TLinkDescribeRun(NSDictionary *input,NSString *runtime,const TLinkDescribeExecutor &execute,const TLinkDescribeReleaser &release){
    @try{try{return TLinkDescribeRunImpl(input,runtime,execute,release);}catch(...){return TLinkDescribeFailure(@"describe_failed");}}
    @catch(NSException *exception){(void)exception;return TLinkDescribeFailure(@"describe_failed");}
}
#endif
