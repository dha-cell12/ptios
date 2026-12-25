#include "../shared/TLinkSettingMutationNative.h"
#include "../shared/TLinkSettingMutation.h"
#include "../shared/TLinkNativeDispatch.h"
#include "apple-fixture-main-run-loop.h"
#import <CoreFoundation/CoreFoundation.h>
#import <CoreGraphics/CGBase.h>
#include <cassert>
#include <cstdio>
#include <thread>
static bool fixtureQualified=false;
static unsigned probes=0,reads=0,writes=0,mode=0;
static double currentValue=0.25;
static std::shared_ptr<TLinkNativeCancellation> cancelOnWrite;
static TLinkNativeBudgetPtr expectedParent;
static bool fixtureMutationQualified(){return fixtureQualified;}
// Same native implementation, renamed to coexist with the production TU.
// Only the qualification gate is injected; getter/setter/dispatch/parser/core
// and receipt paths remain the current source.
#include "SettingMutationUnderTest.inc"
static NSDictionary *input(NSString *action=@"set",double value=0.5,double expected=0.25){
    return @{@"setting":@"brightness",@"action":action,@"value":@(value),@"expectedValue":@(expected)};
}
static NSDictionary *invoke(NSDictionary *request){return FixtureRunSettingMutation(request,[]{return false;});}
static bool sameRequest(const TLinkSettingMutation::Request &a,const TLinkSettingMutation::Request &b){
    return a.setting==b.setting&&a.action==b.action&&a.value==b.value&&a.expected==b.expected&&a.tolerance==b.tolerance&&a.timeoutMs==b.timeoutMs;
}
static void printRequestState(const char *label,const TLinkSettingMutation::Request &r){
    std::fprintf(stderr," %s={setting=%d,action=%d,value=%.17g,expected=%.17g,tolerance=%.17g,timeout=%llu}",label,
        static_cast<int>(r.setting),static_cast<int>(r.action),r.value,r.expected,r.tolerance,static_cast<unsigned long long>(r.timeoutMs));
}
static bool checkParserCase(const char *label,NSString *field,id value,bool shouldAccept,const TLinkSettingMutation::Request &success){
    NSMutableDictionary *request=[input() mutableCopy];if(value)request[field]=value;
    TLinkSettingMutation::Request before;before.setting=TLinkSettingMutation::Setting::AbsoluteVolume;
    before.action=TLinkSettingMutation::Action::Restore;before.value=.75;before.expected=.5;before.tolerance=.015;before.timeoutMs=777;
    auto parsed=before;bool accepted=false,threw=false;
    @try{try{accepted=TLinkMutationParse(request,parsed);}catch(...){threw=true;}}
    @catch(NSException *exception){(void)exception;threw=true;}
    const auto &expected=shouldAccept?success:before;
    const bool ok=!threw&&accepted==shouldAccept&&sameRequest(parsed,expected);
    if(!ok){
        NSString *type=value?NSStringFromClass([value class]):@"<omitted>";
        NSString *description=value?[value description]:@"<omitted>";
        std::fprintf(stderr,"S2b1 parser failure case=%s field=%s class=%s value=%s accepted=%d expectedAccepted=%d threw=%d",
            label,[field UTF8String],[type UTF8String],[description UTF8String],int(accepted),int(shouldAccept),int(threw));
        if([value isKindOfClass:[NSNumber class]])std::fprintf(stderr," double=%.17g",[value doubleValue]);
        if([value isKindOfClass:[NSDecimalNumber class]]){
            const NSDecimal decimal=[(NSDecimalNumber *)value decimalValue];
            std::fprintf(stderr," decimal=%s",[NSDecimalString(&decimal,nil) UTF8String]);
        }
        printRequestState("before",before);printRequestState("after",parsed);printRequestState("expected",expected);
        std::fprintf(stderr,"\n");std::fflush(stderr);
    }
    return ok;
}
static void timeoutParseCases(){
    // Exercise the exact extracted parser without invoking the provider.
    // Collect every parser mismatch, with synthetic input and before/after
    // state, before failing the fixture instead of aborting at the first one.
    TLinkSettingMutation::Request defaults;defaults.setting=TLinkSettingMutation::Setting::Brightness;
    defaults.action=TLinkSettingMutation::Action::Set;defaults.value=.5;defaults.expected=.25;
    unsigned count=0,failures=0;
    const auto check=[&](const char *label,NSString *field,id value,bool accepted,const TLinkSettingMutation::Request &expected){
        ++count;if(!checkParserCase(label,field,value,accepted,expected))++failures;
    };
    check("timeout-omitted-resets-defaults",@"timeoutMs",nil,true,defaults);
    for(NSDictionary *entry in @[
        @{@"label":@"timeout-min",@"value":@50},@{@"label":@"timeout-max",@"value":@1000},
        @{@"label":@"timeout-binary-integral",@"value":@50.0},
        @{@"label":@"timeout-decimal-min",@"value":[NSDecimalNumber decimalNumberWithString:@"50.000"]},
        @{@"label":@"timeout-decimal-max",@"value":[NSDecimalNumber decimalNumberWithString:@"1000.000"]}]){
        NSNumber *valid=entry[@"value"];auto expected=defaults;expected.timeoutMs=[valid unsignedLongLongValue];
        check([entry[@"label"] UTF8String],@"timeoutMs",valid,true,expected);
    }
    for(NSDictionary *entry in @[
        @{@"label":@"timeout-below-min",@"value":@49},@{@"label":@"timeout-above-max",@"value":@1001},
        @{@"label":@"timeout-fraction",@"value":@50.5},@{@"label":@"timeout-bool",@"value":@YES},
        @{@"label":@"timeout-nan",@"value":@(NAN)},@{@"label":@"timeout-infinity",@"value":@(INFINITY)},
        @{@"label":@"timeout-string",@"value":@"50"},@{@"label":@"timeout-decimal-nan",@"value":[NSDecimalNumber notANumber]},
        @{@"label":@"timeout-decimal-fraction-rounds-to-min",@"value":[NSDecimalNumber decimalNumberWithString:@"50.000000000000000000001"]},
        @{@"label":@"timeout-decimal-below-min-rounds-up",@"value":[NSDecimalNumber decimalNumberWithString:@"49.999999999999999999999"]},
        @{@"label":@"timeout-decimal-above-max-rounds-down",@"value":[NSDecimalNumber decimalNumberWithString:@"1000.000000000000000001"]}]){
        check([entry[@"label"] UTF8String],@"timeoutMs",entry[@"value"],false,defaults);
    }
    for(NSDictionary *entry in @[
        @{@"label":@"level-min-decimal",@"field":@"value",@"value":[NSDecimalNumber decimalNumberWithString:@"0.000"]},
        @{@"label":@"level-max-decimal",@"field":@"value",@"value":[NSDecimalNumber decimalNumberWithString:@"1.000"]},
        @{@"label":@"expected-decimal",@"field":@"expectedValue",@"value":[NSDecimalNumber decimalNumberWithString:@"0.75"]},
        @{@"label":@"tolerance-min-decimal",@"field":@"tolerance",@"value":[NSDecimalNumber decimalNumberWithString:@"0.000001"]},
        @{@"label":@"tolerance-max-decimal",@"field":@"tolerance",@"value":[NSDecimalNumber decimalNumberWithString:@"0.02"]}]){
        NSString *field=entry[@"field"];auto expected=defaults;const double number=[entry[@"value"] doubleValue];
        if([field isEqual:@"value"])expected.value=number;
        else if([field isEqual:@"expectedValue"])expected.expected=number;
        else expected.tolerance=[entry[@"label"] isEqual:@"tolerance-min-decimal"]?TLinkSettingMutation::GuardTolerance:0.02;
        check([entry[@"label"] UTF8String],field,entry[@"value"],true,expected);
    }
    for(NSDictionary *entry in @[
        @{@"label":@"level-decimal-above-one",@"field":@"value",@"value":[NSDecimalNumber decimalNumberWithString:@"1.00000000000000000001"]},
        @{@"label":@"level-decimal-below-zero",@"field":@"value",@"value":[NSDecimalNumber decimalNumberWithString:@"-0.00000000000000000001"]},
        @{@"label":@"expected-decimal-above-one",@"field":@"expectedValue",@"value":[NSDecimalNumber decimalNumberWithString:@"1.00000000000000000001"]},
        @{@"label":@"tolerance-decimal-below-min",@"field":@"tolerance",@"value":[NSDecimalNumber decimalNumberWithString:@"0.000000999999999999999999999"]},
        @{@"label":@"tolerance-decimal-above-max",@"field":@"tolerance",@"value":[NSDecimalNumber decimalNumberWithString:@"0.020000000000000000001"]},
        @{@"label":@"tolerance-binary-late-reject",@"field":@"tolerance",@"value":@0}]){
        check([entry[@"label"] UTF8String],entry[@"field"],entry[@"value"],false,defaults);
    }
    std::fprintf(stderr,"S2b1 parser cases=%u failures=%u\n",count,failures);
    assert(failures==0&&!probes&&!reads&&!writes);
}
@interface UIScreen:NSObject <FixtureMutationScreen>
+ (id)mainScreen;
- (CGFloat)brightness;
- (void)setBrightness:(CGFloat)value;
@end
@implementation UIScreen
+ (id)mainScreen{
    assert([NSThread isMainThread]&&TLinkCurrentNativeBudget());++probes;
    assert(TLinkCurrentNativeBudget()->deadline()<=expectedParent->deadline());
    if(mode==1)[NSException raise:@"fixture" format:@"provider"];
    static UIScreen *screen;static dispatch_once_t once;dispatch_once(&once,^{screen=[UIScreen new];});return screen;
}
- (CGFloat)brightness{
    assert([NSThread isMainThread]);++reads;
    if(mode==2&&reads==1)[NSException raise:@"fixture" format:@"getter"];
    if(mode==5&&reads==3)[NSException raise:@"fixture" format:@"readback"];
    if(mode==6&&reads==2)return currentValue+0.1;
    if(mode==7&&reads==4)return currentValue+0.1;
    if(mode==9&&reads==1){const auto parent=TLinkCurrentNativeBudget();NSDictionary *nested=invoke(input());
        assert([nested[@"status"] isEqual:@"busy"]&&TLinkSettingMutation::pending()==1&&TLinkCurrentNativeBudget()==parent);}
    return currentValue;
}
- (void)setBrightness:(CGFloat)value{
    assert([NSThread isMainThread]);++writes;
    if(mode==3)[NSException raise:@"fixture" format:@"before setter effect"];
    if(mode!=8)currentValue=value;
    if(mode==4)[NSException raise:@"fixture" format:@"after setter effect"];
    if(cancelOnWrite)cancelOnWrite->cancel();
    if(mode==10)assert(!TLinkCurrentNativeBudget()->outputAllowed(20000));
}
@end
static void reset(unsigned next=0){mode=next;currentValue=0.25;probes=reads=writes=0;cancelOnWrite.reset();}
static void bounded(NSDictionary *reply){NSData *json=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];assert(json&&json.length<=4096);
    assert(![reply[@"verified"] boolValue]&&![reply[@"deviceQualified"] boolValue]&&![reply[@"automaticRestore"] boolValue]);}
static void cases(){
    assert(![NSThread isMainThread]&&TLinkCurrentNativeBudget()==expectedParent);
    timeoutParseCases();
    // The actual linked production implementation must always deny, even if
    // the separate fixture implementation's qualification provider is enabled.
    assert(![[TLinkSettingMutationCapabilities() objectForKey:@"productionWriteSupported"] boolValue]);
    NSDictionary *reply=TLinkRunSettingMutation(input(),[]{return false;});
    assert([reply[@"status"] isEqual:@"device_qualification_pending"]&&!probes&&!reads&&!writes);bounded(reply);
    fixtureQualified=true;
    reply=TLinkRunSettingMutation(input(),[]{return false;});assert([reply[@"status"] isEqual:@"device_qualification_pending"]&&!writes&&!probes);
    std::function<bool()> emptyActor;assert([[TLinkRunSettingMutation(input(),emptyActor) objectForKey:@"status"] isEqual:@"context_missing"]);
    for(id bad in @[@[],@{},@{@"setting":@"brightness",@"action":@"set",@"value":@YES,@"expectedValue":@0.25},
        @{@"setting":@"brightness",@"action":@"set",@"value":@1.1,@"expectedValue":@0.25},
        @{@"setting":@"brightness",@"action":@"set",@"value":[NSDecimalNumber decimalNumberWithString:@"1.00000000000000000001"],@"expectedValue":@0.25},
        @{@"setting":@"brightness",@"action":@"set",@"value":@0.5,@"expectedValue":@0.25,@"qualified":@YES},
        @{@"setting":@"brightness",@"action":@"set",@"value":@0.5,@"expectedValue":@0.25,@"timeoutMs":[NSDecimalNumber decimalNumberWithString:@"50.000000000000000000001"]},
        @{@"setting":@"brightness",@"action":@"set",@"value":@0.5,@"expectedValue":@0.25,@"timeoutMs":@50.5}])
        assert([[invoke(bad) objectForKey:@"status"] isEqual:@"invalid_request"]&&!writes&&!probes);
    reply=invoke(input());bounded(reply);assert([reply[@"ok"] boolValue]&&[reply[@"accepted"] boolValue]&&[reply[@"readbackMatched"] boolValue]&&writes==1&&currentValue==0.5);
    reply=invoke(input(@"restore",0.25,0.5));assert([reply[@"ok"] boolValue]&&currentValue==0.25&&writes==2);
    reset();reply=invoke(input());currentValue=0.9;reads=0;reply=invoke(input(@"restore",0.25,0.5));
    assert([reply[@"status"] isEqual:@"precondition_failed"]&&currentValue==0.9&&writes==1);
    for(unsigned fault=1;fault<=8;++fault){reset(fault);reply=invoke(input());bounded(reply);
        NSString *status=fault<=2?@"provider_failed":fault<=4?@"write_uncertain":fault==5?@"readback_unavailable":fault==6?@"external_change_before_attempt":fault==7?@"external_change_after_attempt":@"readback_mismatch";
        assert([reply[@"status"] isEqual:status]);assert([reply[@"attempted"] boolValue]==(fault>=3&&fault!=6));
        assert(writes==(fault>=3&&fault!=6?1u:0u)&&!TLinkSettingMutation::pending());
    }
    reset(9);reply=invoke(input());assert([reply[@"ok"] boolValue]&&writes==1&&!TLinkSettingMutation::pending());
    reset();cancelOnWrite=std::make_shared<TLinkNativeCancellation>();
    {auto parent=std::make_shared<TLinkNativeBudget>(cancelOnWrite,TLinkNativeDeadline(5),16384);TLinkNativeBudgetScope scope(parent);
        reply=invoke(input());assert([reply[@"status"] isEqual:@"cancelled_after_attempt"]&&[reply[@"accepted"] boolValue]&&writes==1&&reads==2);}
    reset(10);{auto parent=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(5),16384);TLinkNativeBudgetScope scope(parent);
        reply=invoke(input());assert([reply[@"status"] isEqual:@"output_limit_after_attempt"]&&[reply[@"mayHaveChanged"] boolValue]&&writes==1);}
    reset();reply=FixtureRunSettingMutation(input(),[]{if(writes)[NSException raise:@"fixture" format:@"actor after attempt"];return false;});
    assert([reply[@"status"] isEqual:@"write_uncertain"]&&[reply[@"accepted"] boolValue]&&[reply[@"attempted"] boolValue]&&writes==1&&!TLinkSettingMutation::pending());
    reset();{auto parent=std::make_shared<TLinkNativeBudget>(nullptr,1,16384);TLinkNativeBudgetScope scope(parent);
        reply=invoke(input());assert([reply[@"status"] isEqual:@"timeout"]&&!writes&&!probes);}
    {auto parent=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(5),32);TLinkNativeBudgetScope scope(parent);
        reply=invoke(input());assert([reply[@"status"] isEqual:@"output_limit"]&&!writes&&!probes);}
    reply=FixtureRunSettingMutation(input(),[]{return true;});assert([reply[@"status"] isEqual:@"cancelled"]&&!writes&&!probes);
    reply=invoke(@{@"setting":@"absoluteVolume",@"action":@"set",@"value":@0.5,@"expectedValue":@0.25});assert([reply[@"status"] isEqual:@"unsupported"]&&!writes);
    reply=invoke(@{@"setting":@"rotationLock",@"action":@"set",@"value":@YES,@"expectedValue":@NO});assert([reply[@"status"] isEqual:@"unsupported"]&&!writes);
    reply=invoke(@{@"setting":@"lowPowerMode",@"action":@"set",@"value":@YES,@"expectedValue":@NO});assert([reply[@"status"] isEqual:@"read_only"]&&!writes);
    // Admission is held BEFORE joining main, so a blocked queue cannot grow
    // one candidate ticket per caller. The contender must return without UI.
    reset();dispatch_semaphore_t entered=dispatch_semaphore_create(0),resume=dispatch_semaphore_create(0);
    dispatch_async(dispatch_get_main_queue(),^{assert([NSThread isMainThread]);dispatch_semaphore_signal(entered);assert(dispatch_semaphore_wait(resume,dispatch_time(DISPATCH_TIME_NOW,3*NSEC_PER_SEC))==0);});
    assert(dispatch_semaphore_wait(entered,dispatch_time(DISPATCH_TIME_NOW,2*NSEC_PER_SEC))==0);
    std::thread queued([]{@autoreleasepool{auto parent=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(5),16384);TLinkNativeBudgetScope scope(parent);
        NSDictionary *value=invoke(input());assert([value[@"ok"] boolValue]||[value[@"status"] isEqual:@"timeout"]);}});
    const uint64_t until=TLinkNativeDeadline(1);
    while(!TLinkSettingMutation::pending()&&TLinkNativeNowNs()<until)std::this_thread::yield();
    assert(TLinkSettingMutation::pending()==1);reply=invoke(input());assert([reply[@"status"] isEqual:@"busy"]&&!writes&&!probes);
    dispatch_semaphore_signal(resume);queued.join();
    assert(!TLinkSettingMutation::pending());
}
int main(){@autoreleasepool{
    // Missing caller budget is rejected by the actual production TU.
    assert([[TLinkRunSettingMutation(input(),[]{return false;}) objectForKey:@"status"] isEqual:@"context_missing"]);
    TLinkAppleFixtureMainLoop::runWorker([]{
        expectedParent=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(15),16384);
        {TLinkNativeBudgetScope scope(expectedParent);cases();assert(TLinkCurrentNativeBudget()==expectedParent);}
        expectedParent.reset();assert(!TLinkCurrentNativeBudget());
    });
    assert(!TLinkSettingMutation::pending());
    puts("S2b1 Foundation passed: exact production denial/no override, current native candidate with fixture-only qualification, main-queue parent transfer, strict input, setter/readback/provider faults, reentry, conditional restore/external-change refusal, post-attempt cancel/output receipts and no admission leaks. No real UIKit/device writes qualified.");
}}
