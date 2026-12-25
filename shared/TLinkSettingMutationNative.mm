#include "TLinkSettingMutationNative.h"
#include "TLinkSettingMutation.h"
#include "TLinkNativeDispatch.h"
#import <CoreFoundation/CoreFoundation.h>
#import <CoreGraphics/CGBase.h>
@protocol TLinkMutationScreen <NSObject>
+ (id)mainScreen;
- (CGFloat)brightness;
- (void)setBrightness:(CGFloat)value;
@end
// No device/runtime/SHA qualification evidence exists. This is deliberately
// not controlled by a request, preference, environment variable or build flag.
static bool TLinkBrightnessMutationQualified(){return false;}
static bool TLinkMutationNumber(id value,double &out){
    if(![value isKindOfClass:[NSNumber class]])return false;
    if([value isKindOfClass:[NSDecimalNumber class]]){
        const NSDecimal decimal=[(NSDecimalNumber *)value decimalValue];
        if(NSDecimalIsNotANumber(&decimal))return false;
    }else if(CFGetTypeID((__bridge CFTypeRef)value)==CFBooleanGetTypeID()){
        return false;
    }
    out=[value doubleValue];return std::isfinite(out);
}
// NSDecimalNumber preserves more digits than double. Compare its decimal
// representation against an exact decimal bound instead of relying on a
// mixed NSNumber comparison after conversion to binary floating point.
static bool TLinkMutationDecimalOrder(NSDecimalNumber *value,uint64_t mantissa,short exponent,NSComparisonResult &order){
    const NSDecimal actual=[value decimalValue];
    const NSDecimal bound=[[NSDecimalNumber decimalNumberWithMantissa:mantissa exponent:exponent isNegative:NO] decimalValue];
    if(NSDecimalIsNotANumber(&actual)||NSDecimalIsNotANumber(&bound))return false;
    order=NSDecimalCompare(&actual,&bound);
    return true;
}
static bool TLinkMutationLevel(id value,double &out){
    if(!TLinkMutationNumber(value,out))return false;
    if(![value isKindOfClass:[NSDecimalNumber class]])return [value compare:@0]!=NSOrderedAscending&&[value compare:@1]!=NSOrderedDescending;
    NSComparisonResult lo=NSOrderedAscending,hi=NSOrderedDescending;
    return TLinkMutationDecimalOrder(value,0,0,lo)&&TLinkMutationDecimalOrder(value,1,0,hi)&&lo!=NSOrderedAscending&&hi!=NSOrderedDescending;
}
static bool TLinkMutationTolerance(id value,double &out){
    if(!TLinkMutationNumber(value,out))return false;
    if(![value isKindOfClass:[NSDecimalNumber class]])return true; // Existing Request::valid checks binary NSNumber bounds.
    NSComparisonResult lo=NSOrderedAscending,hi=NSOrderedDescending;
    if(!TLinkMutationDecimalOrder(value,1,-6,lo)||!TLinkMutationDecimalOrder(value,2,-2,hi)||lo==NSOrderedAscending||hi==NSOrderedDescending){
        return false;
    }
    // Preserve exact accepted endpoints when storing the normalized double.
    if(lo==NSOrderedSame)out=TLinkSettingMutation::GuardTolerance;
    if(hi==NSOrderedSame)out=0.02;
    return true;
}
static bool TLinkMutationTimeout(id value,uint64_t &out){
    double n=0;
    if(!TLinkMutationNumber(value,n)||n<50||n>1000||std::floor(n)!=n){
        return false;
    }
    const uint64_t integer=uint64_t(n);
    if([value isKindOfClass:[NSDecimalNumber class]]){
        NSComparisonResult order=NSOrderedDescending;
        if(!TLinkMutationDecimalOrder(value,integer,0,order)||order!=NSOrderedSame){
            return false;
        }
    }else if([value compare:@(integer)]!=NSOrderedSame){
        return false;
    }
    out=integer;
    return true;
}
static bool TLinkMutationParse(id input,TLinkSettingMutation::Request &request){
    // Parse into fresh defaults. A failed parse must not publish a partial request.
    TLinkSettingMutation::Request candidate;
    if(![input isKindOfClass:[NSDictionary class]]||[input count]<4||[input count]>6)return false;
    NSSet *keys=[NSSet setWithArray:@[@"setting",@"action",@"value",@"expectedValue",@"tolerance",@"timeoutMs"]];
    for(id key in input)if(![key isKindOfClass:[NSString class]]||[key length]>32||![keys containsObject:key])return false;
    for(NSString *key in @[@"action",@"setting"])if(![input[key] isKindOfClass:[NSString class]]||[input[key] length]>24)return false;
    if([input[@"action"] isEqual:@"set"])candidate.action=TLinkSettingMutation::Action::Set;
    else if([input[@"action"] isEqual:@"restore"])candidate.action=TLinkSettingMutation::Action::Restore;else return false;
    if([input[@"setting"] isEqual:@"brightness"])candidate.setting=TLinkSettingMutation::Setting::Brightness;
    else if([input[@"setting"] isEqual:@"absoluteVolume"])candidate.setting=TLinkSettingMutation::Setting::AbsoluteVolume;
    else if([input[@"setting"] isEqual:@"rotationLock"])candidate.setting=TLinkSettingMutation::Setting::RotationLock;
    else if([input[@"setting"] isEqual:@"lowPowerMode"])candidate.setting=TLinkSettingMutation::Setting::LowPower;
    else if([input[@"setting"] isEqual:@"timezone"])candidate.setting=TLinkSettingMutation::Setting::Timezone;else return false;
    if(candidate.setting==TLinkSettingMutation::Setting::RotationLock||candidate.setting==TLinkSettingMutation::Setting::LowPower){
        for(NSString *key in @[@"value",@"expectedValue"]){id n=input[key];if(![n isKindOfClass:[NSNumber class]]||CFGetTypeID((__bridge CFTypeRef)n)!=CFBooleanGetTypeID())return false;}
        candidate.value=[input[@"value"] boolValue]?1:0;candidate.expected=[input[@"expectedValue"] boolValue]?1:0;
    }else if(candidate.setting==TLinkSettingMutation::Setting::Timezone){
        // No timezone contents are accepted or collected by the native candidate.
        return false;
    }else if(!TLinkMutationLevel(input[@"value"],candidate.value)||!TLinkMutationLevel(input[@"expectedValue"],candidate.expected))return false;
    if(input[@"tolerance"]&&!TLinkMutationTolerance(input[@"tolerance"],candidate.tolerance))return false;
    if(input[@"timeoutMs"]&&!TLinkMutationTimeout(input[@"timeoutMs"],candidate.timeoutMs))return false;
    if(!candidate.valid())return false;
    request=candidate;
    return true;
}
struct TLinkMutationProviderFault {};
struct TLinkBrightnessMutationBackend {
    __strong id<TLinkMutationScreen> screen=nil;
    bool qualified(){return TLinkBrightnessMutationQualified();}
    bool available(){@try{
        Class factory=NSClassFromString(@"UIScreen");
        if(![factory respondsToSelector:@selector(mainScreen)]||![factory instancesRespondToSelector:@selector(brightness)]||
            ![factory instancesRespondToSelector:@selector(setBrightness:)])return false;
        screen=[(Class<TLinkMutationScreen>)factory mainScreen];
        return screen&&[screen respondsToSelector:@selector(brightness)]&&[screen respondsToSelector:@selector(setBrightness:)];
    }@catch(NSException *exception){(void)exception;throw TLinkMutationProviderFault{};}}
    double read(){@try{return [screen brightness];}@catch(NSException *exception){(void)exception;throw TLinkMutationProviderFault{};}}
    void write(double value){@try{[screen setBrightness:(CGFloat)value];}@catch(NSException *exception){(void)exception;throw TLinkMutationProviderFault{};}}
};
static NSDictionary *TLinkMutationReceipt(const TLinkSettingMutation::Result &result){
    return @{@"schema":@"device_setting_mutation_candidate_v1",@"version":@1,@"ok":@(result.status==TLinkSettingMutation::Status::Matched),
        @"status":[NSString stringWithUTF8String:TLinkSettingMutation::name(result.status)],@"attempted":@(result.attempted),@"accepted":@(result.accepted),
        @"mayHaveChanged":@(result.attempted),@"readbackMatched":@(result.readbackMatched),@"verified":@NO,@"deviceQualified":@NO,
        @"before":result.beforeKnown?(id)@(result.before):[NSNull null],@"observedAfter":result.afterKnown?(id)@(result.after):[NSNull null],
        @"source":result.beforeKnown||result.attempted?@"UIScreen.mainScreen.brightness":@"not_observed",@"atomic":@NO,@"automaticRestore":@NO,@"deliveryGuaranteed":@NO,
        @"observedMonoMs":@(TLinkNativeNowNs()/1000000),
        @"warnings":@[@"native_candidate_not_exposed",@"device_qualification_pending",@"readback_is_not_independent_device_verification",@"external_changes_not_prevented"]};
}
NSDictionary *TLinkSettingMutationCapabilities(void){
    return @{@"schema":@"device_setting_mutation_capabilities_v1",@"nativeCandidate":@YES,@"productionWriteSupported":@NO,@"deviceQualified":@NO,
        @"brightnessBackendImplemented":@YES,@"absoluteVolumeBackendImplemented":@NO,@"rotationLockBackendImplemented":@NO,
        @"lowPowerWriteSupported":@NO,@"timezoneWriteSupported":@NO,@"jsAPIExposed":@NO,@"rawTaskExposed":@NO,
        @"maxConcurrentAttempts":@1,@"maxTimeoutMs":@1000,@"maxResponseBytes":@4096,@"qualification":@"not_recorded"};
}
NSDictionary *TLinkRunSettingMutation(NSDictionary *input,const std::function<bool()> &actorStopped){
    TLinkSettingMutation::Result result;
    @try{try{@autoreleasepool{
        TLinkSettingMutation::Request request;if(!TLinkMutationParse(input,request))return TLinkMutationReceipt(result);
        const auto parent=TLinkCurrentNativeBudget();
        if(!parent||!actorStopped){result.status=TLinkSettingMutation::Status::ContextMissing;return TLinkMutationReceipt(result);}
        auto budget=std::make_shared<TLinkNativeBudget>(TLinkNativeDeadline(double(request.timeoutMs)/1000),parent);TLinkNativeBudgetScope scope(budget);
        const auto stop=[&]{@try{if(actorStopped())return TLinkSettingMutation::Stop::Cancelled;}
            @catch(NSException *exception){(void)exception;throw TLinkMutationProviderFault{};}
            switch(budget->reason()){
                case TLinkNativeStop::Cancelled:return TLinkSettingMutation::Stop::Cancelled;
                case TLinkNativeStop::Deadline:return TLinkSettingMutation::Stop::Deadline;
                case TLinkNativeStop::OutputLimit:return TLinkSettingMutation::Stop::OutputLimit;default:return TLinkSettingMutation::Stop::None;
            }};
        if(!budget->outputAllowed(4096)){result.status=TLinkSettingMutation::Status::OutputLimit;return TLinkMutationReceipt(result);}
        const auto initialStop=stop();if(initialStop!=TLinkSettingMutation::Stop::None){result.status=TLinkSettingMutation::stopped(initialStop,false);return TLinkMutationReceipt(result);}
        // An unqualified production request never even joins the main queue.
        if(!TLinkBrightnessMutationQualified()||request.setting!=TLinkSettingMutation::Setting::Brightness){
            TLinkBrightnessMutationBackend backend;result=TLinkSettingMutation::run(request,backend,stop);return TLinkMutationReceipt(result);
        }
        // Bound queue residence as well as setter execution. The lease is
        // borrowed only across synchronous main dispatch, never copied.
        TLinkSettingMutation::Admission admission;
        if(!admission){result.status=TLinkSettingMutation::Status::Busy;return TLinkMutationReceipt(result);}
        const auto *held=&admission;
        __block TLinkSettingMutation::Result observed;observed.status=TLinkSettingMutation::Status::Cancelled;
        const auto operation=^{TLinkBrightnessMutationBackend backend;observed=TLinkSettingMutation::runAdmitted(request,backend,stop,*held);};
        if([NSThread isMainThread])operation();else TLinkNativeDispatchSync(dispatch_get_main_queue(),operation);
        result=observed;const auto finalStop=stop();if(finalStop!=TLinkSettingMutation::Stop::None)result.status=TLinkSettingMutation::stopped(finalStop,result.attempted);
        return TLinkMutationReceipt(result);
    }}catch(...){result.status=result.attempted?TLinkSettingMutation::Status::WriteUncertain:TLinkSettingMutation::Status::ProviderFailed;return TLinkMutationReceipt(result);}}
    @catch(NSException *exception){(void)exception;result.status=result.attempted?TLinkSettingMutation::Status::WriteUncertain:TLinkSettingMutation::Status::ProviderFailed;return TLinkMutationReceipt(result);}
}
