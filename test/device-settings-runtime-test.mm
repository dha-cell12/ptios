#include "../shared/TLinkDeviceSettingsNative.h"
#include "apple-fixture-main-run-loop.h"
#include <cassert>
#include <cstdio>
#include <stdexcept>
static unsigned reads=0,writes=0,throwAt=0,screenCalls=0;
static double beforeValue=0.25,afterValue=0.25;
static bool missingScreen=false,throwScreen=false;
static TLinkNativeBudgetPtr expectedParent,expectedSamplingBudget;
@interface UIScreen:NSObject <TLinkSettingsScreen>
- (void)setBrightness:(CGFloat)value;
@end
@implementation UIScreen
+ (id)mainScreen{
    assert([NSThread isMainThread]&&TLinkCurrentNativeBudget());++screenCalls;
    if(expectedParent)assert(TLinkCurrentNativeBudget()->deadline()<=expectedParent->deadline());
    if(expectedSamplingBudget)assert(TLinkCurrentNativeBudget()==expectedSamplingBudget);
    if(throwScreen)[NSException raise:@"fixture" format:@"screen"];
    if(missingScreen)return nil;
    static UIScreen *screen;static dispatch_once_t once;dispatch_once(&once,^{screen=[UIScreen new];});return screen;
}
- (CGFloat)brightness{assert([NSThread isMainThread]&&TLinkCurrentNativeBudget());if(expectedSamplingBudget)assert(TLinkCurrentNativeBudget()==expectedSamplingBudget);++reads;if(throwAt==reads)[NSException raise:@"fixture" format:@"brightness"];return reads%2?beforeValue:afterValue;}
- (void)setBrightness:(CGFloat)value{(void)value;++writes;}
@end
static NSString *rootReply;
static void notifyClient(UInt8 *value,void *stream){
    (void)stream;rootReply=[NSString stringWithUTF8String:(const char *)value];
    auto budget=TLinkCurrentNativeBudget();if(budget&&budget->capturesResponse())assert(budget->appendCString(value)>=0);
}
static void rootSettings(const unsigned char *eventData,size_t eventDataLength,void *writeStreamRef){
#include "RootSettingsUnderTest.inc"
    rootReply=@"legacy-route";
}
static TLinkDeviceSettings::Raw injected(void *context){return *static_cast<TLinkDeviceSettings::Raw *>(context);}
static TLinkDeviceSettings::Raw cppFault(void *){throw std::runtime_error("provider");}
static TLinkDeviceSettings::Raw objcFault(void *){[NSException raise:@"fixture" format:@"provider"];return {};}
struct CancelReader {TLinkDeviceSettings::Raw raw;std::shared_ptr<TLinkNativeCancellation> cancellation;};
static TLinkDeviceSettings::Raw cancelReader(void *context){auto value=static_cast<CancelReader *>(context);value->cancellation->cancel();return value->raw;}
static NSDictionary *decode(NSString *body){
    NSDictionary *reply=TLinkSettingsDecode(@{@"ok":@YES,@"raw":[@"0;;" stringByAppendingString:body]});assert([reply[@"ok"] boolValue]);return reply[@"settings"];
}
static TLinkDeviceSettings::Raw scopedSettingsRead(void *context){
    // Test the actual child selected by the production body and real provider:
    // queue handoff must transfer this exact budget, not merely some TLS value.
    auto child=TLinkCurrentNativeBudget();
    assert(expectedParent&&child&&child!=expectedParent&&child->deadline()<=expectedParent->deadline());
    assert(!expectedSamplingBudget);expectedSamplingBudget=child;
    const auto result=TLinkSettingsRead(context);
    assert(TLinkCurrentNativeBudget()==child);expectedSamplingBudget.reset();return result;
}
static NSDictionary *observe(){
    reads=0;NSString *error=nil,*body=TLinkSettingsBody(TLinkSystemStatus::Runtime::SpringBoard,&error,{},scopedSettingsRead);
    assert(body&&!error&&TLinkCurrentNativeBudget()==expectedParent&&!expectedSamplingBudget);return decode(body);
}
static void cases(){
    assert(![NSThread isMainThread]&&TLinkCurrentNativeBudget()==expectedParent);
    NSDictionary *value=observe();assert([value[@"brightness"][@"value"] doubleValue]==0.25&&reads==2&&!writes);
    // Also execute the inline branch on the original main thread. A nested
    // synchronous dispatch to that same queue would fail the driver deadline.
    const unsigned initialCalls=screenCalls;
    TLinkNativeDispatchSync(dispatch_get_main_queue(),^{@autoreleasepool{
        assert([NSThread isMainThread]&&TLinkCurrentNativeBudget()==expectedParent);
        NSDictionary *inlineValue=observe();assert([inlineValue[@"brightness"][@"value"] doubleValue]==0.25&&reads==2);
        assert(TLinkCurrentNativeBudget()==expectedParent);
    }});
    assert(screenCalls==initialCalls+1&&TLinkCurrentNativeBudget()==expectedParent);
    assert([value[@"brightness"][@"status"] isEqual:@"available"]&&![value[@"brightness"][@"verified"] boolValue]);
    assert([value[@"readOnly"] boolValue]&&![value[@"atomic"] boolValue]&&[value[@"cache"] isEqual:@"none"]);
    for(NSString *key in @[@"absoluteVolume",@"rotationLock",@"autoBrightness",@"timezone"]){
        assert([value[key][@"status"] isEqual:@"unsupported"]&&value[key][@"value"]==[NSNull null]&&![value[key][@"writeSupported"] boolValue]);
    }
    for(double n:{0.0,1.0}){beforeValue=afterValue=n;value=observe();assert([value[@"brightness"][@"value"] doubleValue]==n);}
    beforeValue=0.25;afterValue=0.75;value=observe();assert([value[@"brightness"][@"status"] isEqual:@"inconsistent"]&&value[@"brightness"][@"value"]==[NSNull null]);
    for(double n:{double(NAN),double(INFINITY),-double(INFINITY),-0.1,1.1}){beforeValue=afterValue=n;value=observe();assert([value[@"brightness"][@"status"] isEqual:@"unavailable"]);}
    beforeValue=afterValue=0.25;
    for(unsigned i=1;i<=2;++i){throwAt=i;value=observe();assert([value[@"brightness"][@"status"] isEqual:@"unavailable"]);}throwAt=0;
    missingScreen=true;value=observe();missingScreen=false;assert([value[@"brightness"][@"status"] isEqual:@"unavailable"]);
    throwScreen=true;value=observe();throwScreen=false;assert([value[@"brightness"][@"status"] isEqual:@"unavailable"]);
    TLinkDeviceSettings::Raw raw;raw.powerSupport=TLinkDeviceSettings::State::Available;raw.powerBefore=false;raw.powerAfter=true;
    NSString *error=nil;value=decode(TLinkSettingsBody(TLinkSystemStatus::Runtime::Unknown,&error,{},injected,&raw));
    assert([value[@"lowPowerMode"][@"status"] isEqual:@"inconsistent"]&&value[@"lowPowerMode"][@"value"]==[NSNull null]);
    assert([value[@"runtime"] isEqual:@"unknown"]);
    for(unsigned stopAt=1;stopAt<=4;++stopAt){unsigned calls=0;
        assert(!TLinkSettingsBody(TLinkSystemStatus::Runtime::Unknown,&error,[&]{return ++calls==stopAt;},injected,&raw));
        assert([error isEqual:@"settings_cancelled"]&&!TLinkDeviceSettings::pending());
    }
    assert(!TLinkSettingsBody(TLinkSystemStatus::Runtime::Unknown,&error,{},cppFault)&&[error isEqual:@"settings_failed"]);
    assert(!TLinkSettingsBody(TLinkSystemStatus::Runtime::Unknown,&error,{},objcFault)&&[error isEqual:@"settings_failed"]);
    {TLinkDeviceSettings::Admission a,b,c,d;assert(a&&b&&c&&d);assert(!TLinkSettingsBody(TLinkSystemStatus::Runtime::Unknown,&error)&&[error isEqual:@"settings_busy"]);}
    for(unsigned fault=0;fault<4;++fault){auto cancellation=std::make_shared<TLinkNativeCancellation>();
        auto parent=std::make_shared<TLinkNativeBudget>(cancellation,fault==1?1:TLinkNativeDeadline(5),fault==2?32:16384,false,true);
        TLinkNativeBudgetScope scope(parent);if(fault==0)cancellation->cancel();CancelReader cancelled{raw,cancellation};
        assert(!TLinkSettingsBody(TLinkSystemStatus::Runtime::Unknown,&error,{},fault==3?cancelReader:injected,fault==3?(void *)&cancelled:(void *)&raw));
        assert([error isEqual:fault==1?@"settings_timeout":fault==2?@"settings_response_too_large":@"settings_cancelled"]);
        assert(TLinkCurrentNativeBudget()==parent&&parent->response().empty());
    }
    // Real getter, not an injected reader: stopped parents must avoid UIKit.
    const unsigned beforeStopCalls=screenCalls,beforeStopReads=reads;
    {auto cancellation=std::make_shared<TLinkNativeCancellation>();cancellation->cancel();
        auto parent=std::make_shared<TLinkNativeBudget>(cancellation,TLinkNativeDeadline(5),16384);TLinkNativeBudgetScope scope(parent);
        assert(!TLinkSettingsBody(TLinkSystemStatus::Runtime::Unknown,&error)&&[error isEqual:@"settings_cancelled"]);assert(TLinkCurrentNativeBudget()==parent);}
    {auto parent=std::make_shared<TLinkNativeBudget>(nullptr,1,16384);TLinkNativeBudgetScope scope(parent);
        assert(!TLinkSettingsBody(TLinkSystemStatus::Runtime::Unknown,&error)&&[error isEqual:@"settings_timeout"]);assert(TLinkCurrentNativeBudget()==parent);}
    assert(screenCalls==beforeStopCalls&&reads==beforeStopReads&&TLinkCurrentNativeBudget()==expectedParent);
    rootSettings(reinterpret_cast<const unsigned char *>("settings_read_v1"),16,nullptr);
    value=TLinkSettingsDecode(@{@"ok":@YES,@"raw":rootReply})[@"settings"];assert([value[@"runtime"] isEqual:@"springboard_bridge"]);
    {auto parent=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(5),16384,false,true);TLinkNativeBudgetScope scope(parent);
        rootSettings(reinterpret_cast<const unsigned char *>("settings_read_v1"),16,nullptr);
        assert(!parent->response().empty()&&TLinkCurrentNativeBudget()==parent);}
    for(NSString *other in @[@"settings_read_v1x",@"settings_read_v1;;",@"status_v1",@"1",@"30"]){NSData *bytes=[other dataUsingEncoding:NSUTF8StringEncoding];
        rootSettings(static_cast<const unsigned char *>(bytes.bytes),bytes.length,nullptr);assert([rootReply isEqual:@"legacy-route"]);}
    assert([TLinkSettingsDecode(@{@"ok":@NO,@"raw":@"-1;;frame_cancelled",@"error":@";frame_cancelled"})[@"error"] isEqual:@"frame_cancelled"]);
    for(NSString *wire in @[@"0;;bad",@"0;;e30=",@"0;;eA==;;extra"])
        assert(![TLinkSettingsDecode(@{@"ok":@YES,@"raw":wire})[@"ok"] boolValue]);
    NSData *badVersion=[NSJSONSerialization dataWithJSONObject:@{@"schema":@"device_settings_v1",@"version":@YES} options:0 error:nil];
    assert(![TLinkSettingsDecode(@{@"ok":@YES,@"raw":[@"0;;" stringByAppendingString:[badVersion base64EncodedStringWithOptions:0]]})[@"ok"] boolValue]);
    assert(!writes&&!TLinkDeviceSettings::pending());
}
int main(){@autoreleasepool{
    TLinkAppleFixtureMainLoop::runWorker([]{
        expectedParent=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(15),16384);
        {TLinkNativeBudgetScope scope(expectedParent);cases();assert(TLinkCurrentNativeBudget()==expectedParent);}
        expectedParent.reset();assert(!TLinkCurrentNativeBudget()&&!expectedSamplingBudget);
    });
    assert(!writes&&!TLinkDeviceSettings::pending());
    puts("S2a Foundation passed: current two-sample brightness getter/main-queue parent scope, invalid/provider/external-change states, no setter calls, actual bounded serializer, exact Root task25 branch, native stop/deadline/output/admission/exception unwind and legacy failure decoding. Device/OS behavior pending.");
}}
