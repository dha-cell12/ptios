#import <Foundation/Foundation.h>
#include "../shared/TLinkDiagnosticCrashFiles.h"
#include "../shared/TLinkDiagnosticLogQueryNative.h"
#import "../stream-app/app/TLinkDiagnosticCrashReports.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <thread>
static std::string fixturePath;
static uint64_t fixtureNow=1000;
static unsigned responseFault=0;
static std::shared_ptr<TLinkNativeCancellation> fixtureCancellation;
static const char *fixtureCrashRoot(){return fixturePath.c_str();}
static NSData *fixtureCrashJSON(NSDictionary *result){
    if(responseFault==1)[NSException raise:@"fixture" format:@"response"];
    if(responseFault==2)throw 2;
    if(responseFault==3)fixtureCancellation->cancel();
    if(responseFault==4)return nil;
    if(responseFault==5)fixtureNow=61000;
    return [NSJSONSerialization dataWithJSONObject:result options:0 error:nil];
}
// Current implementation, with only root/clock/response-fault provider seams.
#include "DiagnosticCrashUnderTest.inc"
static void writeData(NSString *leaf,NSData *data){
    TLinkDiagnosticCrash::File root(TLinkDiagnosticCrash::directory(fixtureCrashRoot()));assert(root.get()>=0);
    TLinkDiagnosticCrash::File file(::openat(root.get(),leaf.UTF8String,O_CREAT|O_TRUNC|O_WRONLY,0600));assert(file.get()>=0);
    const uint8_t *bytes=static_cast<const uint8_t *>(data.bytes);size_t offset=0;
    while(offset<data.length){ssize_t n=::write(file.get(),bytes+offset,data.length-offset);assert(n>0);offset+=size_t(n);}
}
static NSData *reportData(NSString *process){
    NSDictionary *report=@{@"procName":process,@"exception":@{@"type":@"EXC_CRASH",@"signal":@"SIGABRT",@"codes":@"private-secret"},
        @"termination":@{@"namespace":@"SIGNAL",@"code":@6},@"threads":@[@{}],@"faultingThread":@0,
        @"incident":@"private-secret",@"procPath":@"/private/account/private-secret",@"userInfo":@"Lỗi thử nghiệm 🚦 clipboard=private-secret",
        @"usedImages":@[@{@"path":@"private-secret",@"uuid":@"private-secret"}]};
    return [NSJSONSerialization dataWithJSONObject:report options:0 error:nil];
}
static NSDictionary *catalog(TLinkDiagnosticCrashReports *reader){
    NSDictionary *reply=[reader inventoryWithOptions:nil];assert([reply[@"ok"] boolValue]);return reply;
}
static NSString *selection(NSDictionary *inventory,NSString *process){
    for(NSDictionary *row in inventory[@"reports"])if([row[@"process"] isEqual:process])return row[@"reportId"];
    assert(false);return nil;
}
static NSDictionary *readSelected(TLinkDiagnosticCrashReports *reader,NSString *identifier){return [reader readWithOptions:@{@"reportId":identifier}];}
static void privateOutput(NSDictionary *reply){
    NSData *data=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];assert(data&&data.length<=16384);
    NSString *text=[[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding];
    for(NSString *hidden in @[@"private-secret",@"procPath",@"usedImages",@"incident",@"userInfo",@"StreamControl-1.ips"])
        assert(![text containsString:hidden]);
}
int main(){@autoreleasepool{
    char path[]="/private/tmp/ptios-crash-native-XXXXXX";assert(::mkdtemp(path));fixturePath=path;
    TLinkDiagnosticCrashReports *reader=[TLinkDiagnosticCrashReports new],*other=[TLinkDiagnosticCrashReports new];
    assert([[TLinkDiagnosticCrashReports capabilities][@"contentMode"] isEqual:@"allowlisted_summary"]);
    for(id bad in @[@[],@{@"path":@"/etc/passwd"},@{@"maxReports":@YES},@{@"maxReports":@33},@{@"timeoutMs":@49},@{@"maxInputBytes":@262145},@{@"maxBytes":@4095}])
        assert(![[reader inventoryWithOptions:bad][@"ok"] boolValue]);
    for(id bad in @[@{},@{@"reportId":@"../outside"},@{@"reportId":@YES},@{@"reportId":@"01234567-89ab-cdef-0123-456789abcdef",@"path":@"x"}])
        assert(![[reader readWithOptions:bad][@"ok"] boolValue]);
    auto empty=catalog(reader);assert([empty[@"reports"] count]==0&&[empty[@"availability"] isEqual:@"available"]);
    writeData(@"StreamControl-1.ips",reportData(@"StreamControl"));writeData(@"streamd-1.ips",reportData(@"streamd"));
    NSMutableData *two=[NSMutableData dataWithData:[@"{\"app_name\":\"TLinkTestHost\",\"incident_id\":\"private-secret\"}\n" dataUsingEncoding:NSUTF8StringEncoding]];
    [two appendData:reportData(@"TLinkTestHost")];writeData(@"TLinkTestHost-1.ips",two);
    writeData(@"OtherApp-1.ips",reportData(@"OtherApp"));writeData(@"StreamControl-spoof.ips",reportData(@"OtherApp"));
    writeData(@"StreamControl-truncated.ips",[@"{\"procName\":\"StreamControl\"" dataUsingEncoding:NSUTF8StringEncoding]);
    writeData(@"StreamControl-large.ips",[NSMutableData dataWithLength:TLinkDiagnosticCrash::MaxInput+1]);
    writeData(@"StreamControl-bundle.ips",[@"{\"procName\":\"StreamControl\",\"bundleInfo\":{\"CFBundleIdentifier\":\"other.app\"}}" dataUsingEncoding:NSUTF8StringEncoding]);
    NSMutableData *wrongHeader=[NSMutableData dataWithData:[@"{\"app_name\":\"OtherApp\"}\n" dataUsingEncoding:NSUTF8StringEncoding]];
    [wrongHeader appendData:reportData(@"StreamControl")];writeData(@"StreamControl-header.ips",wrongHeader);
    NSDictionary *listed=catalog(reader);assert([listed[@"reports"] count]==3&&[listed[@"rejectedCandidates"] unsignedIntValue]==5);
    privateOutput(listed);NSString *reportId=selection(listed,@"StreamControl");
    NSDictionary *reply=readSelected(reader,reportId);assert([reply[@"ok"] boolValue]);privateOutput(reply);
    assert([reply[@"report"][@"exceptionType"] isEqual:@"EXC_CRASH"]&&[reply[@"report"][@"terminationCode"] intValue]==6);
    assert([readSelected(other,reportId)[@"error"] isEqual:@"crash_unknown_selection"]);
    fixtureNow=61000;assert([readSelected(reader,reportId)[@"error"] isEqual:@"crash_selection_expired"]);fixtureNow=1000;
    responseFault=5;reply=readSelected(reader,reportId);responseFault=0;fixtureNow=1000;
    assert([reply[@"error"] isEqual:@"crash_selection_expired"]);
    {TLinkDiagnosticCrash::Admission a,b;assert(a&&b);assert([[reader inventoryWithOptions:nil][@"error"] isEqual:@"crash_busy"]);}
    for(unsigned fault=1;fault<=4;++fault){
        fixtureCancellation=std::make_shared<TLinkNativeCancellation>();auto parent=std::make_shared<TLinkNativeBudget>(fixtureCancellation,TLinkNativeDeadline(5),32768);
        {TLinkNativeBudgetScope scope(parent);responseFault=fault;reply=[reader inventoryWithOptions:nil];responseFault=0;
            assert(![reply[@"ok"] boolValue]&&TLinkCurrentNativeBudget()==parent);}
        assert([readSelected(reader,reportId)[@"ok"] boolValue]&&!TLinkDiagnosticCrash::pending());
    }
    {auto parent=std::make_shared<TLinkNativeBudget>(nullptr,1,32768);TLinkNativeBudgetScope scope(parent);
        assert([[reader inventoryWithOptions:nil][@"error"] isEqual:@"crash_timeout"]);}
    {auto parent=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(5),32);TLinkNativeBudgetScope scope(parent);
        assert([[reader inventoryWithOptions:nil][@"error"] isEqual:@"crash_output_limit"]);}
    listed=catalog(reader);assert([readSelected(reader,reportId)[@"error"] isEqual:@"crash_unknown_selection"]);reportId=selection(listed,@"StreamControl");
    {TLinkDiagnosticCrash::File root(TLinkDiagnosticCrash::directory(fixtureCrashRoot()));assert(root.get()>=0);
        assert(::renameat(root.get(),"StreamControl-1.ips",root.get(),"saved") == 0);
        writeData(@"StreamControl-1.ips",reportData(@"StreamControl"));assert(![readSelected(reader,reportId)[@"ok"] boolValue]);
        assert(::unlinkat(root.get(),"saved",0)==0);}
    listed=catalog(reader);reportId=selection(listed,@"StreamControl");
    std::vector<std::thread> threads;
    for(unsigned i=0;i<8;++i)threads.emplace_back([reader,reportId]{@autoreleasepool{for(unsigned n=0;n<10;++n){
        NSDictionary *value=readSelected(reader,reportId);assert([value[@"ok"] boolValue]||[value[@"error"] isEqual:@"crash_busy"]);
    }}});
    for(auto &thread:threads)thread.join();assert(!TLinkDiagnosticCrash::pending());
    std::string saved=fixturePath+"-saved";assert(::rename(fixturePath.c_str(),saved.c_str())==0);assert(::mkdir(fixturePath.c_str(),0700)==0);
    assert([readSelected(reader,reportId)[@"error"] isEqual:@"crash_source_changed"]);
    assert(::rmdir(fixturePath.c_str())==0);assert(::rename(saved.c_str(),fixturePath.c_str())==0);
    NSDictionary *limited=[reader inventoryWithOptions:@{@"maxReports":@1}];
    assert([limited[@"ok"] boolValue]&&[limited[@"reports"] count]==1&&[limited[@"truncated"] boolValue]);
    limited=[reader inventoryWithOptions:@{@"maxScanEntries":@1}];
    assert([limited[@"ok"] boolValue]&&[limited[@"visitedDirectoryEntries"] intValue]<=1&&[limited[@"truncated"] boolValue]);
    const std::string original=fixturePath;fixturePath+="/absent";auto absent=catalog(reader);
    assert([absent[@"availability"] isEqual:@"absent"]&&[absent[@"reports"] count]==0);fixturePath=original;
    if(::geteuid()!=0){assert(::chmod(fixturePath.c_str(),0000)==0);reply=[reader inventoryWithOptions:nil];assert(::chmod(fixturePath.c_str(),0700)==0);
        assert([reply[@"error"] isEqual:@"crash_permission_denied"]);}else puts("L2c permission-denied case SKIP: fixture running as root.");
    assert([[NSFileManager defaultManager] removeItemAtPath:[NSString stringWithUTF8String:fixturePath.c_str()] error:nil]);
    assert(!TLinkDiagnosticCrash::pending()&&!TLinkCurrentNativeBudget());
    puts("L2c Foundation passed: current inventory/selection/summary, real IPS header/body, owned metadata validation, omission of private content, malformed/oversized reports, catalog expiry/instance isolation/refresh, failed-response rollback, parent stop/output, concurrent admission, source replacement/absence/permission; no final admissions. Device permissions remain outstanding.");
}}
