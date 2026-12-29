#import <Foundation/Foundation.h>
#include "../shared/jsruntime/TLinkJSAppProfileLog.h"
#include <cassert>
#include <cstdio>
#include <stdexcept>
using namespace TLinkJSSDK;
using namespace TLinkJSSDK::App;
int main(){@autoreleasepool{
    Profile::LogQuota quota;
    __block unsigned emitted=0;
    unsigned called=0;
    BOOL allowLog=YES;BOOL *allow=&allowLog;
    __block NSString *last=nil;
    BOOL (^mayLog)(void)=^BOOL{return *allow;};
    void (^log)(NSString *,NSString *)=^(NSString *level,NSString *line){assert([level isEqual:@"info"]);++emitted;last=line;};
    NSDictionary *original=@{@"ok":@NO,@"code":@"timeout",@"error":@"PRIVATE_CANARY:/private/Application",
        @"value":@{@"bundleId":@"PRIVATE_CANARY.bundle",@"pid":@987654321}};
    NSDictionary *result=profiledBulk(Operation::AppRunning,quota,mayLog,log,[&]{
        ++called;Profile::Span stage(Profile::Stage::ProcessBefore);
        Profile::add(Profile::Counter::ProcessBefore,13);return original;
    });
    assert(result==original&&called==1&&emitted==1&&!Profile::active());
    NSString *prefix=@"[PTIOS_APP_QUERY_PROFILE_V1] ";
    assert([last hasPrefix:prefix]&&![last containsString:@"PRIVATE_CANARY"]&&![last containsString:@"987654321"]);
    NSData *data=[[last substringFromIndex:prefix.length] dataUsingEncoding:NSUTF8StringEncoding];
    NSDictionary *report=[NSJSONSerialization JSONObjectWithData:data options:0 error:nil];
    assert(report.count==8&&[report[@"schema"] isEqual:@"sdk_app_query_profile_v1"]&&
        [report[@"operation"] isEqual:@"app.running"]&&[report[@"status"] isEqual:@"timeout"]&&
        [report[@"ceilingMs"] unsignedIntValue]==2000);
    // Exact field allowlist and types: no identity fields retained.
    assert([report[@"stageTimes"] isEqual:@"inclusive"]&&[report[@"stages"] count]==Profile::StageCount&&
        [report[@"counters"] count]==Profile::CounterCount&&[report[@"counters"][@"process_before"] unsignedLongLongValue]==13);
    assert([report[@"stages"][@"process_before"][@"calls"] unsignedLongLongValue]==1);
    // P2b adds only fixed aggregate stage names; even saturated numeric
    // counts fit the existing bounded report without identity data.
    Profile::Snapshot maximum;maximum.totalNs=Profile::MaxExact;
    for(auto &stage:maximum.stages){stage.ns=Profile::MaxExact;stage.calls=Profile::MaxExact;}
    maximum.counters.fill(Profile::MaxExact);
    NSString *bounded=profileLine(Operation::AppList,maximum,original);
    assert(bounded.length&&[bounded containsString:@"support_discovery"]&&[bounded containsString:@"cached_authority"]&&
        [bounded containsString:@"live_authority"]&&[bounded containsString:@"full_authority"]&&
        [[bounded substringFromIndex:prefix.length] lengthOfBytesUsingEncoding:NSUTF8StringEncoding]<=3072&&
        ![bounded containsString:@"PRIVATE_CANARY"]);
    const unsigned before=emitted;
    allowLog=NO;
    result=profiledBulk(Operation::AppList,quota,mayLog,log,[&]{assert(!Profile::active());++called;return original;});
    assert(result==original&&emitted==before);
    allowLog=YES;
    result=profiledBulk(Operation::AppList,quota,mayLog,log,[&]{allowLog=NO;++called;return original;});
    assert(result==original&&emitted==before&&!Profile::active());allowLog=YES;
    result=profiledBulk(Operation::AppInfo,quota,mayLog,log,[&]{assert(!Profile::active());++called;return original;});
    assert(result==original&&emitted==before);
    void (^badLog)(NSString *,NSString *)=^(NSString *level,NSString *message){(void)level;(void)message;throw std::runtime_error("must not alter query");};
    result=profiledBulk(Operation::AppList,quota,mayLog,badLog,[&]{++called;return original;});
    assert(result==original&&!Profile::active());
    void (^badNS)(NSString *,NSString *)=^(NSString *level,NSString *message){(void)level;(void)message;[NSException raise:@"bad log" format:@"ignored"];};
    result=profiledBulk(Operation::AppList,quota,mayLog,badNS,[&]{++called;return original;});
    assert(result==original&&!Profile::active());
    for(unsigned i=0;i<64;++i){
        result=profiledBulk(Operation::AppList,quota,mayLog,log,[&]{++called;return original;});
        assert(result==original&&!Profile::active());
    }
    assert(called==70&&emitted==Profile::LogQuota::Limit-3);
    puts("P2 SDK local profile log fixture: exact numeric schema, preserved reply and once-only query, mayLog/exception isolation, per-run quota; no device.");
    return 0;
}}
