#include "../shared/TLinkSystemStatusNative.h"
#include <cassert>
#include <cstdio>
#include <stdexcept>
static bool monitoring=false,batteryThrows=false;
static float batteryLevel=-1;
static NSInteger batteryState=0;
static unsigned batteryReads=0,batteryWrites=0;
@interface UIDevice:NSObject <TLinkStatusDevice>
- (void)setBatteryMonitoringEnabled:(BOOL)value;
@end
@implementation UIDevice
+ (id)currentDevice{static UIDevice *value;static dispatch_once_t once;dispatch_once(&once,^{value=[UIDevice new];});return value;}
- (BOOL)isBatteryMonitoringEnabled{assert([NSThread isMainThread]);if(batteryThrows)[NSException raise:@"fixture" format:@"battery"];return monitoring;}
- (float)batteryLevel{assert([NSThread isMainThread]);++batteryReads;return batteryLevel;}
- (NSInteger)batteryState{assert([NSThread isMainThread]);++batteryReads;return batteryState;}
- (void)setBatteryMonitoringEnabled:(BOOL)value{(void)value;++batteryWrites;}
@end
static NSString *rootReply;
static void notifyClient(UInt8 *value,void *stream){
    (void)stream;rootReply=[NSString stringWithUTF8String:(const char *)value];
    auto budget=TLinkCurrentNativeBudget();if(budget&&budget->capturesResponse())assert(budget->appendCString(value)>=0);
}
static void rootStatus(const unsigned char *eventData,size_t eventDataLength,void *writeStreamRef){
#include "RootStatusUnderTest.inc"
    rootReply=@"legacy-route";
}
static TLinkSystemStatus::Raw injected(void *context){return *(TLinkSystemStatus::Raw *)context;}
static TLinkSystemStatus::Raw throwing(void *){throw std::runtime_error("reader");}
static TLinkSystemStatus::Raw objcThrowing(void *){[NSException raise:@"fixture" format:@"reader"];return {};}
struct CancelReader {TLinkSystemStatus::Raw raw;std::shared_ptr<TLinkNativeCancellation> cancellation;};
static TLinkSystemStatus::Raw cancelReader(void *context){auto fixture=(CancelReader *)context;fixture->cancellation->cancel();return fixture->raw;}
static NSDictionary *decoded(NSString *body){
    NSDictionary *reply=TLinkSystemStatusDecode(@{@"ok":@YES,@"raw":[NSString stringWithFormat:@"0;;%@\r\n",body]});
    assert([reply[@"ok"] boolValue]);return reply[@"systemStatus"];
}
int main(){@autoreleasepool{
    using namespace TLinkSystemStatus;
    const Raw live=TLinkReadSystemStatus(nullptr);
    assert(live.os&&live.machine&&live.processors&&live.memory&&live.physicalMemory&&live.uptimeKnown);
    assert(live.battery.support==State::Available&&!live.battery.monitoring&&!batteryReads&&!batteryWrites);
    NSString *error=nil,*body=TLinkSystemStatusBody(Runtime::SpringBoard,&error);
    assert(body&&!error&&body.length<11000);NSDictionary *result=decoded(body);
    assert([result[@"status"] isEqual:@"partial"]&&![result[@"atomic"] boolValue]);
    assert([result[@"battery"][@"levelPercent"][@"status"] isEqual:@"unknown"]&&!batteryReads&&!batteryWrites);
    assert([result[@"memory"][@"availableBytes"][@"status"] isEqual:@"unsupported"]);
    assert(result[@"memory"][@"availableBytes"][@"value"]==[NSNull null]);
    assert([result[@"runtime"][@"role"] isEqual:@"springboard_bridge"]);
    for(NSDictionary *service in result[@"services"]){const bool own=[service[@"name"] isEqual:@"springboard_bridge"];
        assert([service[@"status"] isEqual:own?@"running":@"unknown"]&&[service[@"verified"] boolValue]==own);
        assert([service[@"version"][@"status"] isEqual:@"unknown"]);
        if(!own)assert(service[@"observedMonoMs"]==[NSNull null]&&![service[@"peerProbeSupported"] boolValue]);
    }
    monitoring=true;batteryLevel=0;batteryState=1;body=TLinkSystemStatusBody(Runtime::TrollStore,&error);result=decoded(body);
    assert([result[@"battery"][@"levelPercent"][@"value"] doubleValue]==0&&![result[@"battery"][@"charging"][@"value"] boolValue]);
    batteryLevel=1;batteryState=3;result=decoded(TLinkSystemStatusBody(Runtime::TrollStore,&error));
    assert([result[@"battery"][@"levelPercent"][@"value"] intValue]==100&&[result[@"battery"][@"charging"][@"value"] boolValue]);
    batteryThrows=true;result=decoded(TLinkSystemStatusBody(Runtime::TrollStore,&error));batteryThrows=false;monitoring=false;
    assert([result[@"battery"][@"levelPercent"][@"status"] isEqual:@"unavailable"]&&!batteryWrites);

    Raw raw;raw.memory=true;raw.physicalMemory=UINT64_MAX;raw.storage=disk(UINT64_MAX,0,0,1);raw.uptimeKnown=true;raw.uptimeSeconds=std::nan("");
    result=decoded(TLinkSystemStatusBody(Runtime::Unknown,&error,{},injected,&raw));
    assert([result[@"memory"][@"physicalBytes"][@"value"] isEqual:@"18446744073709551615"]);
    assert([result[@"storage"][@"condition"] isEqual:@"full"]&&[result[@"storage"][@"availableBytes"] isEqual:@"0"]);
    assert([result[@"uptime"][@"status"] isEqual:@"unavailable"]&&result[@"uptime"][@"value"]==[NSNull null]);
    assert(![result[@"runtime"][@"verified"] boolValue]&&[result[@"runtime"][@"role"] isEqual:@"unknown"]);
    for(NSDictionary *service in result[@"services"])assert([service[@"status"] isEqual:@"unknown"]&&service[@"observedMonoMs"]==[NSNull null]);
    raw.storage=disk(100,50,5,4096);result=decoded(TLinkSystemStatusBody(Runtime::Unknown,&error,{},injected,&raw));
    assert([result[@"storage"][@"condition"] isEqual:@"low"]&&[result[@"storage"][@"unit"] isEqual:@"byte"]);
    raw.storage=disk(UINT64_MAX,0,0,2);result=decoded(TLinkSystemStatusBody(Runtime::Unknown,&error,{},injected,&raw));
    assert([result[@"storage"][@"status"] isEqual:@"unavailable"]&&result[@"storage"][@"totalBytes"]==[NSNull null]);
    assert(!TLinkSystemStatusBody(Runtime::Unknown,&error,{},throwing)&&[error isEqual:@"status_failed"]);
    assert(!TLinkSystemStatusBody(Runtime::Unknown,&error,{},objcThrowing)&&[error isEqual:@"status_failed"]);
    {Admission a,b,c,d;assert(a&&b&&c&&d);assert(!TLinkSystemStatusBody(Runtime::Unknown,&error)&&[error isEqual:@"status_busy"]);}
    for(unsigned stopAt=1;stopAt<=4;++stopAt){unsigned actorCalls=0;
        assert(!TLinkSystemStatusBody(Runtime::Unknown,&error,[&]{return ++actorCalls==stopAt;},injected,&raw));
        assert([error isEqual:@"status_cancelled"]&&!pending());
    }
    for(unsigned fault=0;fault<4;++fault){
        auto cancellation=std::make_shared<TLinkNativeCancellation>();
        auto parent=std::make_shared<TLinkNativeBudget>(cancellation,fault==1?1:TLinkNativeDeadline(5),fault==2?32:16384,false,true);
        TLinkNativeBudgetScope scope(parent);if(fault==0)cancellation->cancel();
        CancelReader fixture{raw,cancellation};
        assert(!TLinkSystemStatusBody(Runtime::Unknown,&error,{},fault==3?cancelReader:injected,fault==3?(void *)&fixture:(void *)&raw));
        assert([error isEqual:fault==1?@"status_timeout":fault==2?@"status_response_too_large":@"status_cancelled"]);
        assert(TLinkCurrentNativeBudget()==parent&&parent->response().empty());
    }
    auto parent=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(5),16384,false,true);
    {TLinkNativeBudgetScope scope(parent);rootStatus((const unsigned char *)"status_v1",9,nullptr);
        assert([decoded([[rootReply componentsSeparatedByString:@";;"] objectAtIndex:1])[@"runtime"][@"role"] isEqual:@"springboard_bridge"]);
        assert(!parent->response().empty()&&TLinkCurrentNativeBudget()==parent);}
    for(NSString *legacy in @[@"1",@"30",@"status_v1x",@"status_v1;;x"]){NSData *bytes=[legacy dataUsingEncoding:NSUTF8StringEncoding];rootStatus((const unsigned char *)bytes.bytes,bytes.length,nullptr);assert([rootReply isEqual:@"legacy-route"]);}
    for(NSString *wire in @[@"0;;bad",@"-1;;eA==",@"0;;e30=",@"0;;eA==;;extra"])
        assert(![TLinkSystemStatusDecode(@{@"ok":@YES,@"raw":wire})[@"ok"] boolValue]);
    assert([TLinkSystemStatusDecode(@{@"ok":@NO,@"raw":@"-1;;frame_cancelled\r\n"})[@"error"] isEqual:@"frame_cancelled"]);
    NSDictionary *legacyFailure=@{@"ok":@NO,@"code":@-1,@"raw":@"-1;;frame_cancelled",@"payload":@";frame_cancelled",@"error":@";frame_cancelled"};
    NSDictionary *normalized=TLinkSystemStatusDecode(legacyFailure);
    assert([normalized[@"error"] isEqual:@"frame_cancelled"]&&[legacyFailure[@"error"] isEqual:@";frame_cancelled"]);
    assert([normalized[@"raw"] isEqual:legacyFailure[@"raw"]]&&[normalized[@"payload"] isEqual:legacyFailure[@"payload"]]&&[normalized[@"code"] isEqual:@-1]);
    assert([TLinkSystemStatusDecode(@{@"ok":@NO,@"raw":@"-1;;frame_cancelled\r\n",@"error":@";frame_cancelled"})[@"error"] isEqual:@"frame_cancelled"]);
    for(NSString *code in @[@"frame_processing_failed",@"status_cancelled",@"status_response_too_large"]){
        NSString *wire=[@"-1;;" stringByAppendingString:code];
        NSDictionary *failure=@{@"ok":@NO,@"raw":wire,@"error":[@";" stringByAppendingString:code]};
        assert([TLinkSystemStatusDecode(failure)[@"error"] isEqual:code]);
    }
    NSDictionary *explicitError=@{@"ok":@NO,@"raw":@"-1;;frame_cancelled",@"error":@"native_cancelled"};
    assert(TLinkSystemStatusDecode(explicitError)==explicitError);
    NSDictionary *differentError=@{@"ok":@NO,@"raw":@"-1;;frame_cancelled",@"error":@";different_error"};
    assert(TLinkSystemStatusDecode(differentError)==differentError);
    NSDictionary *missingWire=@{@"ok":@NO,@"error":@";frame_cancelled"};
    assert(TLinkSystemStatusDecode(missingWire)==missingWire);
    assert([TLinkSystemStatusDecode(@{@"ok":@NO,@"raw":@"-1;;",@"error":@";"})[@"error"] isEqual:@"status_failed"]);
    assert(!batteryWrites&&!pending()&&!TLinkCurrentNativeBudget());
    puts("S1 Foundation passed: current provider, Root exact task25 branch, real bounded serializer/parent sink, byte strings, unknown peers/runtime, disabled battery without writes, disk/uptime faults, stop/deadline/output/admission/exception unwind. UIDevice doubled; UIKit/device qualification pending.");
}}
