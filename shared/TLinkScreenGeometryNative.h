#ifndef TLINK_SCREEN_GEOMETRY_NATIVE_H
#define TLINK_SCREEN_GEOMETRY_NATIVE_H
#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#import <CoreGraphics/CoreGraphics.h>
#include "TLinkScreenGeometry.h"
#include "TLinkNativeDispatch.h"

// Protocols keep the production sampler usable by the Foundation fixture without
// importing UIKit on macOS. Missing selectors yield an explicit partial result.
@protocol TLinkGeometryCoordinateSpace <NSObject>
- (CGRect)bounds;
@end
@protocol TLinkGeometryScreen <TLinkGeometryCoordinateSpace>
+ (id)mainScreen;
- (id<TLinkGeometryCoordinateSpace>)fixedCoordinateSpace;
- (CGRect)nativeBounds;
- (CGFloat)scale;
- (CGFloat)nativeScale;
@end

static inline uint64_t TLinkGeometryNowMs(){return TLinkNativeNowNs()/1000000;}
static inline TLinkScreenGeometry::Snapshot TLinkGeometryObserve(){
    using namespace TLinkScreenGeometry;
    __block Sample sample;
    const auto read=^{
        @try{
            Class<TLinkGeometryScreen> factory=(Class<TLinkGeometryScreen>)NSClassFromString(@"UIScreen");
            id<TLinkGeometryScreen> screen=[factory respondsToSelector:@selector(mainScreen)]?[factory mainScreen]:nil;
            if(!screen||![screen respondsToSelector:@selector(bounds)]||![screen respondsToSelector:@selector(scale)]||
               ![screen respondsToSelector:@selector(nativeBounds)]||![screen respondsToSelector:@selector(nativeScale)]||
               ![screen respondsToSelector:@selector(fixedCoordinateSpace)])return;
            id<TLinkGeometryCoordinateSpace> fixed=[screen fixedCoordinateSpace];if(!fixed||![fixed respondsToSelector:@selector(bounds)])return;
            const CGRect ui=[screen bounds],reference=[fixed bounds],native=[screen nativeBounds];
            Sample value;value.ui=TLinkScreenGeometry::Size{ui.size.width,ui.size.height};value.fixed=TLinkScreenGeometry::Size{reference.size.width,reference.size.height};
            value.nativePixels=TLinkScreenGeometry::Size{native.size.width,native.size.height};value.scale=[screen scale];value.nativeScale=[screen nativeScale];
            // UIScreen has no verified frontmost-app orientation in either daemon.
            // No aspect-ratio inference and no arbitrary application/scene selection.
            value.valid=ui.origin.x==0&&ui.origin.y==0&&reference.origin.x==0&&reference.origin.y==0&&native.origin.x==0&&native.origin.y==0&&
                validSize(value.ui)&&validSize(value.fixed)&&validSize(value.nativePixels)&&validScale(value.scale)&&validScale(value.nativeScale);
            if(value.valid)sample=value;
        }@catch(NSException *exception){(void)exception;}
    };
    // Selector introspection is thread-safe and does not access UIKit state.
    // In headless processes without a complete screen provider, do not enqueue
    // work merely to discover that it cannot supply a meaningful observation.
    Class screenClass=NSClassFromString(@"UIScreen");
    const bool supported=[screenClass instancesRespondToSelector:@selector(fixedCoordinateSpace)]&&
        [screenClass instancesRespondToSelector:@selector(nativeBounds)]&&[screenClass instancesRespondToSelector:@selector(nativeScale)];
    if(supported&&!TLinkNativeStopped()){
        if([NSThread isMainThread])read();else TLinkNativeDispatchSync(dispatch_get_main_queue(),read);
    }
    static Tracker tracker;
    return tracker.observe(sample,TLinkGeometryNowMs());
}
static inline bool TLinkGeometryNumber(id value,double &out){
    if(![value isKindOfClass:[NSNumber class]]||CFGetTypeID((__bridge CFTypeRef)value)==CFBooleanGetTypeID())return false;
    out=[value doubleValue];return TLinkScreenGeometry::finite(out);
}
static inline bool TLinkGeometryKeys(NSDictionary *value,NSArray *keys){
    if(![value isKindOfClass:[NSDictionary class]]||value.count>keys.count)return false;
    for(id key in value)if(![key isKindOfClass:[NSString class]]||![keys containsObject:key])return false;
    return true;
}
static inline bool TLinkGeometrySpace(id value,TLinkScreenGeometry::Space &out){
    using namespace TLinkScreenGeometry;
    if([value isEqual:@"capture_pixels"])out=Space::Pixels;
    else if([value isEqual:@"capture_points"])out=Space::CapturePoints;
    else if([value isEqual:@"normalized"])out=Space::Normalized;
    else if([value isEqual:@"ui_points"])out=Space::UIPoints;
    else return false;return true;
}
struct TLinkGeometryQuery {
    uint32_t frameId=0;uint64_t maxAgeMs=0;
    bool conversion=false,rectangle=false,clamp=false,rounded=false;
    TLinkScreenGeometry::Space from=TLinkScreenGeometry::Space::Pixels,to=TLinkScreenGeometry::Space::Pixels;
    TLinkScreenGeometry::Rect rect;
    TLinkScreenGeometry::Point point;
};
static inline bool TLinkGeometryParse(NSDictionary *options,TLinkGeometryQuery &query){
    if(!TLinkGeometryKeys(options,@[@"frameId",@"maxAgeMs",@"convert"]))return false;
    TLinkGeometryQuery value;double number=0;
    if(options[@"frameId"]){if(!TLinkGeometryNumber(options[@"frameId"],number)||number<1||number>UINT32_MAX||std::floor(number)!=number)return false;value.frameId=(uint32_t)number;}
    if(options[@"maxAgeMs"]){if(!value.frameId||!TLinkGeometryNumber(options[@"maxAgeMs"],number)||number<0||number>5000||std::floor(number)!=number)return false;value.maxAgeMs=(uint64_t)number;}
    if(options[@"convert"]){
        NSDictionary *convert=options[@"convert"];
        if(!value.frameId||!TLinkGeometryKeys(convert,@[@"from",@"to",@"point",@"rect",@"round",@"clamp"])||
           !TLinkGeometrySpace(convert[@"from"],value.from)||!TLinkGeometrySpace(convert[@"to"],value.to))return false;
        if((convert[@"point"]!=nil)==(convert[@"rect"]!=nil))return false;
        value.conversion=true;value.rectangle=convert[@"rect"]!=nil;
        NSArray *coords=convert[value.rectangle?@"rect":@"point"];
        if(![coords isKindOfClass:[NSArray class]]||coords.count!=(value.rectangle?4:2))return false;
        double values[4]={0,0,0,0};for(NSUInteger i=0;i<coords.count;++i)if(!TLinkGeometryNumber(coords[i],values[i]))return false;
        value.point=TLinkScreenGeometry::Point{values[0],values[1]};value.rect=TLinkScreenGeometry::Rect{values[0],values[1],values[2],values[3]};
        id round=convert[@"round"]?:@"none";
        if(![round isEqual:@"none"]){if(![round isEqual:(value.rectangle?@"outward":@"nearest")])return false;value.rounded=true;}
        if(convert[@"clamp"]){id clamp=convert[@"clamp"];if(![clamp isKindOfClass:[NSNumber class]]||CFGetTypeID((__bridge CFTypeRef)clamp)!=CFBooleanGetTypeID())return false;value.clamp=[clamp boolValue];}
    }
    query=value;return true;
}
static inline NSString *TLinkGeometryBody(NSDictionary *options){
    TLinkGeometryQuery query;if(!TLinkGeometryParse(options,query))return nil;
    NSData *json=[NSJSONSerialization dataWithJSONObject:options options:0 error:nil];
    return json&&json.length<=2048?[@"geometry_v2;;" stringByAppendingString:[json base64EncodedStringWithOptions:0]]:nil;
}
static inline bool TLinkGeometryReadBody(NSString *body,TLinkGeometryQuery &query){
    if(![body isKindOfClass:[NSString class]]||body.length>2800||![body hasPrefix:@"geometry_v2;;"])return false;
    NSString *encoded=[body substringFromIndex:13];
    // Strict base64, including canonical padding. Never accept extra wire fields.
    NSData *json=[[NSData alloc] initWithBase64EncodedString:encoded options:0];
    if(!json||!json.length||json.length>2048||![[json base64EncodedStringWithOptions:0] isEqual:encoded])return false;
    id options=[NSJSONSerialization JSONObjectWithData:json options:0 error:nil];return TLinkGeometryParse(options,query);
}
static inline NSDictionary *TLinkGeometrySize(TLinkScreenGeometry::Size size){return @{@"width":@(size.width),@"height":@(size.height)};}
static inline NSString *TLinkGeometryEncode(const TLinkScreenGeometry::Snapshot &snapshot,const TLinkGeometryQuery &query,NSString *runtime,NSString **error){
    using namespace TLinkScreenGeometry;
    uint64_t ageMs=0;if(!age(snapshot,TLinkGeometryNowMs(),ageMs)){if(error)*error=@"geometry_clock_invalid";return nil;}
    NSMutableDictionary *result=[@{
        @"schema":@"screen_geometry_v2",@"version":@2,@"runtime":runtime,@"status":(snapshot.captured||snapshot.sample.valid)?@"partial":@"unsupported",
        @"source":query.frameId?@"stored_frame":@"UIScreen.mainScreen",@"frameId":@(query.frameId),
        @"generation":@(snapshot.generation),@"generationSource":@"observed_screen_fields",@"rotationTracked":@NO,
        @"observedMonoMs":@(snapshot.observedMs),@"ageMs":@(ageMs),
        @"origin":@"top_left",@"coordinates":@"continuous_edges",@"contextStable":@(snapshot.contextStable),
        @"sampleVerified":@(snapshot.sample.valid),@"pixelsVerified":@(snapshot.captured),@"verified":@(snapshot.uiMappingVerified),
        @"reliability":(snapshot.captured||snapshot.sample.valid)?@"partial_unverified_ui_mapping":@"unavailable",@"referenceSource":@"UIScreen.fixedCoordinateSpace",
        @"orientation":[NSString stringWithUTF8String:name(snapshot.captureOrientation)],@"orientationSource":@"unavailable",
        @"uiMapping":@"unsupported",@"uiPoints":snapshot.sample.valid?TLinkGeometrySize(snapshot.sample.ui):(id)[NSNull null],
        @"referencePoints":snapshot.sample.valid?TLinkGeometrySize(snapshot.sample.fixed):(id)[NSNull null],
        @"nativeDisplayPixels":snapshot.sample.valid?TLinkGeometrySize(snapshot.sample.nativePixels):(id)[NSNull null],
        @"capturePixels":snapshot.captured?TLinkGeometrySize(snapshot.pixels):(id)[NSNull null],
        @"scale":snapshot.sample.valid?@(snapshot.sample.scale):(id)[NSNull null],
        @"nativeScale":snapshot.sample.valid?@(snapshot.sample.nativeScale):(id)[NSNull null],
        @"scaleSource":@"UIScreen.scale",@"nativeScaleSource":@"UIScreen.nativeScale",
        @"consistency":query.frameId?(snapshot.contextStable?@"capture_endpoint_samples_equal":@"unverified_or_context_changed"):@"live_sample_only"
    } mutableCopy];
    TLinkScreenGeometry::Size points;result[@"capturePoints"]=extent(snapshot,Space::CapturePoints,points)?TLinkGeometrySize(points):(id)[NSNull null];
    if(query.conversion){
        const char *failure=nullptr;
        if(query.rectangle){TLinkScreenGeometry::Rect rect;failure=convertRect(snapshot,query.from,query.to,query.rect,rect,query.clamp,query.rounded);
            if(!failure)result[@"converted"]=@[@(rect.x),@(rect.y),@(rect.width),@(rect.height)];
        }else{TLinkScreenGeometry::Point point;failure=convert(snapshot,query.from,query.to,query.point,point,query.clamp,query.rounded);
            if(!failure)result[@"converted"]=@[@(point.x),@(point.y)];}
        if(failure){if(error)*error=[NSString stringWithUTF8String:failure];return nil;}
    }
    NSData *json=[NSJSONSerialization dataWithJSONObject:result options:0 error:nil];
    if(!json||json.length>8192){if(error)*error=@"geometry_response_too_large";return nil;}
    return [json base64EncodedStringWithOptions:0];
}
static inline NSDictionary *TLinkGeometryDecodeResult(NSDictionary *result){
    if(![result[@"ok"] boolValue]){
        if([result[@"error"] isKindOfClass:[NSString class]])return result;
        NSString *failed=result[@"raw"];NSArray *fields=([failed isKindOfClass:[NSString class]]&&failed.length<=12000)?
            [[failed stringByTrimmingCharactersInSet:[NSCharacterSet newlineCharacterSet]] componentsSeparatedByString:@";;"]:@[];
        NSMutableDictionary *failure=[NSMutableDictionary dictionaryWithDictionary:result?:@{}];
        failure[@"ok"]=@NO;failure[@"error"]=fields.count>1?fields[1]:@"geometry_failed";return failure;
    }
    NSString *raw=result[@"raw"];
    if(![raw isKindOfClass:[NSString class]]||raw.length>12000)return @{@"ok":@NO,@"error":@"geometry_invalid_response"};
    NSArray *parts=[[raw stringByTrimmingCharactersInSet:[NSCharacterSet newlineCharacterSet]] componentsSeparatedByString:@";;"];
    NSData *json=parts.count==2?[[NSData alloc] initWithBase64EncodedString:parts[1] options:0]:nil;
    id geometry=json&&json.length<=8192?[NSJSONSerialization JSONObjectWithData:json options:0 error:nil]:nil;
    if(![geometry isKindOfClass:[NSDictionary class]]||![geometry[@"schema"] isEqual:@"screen_geometry_v2"])
        return @{@"ok":@NO,@"error":@"geometry_invalid_response"};
    NSMutableDictionary *decoded=[result mutableCopy];decoded[@"geometry"]=geometry;return decoded;
}
#endif
