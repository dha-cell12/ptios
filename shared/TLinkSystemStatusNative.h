#ifndef TLINK_SYSTEM_STATUS_NATIVE_H
#define TLINK_SYSTEM_STATUS_NATIVE_H
#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#import "TLinkAXJSONOutput.h"
#include "TLinkSystemStatus.h"
#include "TLinkNativeDispatch.h"
#include <sys/mount.h>
#include <sys/utsname.h>
#include <cstring>
#include <functional>

@protocol TLinkStatusDevice <NSObject>
+ (id)currentDevice;
- (BOOL)isBatteryMonitoringEnabled;
- (float)batteryLevel;
- (NSInteger)batteryState;
@end
@protocol TLinkStatusPower <NSObject>
- (BOOL)isLowPowerModeEnabled;
@end

static inline uint64_t TLinkStatusNowMs(){return TLinkNativeNowNs()/1000000;}
static inline TLinkSystemStatus::Raw TLinkReadSystemStatus(void *){
    using namespace TLinkSystemStatus;
    Raw raw;NSProcessInfo *process=[NSProcessInfo processInfo];
    @try{auto v=process.operatingSystemVersion;raw.major=v.majorVersion;raw.minor=v.minorVersion;raw.patch=v.patchVersion;
        raw.os=raw.major>0&&raw.major<=999&&raw.minor>=0&&raw.minor<=999&&raw.patch>=0&&raw.patch<=999;}@catch(NSException *exception){(void)exception;}
    if(TLinkNativeStopped())return raw;
    @try{raw.processorsTotal=process.processorCount;raw.processorsActive=process.activeProcessorCount;raw.processors=true;}@catch(NSException *exception){(void)exception;}
    @try{raw.physicalMemory=process.physicalMemory;raw.memory=true;}@catch(NSException *exception){(void)exception;}
    @try{raw.uptimeSeconds=process.systemUptime;raw.uptimeKnown=true;}@catch(NSException *exception){(void)exception;}
    if(TLinkNativeStopped())return raw;
    struct utsname machine{};
    if(uname(&machine)==0){const size_t count=strnlen(machine.machine,sizeof(machine.machine));
        if(count&&count<sizeof(raw.hardwareMachine)){bool ascii=true;for(size_t i=0;i<count;++i)if((unsigned char)machine.machine[i]<32||(unsigned char)machine.machine[i]>126)ascii=false;
            if(ascii){memcpy(raw.hardwareMachine,machine.machine,count);raw.machine=true;}}}
    struct statfs volume{};
    if(!TLinkNativeStopped()&&statfs("/var",&volume)==0&&volume.f_bsize>0)
        raw.storage=disk(uint64_t(volume.f_blocks),uint64_t(volume.f_bfree),uint64_t(volume.f_bavail),uint64_t(volume.f_bsize));
    if(TLinkNativeStopped())return raw;
    @try{if([process respondsToSelector:@selector(isLowPowerModeEnabled)]){raw.lowPowerEnabled=[(id<TLinkStatusPower>)process isLowPowerModeEnabled];raw.lowPower=State::Available;}}
    @catch(NSException *exception){(void)exception;raw.lowPower=State::Unavailable;}
    Class factory=NSClassFromString(@"UIDevice");
    if([factory respondsToSelector:@selector(currentDevice)]&&[factory instancesRespondToSelector:@selector(isBatteryMonitoringEnabled)]){
        __block Battery battery;const auto sample=^{@try{
            id<TLinkStatusDevice> device=[factory currentDevice];
            if(![device respondsToSelector:@selector(batteryLevel)]||![device respondsToSelector:@selector(batteryState)])return;
            battery.support=State::Available;battery.monitoring=[device isBatteryMonitoringEnabled];
            if(battery.monitoring){battery.level=[device batteryLevel];battery.state=int([device batteryState]);
                if(![device isBatteryMonitoringEnabled]){battery.monitoring=false;battery.level=-1;battery.state=0;}}
        }@catch(NSException *exception){(void)exception;battery.support=State::Unavailable;}};
        if(!TLinkNativeStopped()){if([NSThread isMainThread])sample();else TLinkNativeDispatchSync(dispatch_get_main_queue(),sample);}
        raw.battery=battery;
    }
    return raw;
}
static inline NSDictionary *TLinkStatusField(TLinkSystemStatus::State state,id value,NSString *unit,NSString *source){
    using namespace TLinkSystemStatus;
    return @{@"status":[NSString stringWithUTF8String:name(state)],@"value":state==State::Available?(value?:[NSNull null]):[NSNull null],
        @"unit":unit,@"source":source,@"supported":@(state!=State::Unsupported),@"verified":@(state==State::Available),
        @"reliability":state==State::Available?@"reported":@"unverified"};
}
static inline NSString *TLinkStatusBytes(uint64_t value){return [NSString stringWithFormat:@"%llu",(unsigned long long)value];}
static inline NSDictionary *TLinkStatusResult(const TLinkSystemStatus::Raw &raw,TLinkSystemStatus::Runtime runtime,uint64_t start,uint64_t finish){
    using namespace TLinkSystemStatus;
    const bool known=runtime==Runtime::SpringBoard||runtime==Runtime::TrollStore;
    const State reported=State::Available,unavailable=State::Unavailable,unknown=State::Unknown;
    NSString *role=[NSString stringWithUTF8String:TLinkSystemStatus::runtime(runtime)];
    NSString *os=raw.os?[NSString stringWithFormat:@"%lld.%lld.%lld",(long long)raw.major,(long long)raw.minor,(long long)raw.patch]:nil;
    NSString *machine=raw.machine?[[NSString alloc] initWithBytes:raw.hardwareMachine length:strnlen(raw.hardwareMachine,sizeof(raw.hardwareMachine)) encoding:NSASCIIStringEncoding]:nil;
    NSDictionary *software=TLinkStatusField(unknown,nil,@"version",@"ptios_version_not_embedded");
    NSMutableArray *services=[NSMutableArray array];
    for(NSString *service in @[@"springboard_bridge",@"streamd",@"tlinkautod",@"tlinkauto-jsd"]){
        const bool own=known&&[service isEqual:role];
        [services addObject:@{@"name":service,@"status":own?@"running":@"unknown",@"verified":@(own),
            @"source":own?@"executing_native_handler":@"not_observed",@"observedMonoMs":own?(id)@(finish):[NSNull null],
            @"version":software,@"peerProbeSupported":@NO}];
    }
    return @{@"schema":@"system_status_v1",@"version":@1,@"status":@"partial",@"atomic":@NO,
        @"startedMonoMs":@(start),@"completedMonoMs":@(finish),@"cache":@"none",@"byteEncoding":@"uint64_decimal_string",
        @"runtime":@{@"role":known?role:@"unknown",@"status":known?@"available":@"unknown",@"source":@"native_adapter_target",@"supported":@YES,@"verified":@(known),@"reliability":known?@"declared":@"unverified"},
        @"osVersion":TLinkStatusField(raw.os?reported:unavailable,os,@"version",@"NSProcessInfo.operatingSystemVersion"),
        @"hardwareMachine":TLinkStatusField(machine.length?reported:unavailable,machine,@"model_code",@"uname.machine"),
        @"cpu":@{@"logicalCount":TLinkStatusField(raw.processors&&cpu(raw.processorsTotal)?reported:unavailable,@(raw.processorsTotal),@"count",@"NSProcessInfo.processorCount"),
            @"activeCount":TLinkStatusField(raw.processors&&cpu(raw.processorsTotal)&&cpu(raw.processorsActive)&&raw.processorsActive<=raw.processorsTotal?reported:unavailable,@(raw.processorsActive),@"count",@"NSProcessInfo.activeProcessorCount")},
        @"memory":@{@"physicalBytes":TLinkStatusField(raw.memory&&raw.physicalMemory?reported:unavailable,TLinkStatusBytes(raw.physicalMemory),@"byte",@"NSProcessInfo.physicalMemory"),
            @"availableBytes":TLinkStatusField(State::Unsupported,nil,@"byte",@"no_available_memory_provider")},
        @"storage":@{@"scope":@"data_volume",@"status":raw.storage.valid?@"available":@"unavailable",@"supported":@YES,@"reliability":raw.storage.valid?@"reported":@"unverified",@"source":@"statfs.fixed_data_volume",
            @"totalBytes":raw.storage.valid?(id)TLinkStatusBytes(raw.storage.total):[NSNull null],
            @"freeBytes":raw.storage.valid?(id)TLinkStatusBytes(raw.storage.free):[NSNull null],
            @"availableBytes":raw.storage.valid?(id)TLinkStatusBytes(raw.storage.available):[NSNull null],@"unit":@"byte",
            @"condition":[NSString stringWithUTF8String:spaceCondition(raw.storage)],@"lowThresholdPercent":@5,@"verified":@(raw.storage.valid)},
        @"uptime":TLinkStatusField(raw.uptimeKnown&&uptime(raw.uptimeSeconds)?reported:unavailable,@(uptime(raw.uptimeSeconds)?raw.uptimeSeconds:0),@"second",@"NSProcessInfo.systemUptime"),
        @"battery":@{@"monitoringEnabled":TLinkStatusField(raw.battery.support,@(raw.battery.monitoring),@"boolean",@"UIDevice.isBatteryMonitoringEnabled"),
            @"levelPercent":TLinkStatusField(levelState(raw.battery),@(levelState(raw.battery)==reported?raw.battery.level*100:0),@"percent",@"UIDevice.batteryLevel"),
            @"charging":TLinkStatusField(chargingState(raw.battery),@(raw.battery.state==2||raw.battery.state==3),@"boolean",@"UIDevice.batteryState")},
        @"lowPowerMode":TLinkStatusField(raw.lowPower,@(raw.lowPowerEnabled),@"boolean",@"NSProcessInfo.isLowPowerModeEnabled"),
        @"softwareVersion":software,@"services":services,
        @"warnings":@[@"non_atomic_observation",@"peer_service_state_not_observed",@"ptios_version_unknown"]};
}
using TLinkStatusReader=TLinkSystemStatus::Raw(*)(void *);
static inline NSString *TLinkSystemStatusBody(TLinkSystemStatus::Runtime runtime,NSString **error,
    const std::function<bool()> &actorStop={},TLinkStatusReader reader=TLinkReadSystemStatus,void *context=nullptr){
    using namespace TLinkSystemStatus;
    auto fail=[&](NSString *code)->NSString *{if(error)*error=code;return nil;};
    @try{try{
        auto parent=TLinkCurrentNativeBudget();
        auto budget=parent?std::make_shared<TLinkNativeBudget>(TLinkNativeDeadline(2),parent):
            std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(2),16384);
        TLinkNativeBudgetScope scope(budget);
        auto stop=[&]()->NSString *{if(actorStop&&actorStop())return @"status_cancelled";
            if(budget->reason()==TLinkNativeStop::Deadline)return @"status_timeout";
            if(budget->reason()==TLinkNativeStop::OutputLimit)return @"status_response_too_large";
            return budget->stopped()?@"status_cancelled":nil;};
        if(NSString *code=stop())return fail(code);
        Admission admission;if(!admission)return fail(@"status_busy");
        const uint64_t start=TLinkStatusNowMs();Raw raw=reader(context);
        if(NSString *code=stop())return fail(code);
        const uint64_t finish=TLinkStatusNowMs();if(finish<start)return fail(@"status_clock_invalid");
        NSDictionary *result=TLinkStatusResult(raw,runtime,start,finish);BOOL tooLarge=false,stopped=false;
        NSData *json=TLinkAXBoundedJSONDataWithStop(result,&tooLarge,&stopped);
        if(NSString *code=stop())return fail(code);
        if(!json||json.length>8192)return fail(@"status_response_too_large");
        NSString *encoded=[json base64EncodedStringWithOptions:0];
        if(!budget->outputAllowed(encoded.length+5))return fail(@"status_response_too_large");
        if(NSString *code=stop())return fail(code);return encoded;
    }catch(...){return fail(@"status_failed");}}@catch(NSException *exception){(void)exception;return fail(@"status_failed");}
}
static inline NSDictionary *TLinkSystemStatusDecode(NSDictionary *result){
    if(![result[@"ok"] boolValue]){
        id error=result[@"error"];
        if([error isKindOfClass:[NSString class]]&&[error length]<=128){
            // Legacy TrollStore TaskResult slices both 0;; and -1;; at index 3.
            // Normalize only that exact wire-derived failure in this new API;
            // keep the shared parser and unrelated explicit error codes intact.
            NSString *raw=result[@"raw"];
            if([raw isKindOfClass:[NSString class]]&&raw.length<=1024){
                NSString *wire=[raw stringByTrimmingCharactersInSet:[NSCharacterSet newlineCharacterSet]];
                if([wire hasPrefix:@"-1;;"]&&[error isEqual:[wire substringFromIndex:3]]){
                    NSString *code=[wire substringFromIndex:4];
                    NSMutableDictionary *decoded=[result mutableCopy];decoded[@"error"]=code.length?code:@"status_failed";return decoded;
                }
            }
            return result;
        }
        NSString *raw=result[@"raw"];NSArray *parts=([raw isKindOfClass:[NSString class]]&&raw.length<=1024)?[raw componentsSeparatedByString:@";;"]:@[];
        NSString *code=parts.count>1?[parts[1] stringByTrimmingCharactersInSet:[NSCharacterSet newlineCharacterSet]]:@"status_failed";
        return @{@"ok":@NO,@"error":code.length<=128?code:@"status_failed"};
    }
    NSString *raw=result[@"raw"];if(![raw isKindOfClass:[NSString class]]||raw.length>11000)return @{@"ok":@NO,@"error":@"status_invalid_response"};
    NSArray *parts=[[raw stringByTrimmingCharactersInSet:[NSCharacterSet newlineCharacterSet]] componentsSeparatedByString:@";;"];
    NSData *json=parts.count==2&&[parts[0] isEqual:@"0"]?[[NSData alloc] initWithBase64EncodedString:parts[1] options:0]:nil;
    id object=json&&json.length<=8192?[NSJSONSerialization JSONObjectWithData:json options:0 error:nil]:nil;
    if(![object isKindOfClass:[NSDictionary class]]||![object[@"schema"] isEqual:@"system_status_v1"]||![object[@"version"] isEqual:@1])return @{@"ok":@NO,@"error":@"status_invalid_response"};
    return @{@"ok":@YES,@"systemStatus":object};
}
#endif
