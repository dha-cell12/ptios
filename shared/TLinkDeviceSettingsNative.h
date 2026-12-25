#ifndef TLINK_DEVICE_SETTINGS_NATIVE_H
#define TLINK_DEVICE_SETTINGS_NATIVE_H
#include "TLinkDeviceSettings.h"
#include "TLinkSystemStatusNative.h"
#import <CoreGraphics/CGBase.h>
@protocol TLinkSettingsScreen <NSObject>
+ (id)mainScreen;
- (CGFloat)brightness;
@end
static inline TLinkDeviceSettings::Raw TLinkSettingsRead(void *){
    TLinkDeviceSettings::Raw raw;
    if(TLinkNativeStopped())return raw;
    @try{
        NSProcessInfo *process=[NSProcessInfo processInfo];
        if([process respondsToSelector:@selector(isLowPowerModeEnabled)]){
            raw.powerSupport=TLinkDeviceSettings::State::Unavailable;
            raw.powerBefore=[(id<TLinkStatusPower>)process isLowPowerModeEnabled]!=NO;
            if(!TLinkNativeStopped()){
                raw.powerAfter=[(id<TLinkStatusPower>)process isLowPowerModeEnabled]!=NO;
                raw.powerSupport=TLinkDeviceSettings::State::Available;
            }
        }
    }@catch(NSException *exception){(void)exception;}
    Class factory=NSClassFromString(@"UIScreen");
    if([factory respondsToSelector:@selector(mainScreen)]&&[factory instancesRespondToSelector:@selector(brightness)]){
        __block TLinkDeviceSettings::Raw observed=raw;
        const auto sample=^{@try{
            observed.brightnessSupport=TLinkDeviceSettings::State::Unavailable;
            id<TLinkSettingsScreen> screen=[(Class<TLinkSettingsScreen>)factory mainScreen];
            if(!screen||![screen respondsToSelector:@selector(brightness)])return;
            observed.brightnessBefore=[screen brightness];
            if(!TLinkNativeStopped()){
                observed.brightnessAfter=[screen brightness];
                observed.brightnessSupport=TLinkDeviceSettings::State::Available;
            }
        }@catch(NSException *exception){(void)exception;}};
        if(!TLinkNativeStopped()){if([NSThread isMainThread])sample();else TLinkNativeDispatchSync(dispatch_get_main_queue(),sample);}
        raw=observed;
    }
    return raw;
}
static inline NSDictionary *TLinkSettingsField(TLinkDeviceSettings::State state,id value,NSString *source,NSString *unit,BOOL supported){
    return @{@"status":[NSString stringWithUTF8String:TLinkDeviceSettings::name(state)],
        @"value":state==TLinkDeviceSettings::State::Available?(value?:[NSNull null]):[NSNull null],
        @"readSupported":@(supported),@"writeSupported":@NO,@"verified":@NO,@"deviceQualified":@NO,
        @"source":source,@"unit":unit,@"reliability":state==TLinkDeviceSettings::State::Available?@"reported":@"unverified",
        @"samplesAgree":state==TLinkDeviceSettings::State::Available?(id)@YES:
            state==TLinkDeviceSettings::State::Inconsistent?(id)@NO:[NSNull null]};
}
static inline NSDictionary *TLinkSettingsResult(const TLinkDeviceSettings::Raw &raw,TLinkSystemStatus::Runtime runtime,uint64_t start,uint64_t finish){
    const auto brightness=TLinkDeviceSettings::brightness(raw.brightnessSupport,raw.brightnessBefore,raw.brightnessAfter);
    const auto power=TLinkDeviceSettings::power(raw.powerSupport,raw.powerBefore,raw.powerAfter);
    return @{@"schema":@"device_settings_v1",@"version":@1,@"status":@"partial",@"readOnly":@YES,@"atomic":@NO,@"cache":@"none",
        @"runtime":[NSString stringWithUTF8String:TLinkSystemStatus::runtime(runtime)],@"startedMonoMs":@(start),@"completedMonoMs":@(finish),
        @"brightnessSampleTolerance":@(TLinkDeviceSettings::BrightnessTolerance),
        @"brightness":TLinkSettingsField(brightness,@(TLinkDeviceSettings::level(raw.brightnessAfter)?raw.brightnessAfter:0),
            @"UIScreen.mainScreen.brightness",@"normalized_0_1",raw.brightnessSupport!=TLinkDeviceSettings::State::Unsupported),
        @"lowPowerMode":TLinkSettingsField(power,@(raw.powerAfter),@"NSProcessInfo.isLowPowerModeEnabled",@"boolean",raw.powerSupport!=TLinkDeviceSettings::State::Unsupported),
        @"absoluteVolume":TLinkSettingsField(TLinkDeviceSettings::State::Unsupported,nil,@"no_verified_absolute_volume_provider",@"normalized_0_1",NO),
        @"volumeKind":@"unsupported_no_audio_route_or_category_observed",
        @"rotationLock":TLinkSettingsField(TLinkDeviceSettings::State::Unsupported,nil,@"no_rotation_lock_provider",@"boolean",NO),
        @"autoBrightness":TLinkSettingsField(TLinkDeviceSettings::State::Unsupported,nil,@"not_observed",@"boolean",NO),
        @"timezone":TLinkSettingsField(TLinkDeviceSettings::State::Unsupported,nil,@"not_requested_no_use_case",@"iana_identifier",NO),
        @"warnings":@[@"non_atomic_observation",@"external_changes_not_prevented",@"stable_samples_do_not_prove_unchanged_between_reads",@"device_qualification_pending"]};
}
using TLinkSettingsReader=TLinkDeviceSettings::Raw(*)(void *);
static inline NSString *TLinkSettingsBody(TLinkSystemStatus::Runtime runtime,NSString **error,
    const std::function<bool()> &actorStop={},TLinkSettingsReader reader=TLinkSettingsRead,void *context=nullptr){
    const auto fail=[&](NSString *code)->NSString *{if(error)*error=code;return nil;};
    @try{try{
        auto parent=TLinkCurrentNativeBudget();
        auto budget=parent?std::make_shared<TLinkNativeBudget>(TLinkNativeDeadline(0.5),parent):std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(0.5),16384);
        TLinkNativeBudgetScope scope(budget);
        const auto stopped=[&]()->NSString *{
            if(actorStop&&actorStop())return @"settings_cancelled";
            switch(budget->reason()){
                case TLinkNativeStop::Deadline:return @"settings_timeout";
                case TLinkNativeStop::OutputLimit:return @"settings_response_too_large";
                case TLinkNativeStop::Cancelled:return @"settings_cancelled";default:return nil;
            }
        };
        if(NSString *code=stopped())return fail(code);
        TLinkDeviceSettings::Admission admission;if(!admission)return fail(@"settings_busy");
        const uint64_t start=TLinkStatusNowMs();const auto raw=reader(context);
        if(NSString *code=stopped())return fail(code);
        const uint64_t finish=TLinkStatusNowMs();if(finish<start)return fail(@"settings_clock_invalid");
        NSDictionary *result=TLinkSettingsResult(raw,runtime,start,finish);BOOL tooLarge=NO,wasStopped=NO;
        NSData *json=TLinkAXBoundedJSONDataWithStop(result,&tooLarge,&wasStopped);
        if(NSString *code=stopped())return fail(code);
        if(!json||json.length>8192)return fail(@"settings_response_too_large");
        NSString *body=[json base64EncodedStringWithOptions:0];
        if(!budget->outputAllowed(body.length+5))return fail(@"settings_response_too_large");
        if(NSString *code=stopped())return fail(code);return body;
    }catch(...){return fail(@"settings_failed");}}@catch(NSException *exception){(void)exception;return fail(@"settings_failed");}
}
static inline NSDictionary *TLinkSettingsDecode(NSDictionary *result){
    if(![result[@"ok"] boolValue]){
        NSDictionary *decoded=TLinkSystemStatusDecode(result);
        if([decoded[@"error"] isEqual:@"status_failed"]){NSMutableDictionary *failure=[decoded mutableCopy];failure[@"error"]=@"settings_failed";return failure;}
        return decoded;
    }
    NSString *raw=result[@"raw"];
    if(![raw isKindOfClass:[NSString class]]||raw.length>11000)return @{@"ok":@NO,@"error":@"settings_invalid_response"};
    NSArray *parts=[[raw stringByTrimmingCharactersInSet:[NSCharacterSet newlineCharacterSet]] componentsSeparatedByString:@";;"];
    NSData *json=parts.count==2&&[parts[0] isEqual:@"0"]?[[NSData alloc] initWithBase64EncodedString:parts[1] options:0]:nil;
    id value=json&&json.length<=8192?[NSJSONSerialization JSONObjectWithData:json options:0 error:nil]:nil;
    id version=[value isKindOfClass:[NSDictionary class]]?value[@"version"]:nil;
    if(![value isKindOfClass:[NSDictionary class]]||![value[@"schema"] isEqual:@"device_settings_v1"]||
        ![version isKindOfClass:[NSNumber class]]||CFGetTypeID((__bridge CFTypeRef)version)==CFBooleanGetTypeID()||![version isEqual:@1])
        return @{@"ok":@NO,@"error":@"settings_invalid_response"};
    return @{@"ok":@YES,@"settings":value};
}
#endif
