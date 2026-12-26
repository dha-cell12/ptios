#pragma once
#import <Foundation/Foundation.h>
#include "TLinkJSContract.h"
#include "TLinkJSSystemInfoCore.h"
#include <chrono>
#include <functional>

namespace TLinkJSSDK { namespace SystemInfo {
using Reader=std::function<Sample()>;
using Clock=std::function<uint64_t()>;
using Stop=std::function<NSString *()>;
inline uint64_t nowMs(){
    return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());
}
inline Sample read(){
    NSProcessInfo *process=NSProcessInfo.processInfo;
    const NSOperatingSystemVersion version=process.operatingSystemVersion;
    Sample sample;sample.major=version.majorVersion;sample.minor=version.minorVersion;sample.patch=version.patchVersion;
    sample.logicalCPUs=process.processorCount;sample.activeCPUs=process.activeProcessorCount;
    sample.physicalMemoryBytes=process.physicalMemory;return sample;
}
inline NSDictionary *failure(NSString *code){
    return @{@"ok":@NO,@"code":code,@"error":@"System information unavailable",@"retryable":@NO};
}
inline NSString *stopCode(const Stop &stop){
    if(!stop)return @"cancelled";
    NSString *code=stop();if(!code)return nil;
    for(NSString *known in @[@"cancelled",@"timeout",@"output_limit",@"license_required",@"permission_denied",
        @"owner_mismatch",@"context_changed",@"backend_unavailable"])
        if([code isEqual:known])return known;
    return @"cancelled";
}
inline uint32_t deadlineMs(){
    size_t count=0;const auto contracts=Contracts(count);
    for(size_t i=0;i<count;++i)if(contracts[i].operation==Operation::SystemInfo)return contracts[i].deadlineMs;
    return 0;
}
// The actual block revalidates the no-argument schema independently of JS.
// Timeouts are cooperative: Foundation getters cannot be forcibly interrupted.
inline NSDictionary *invoke(id arguments,const Stop &stop,const Reader &reader=read,const Clock &clock=nowMs){
    @try{try{
        if(![arguments isKindOfClass:NSArray.class]||[arguments count]!=0)return failure(@"invalid_argument");
        if(NSString *code=stopCode(stop))return failure(code);
        if(!reader||!clock||!deadlineMs())return failure(@"backend_unavailable");
        const uint64_t started=clock();if(started>MaxExactJSInteger)return failure(@"backend_unavailable");
        const Sample sample=reader();
        if(NSString *code=stopCode(stop))return failure(code);
        const uint64_t finished=clock();
        if(!validObservation(started,finished))return failure(@"backend_unavailable");
        if(finished-started>=deadlineMs())return failure(@"timeout");
        if(!valid(sample))return failure(@"backend_unavailable");
        NSDictionary *value=@{@"schema":@"system_info_v2",@"source":@"NSProcessInfo",@"atomic":@NO,
            @"startedMonoMs":@(started),@"completedMonoMs":@(finished),
            @"osVersion":@{@"major":@(sample.major),@"minor":@(sample.minor),@"patch":@(sample.patch)},
            @"cpu":@{@"logicalCount":@(sample.logicalCPUs),@"activeCount":@(sample.activeCPUs)},
            @"physicalMemoryBytes":[NSString stringWithFormat:@"%llu",(unsigned long long)sample.physicalMemoryBytes]};
        if(NSString *code=stopCode(stop))return failure(code);
        const uint64_t returning=clock();
        if(!validObservation(finished,returning))return failure(@"backend_unavailable");
        if(returning-started>=deadlineMs())return failure(@"timeout");
        return @{@"ok":@YES,@"code":@"ok",@"value":value};
    }catch(...){return failure(@"backend_unavailable");}}
    @catch(__unused NSException *exception){return failure(@"backend_unavailable");}
}
}}
