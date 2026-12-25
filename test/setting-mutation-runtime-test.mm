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
static void timeoutParseCases(){
    // The extracted parser is current production code. Verify omission and
    // both inclusive limits without invoking the native device provider.
    NSMutableDictionary *request=[input() mutableCopy];TLinkSettingMutation::Request parsed;
    assert(TLinkMutationParse(request,parsed)&&parsed.timeoutMs==500);
    for(NSNumber *valid in @[@50,@1000,@50.0,[NSDecimalNumber decimalNumberWithString:@"1000.000"]]){
        request[@"timeoutMs"]=valid;parsed=TLinkSettingMutation::Request{};
        assert(TLinkMutationParse(request,parsed)&&parsed.timeoutMs==[valid unsignedLongLongValue]);
    }
    for(id invalid in @[@49,@1001,@50.5,@YES,@(NAN),@(INFINITY),@"50",
        [NSDecimalNumber decimalNumberWithString:@"50.000000000000000000001"]]){
        request[@"timeoutMs"]=invalid;parsed=TLinkSettingMutation::Request{};parsed.timeoutMs=777;
        assert(!TLinkMutationParse(request,parsed)&&parsed.timeoutMs==777);
    }
    assert(!probes&&!reads&&!writes);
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
