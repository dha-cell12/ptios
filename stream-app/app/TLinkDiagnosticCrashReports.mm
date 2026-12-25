#import "TLinkDiagnosticCrashReports.h"
#include "../../shared/TLinkDiagnosticCrashFiles.h"
#include "../../shared/TLinkDiagnosticLogQueryNative.h"
#include <dirent.h>
#include <mutex>

// No runtime path injection, shell, writes, recursive scan or new entitlement.
static const char *TLinkCrashRoot(){return "/private/var/mobile/Library/Logs/CrashReporter";}
static uint64_t TLinkCrashNowMs(){return TLinkNativeNowNs()/1000000;}
static NSDictionary *TLinkCrashFailure(NSString *code){return @{@"ok":@NO,@"schema":@"diagnostic_crash_error_v1",@"error":code};}
static NSString *TLinkCrashStop(){
    const auto budget=TLinkCurrentNativeBudget();if(!budget)return nil;
    switch(budget->reason()){
        case TLinkNativeStop::Cancelled:return @"crash_cancelled";
        case TLinkNativeStop::Deadline:return @"crash_timeout";
        case TLinkNativeStop::OutputLimit:return @"crash_output_limit";
        default:return nil;
    }
}
static NSDictionary *TLinkCrashFinish(NSDictionary *result,size_t cap){
    if(NSString *stop=TLinkCrashStop())return TLinkCrashFailure(stop);
    NSData *json=[NSJSONSerialization dataWithJSONObject:result options:0 error:nil];
    if(!json||json.length>cap||!TLinkNativeOutputAllowed(json.length))return TLinkCrashFailure(@"crash_output_limit");
    if(NSString *stop=TLinkCrashStop())return TLinkCrashFailure(stop);return result;
}
static BOOL TLinkCrashOptions(id input,BOOL reading,TLinkDiagnosticCrash::Options &options,NSString **identifier){
    if(!input)input=@{};
    if(![input isKindOfClass:[NSDictionary class]]||[input count]>7)return NO;
    NSDictionary *limits=reading?@{@"maxBytes":@[@4096,@32768],@"timeoutMs":@[@50,@2000]}:
        @{@"maxReports":@[@1,@32],@"maxScanEntries":@[@1,@512],@"maxInputBytes":@[@4096,@262144],
          @"maxReadBytes":@[@262144,@1048576],@"maxBytes":@[@4096,@32768],@"timeoutMs":@[@50,@2000]};
    for(id key in input){if(![key isKindOfClass:[NSString class]])return NO;
        if(reading&&[key isEqual:@"reportId"])continue;
        NSArray *range=limits[key];uint64_t n=0;
        if(!range||!TLinkDiagnosticLogInteger(input[key],[range[0] unsignedLongLongValue],[range[1] unsignedLongLongValue],n))return NO;
        if([key isEqual:@"maxReports"])options.reports=size_t(n);else if([key isEqual:@"maxScanEntries"])options.scan=size_t(n);
        else if([key isEqual:@"maxInputBytes"])options.input=size_t(n);else if([key isEqual:@"maxReadBytes"])options.read=size_t(n);
        else if([key isEqual:@"maxBytes"])options.output=size_t(n);else options.timeout=n;
    }
    if(reading){id value=input[@"reportId"];
        if(![value isKindOfClass:[NSString class]]||[value length]!=36||!TLinkDiagnosticCrash::identifier([value UTF8String]))return NO;
        if(identifier)*identifier=[value copy];}
    return options.valid();
}
// Fixed strings and checked numeric fields only. Raw report strings, paths,
// incident/device IDs, registers, symbols, userInfo and app content never leave.
static NSDictionary *TLinkCrashSummary(const std::vector<uint8_t> &bytes,const char *expected){
    using TLinkDiagnosticCrash::boundedJSON;
    if(!boundedJSON(bytes.data(),bytes.size()))return nil;
    NSData *all=[NSData dataWithBytes:bytes.data() length:bytes.size()];
    NSDictionary *header=nil;id report=nil;
    const auto end=std::find(bytes.begin(),bytes.end(),uint8_t('\n'));
    if(end!=bytes.end()&&size_t(end-bytes.begin())<=8192){
        const size_t count=size_t(end-bytes.begin());
        id candidate=[NSJSONSerialization JSONObjectWithData:[all subdataWithRange:NSMakeRange(0,count)] options:0 error:nil];
        if([candidate isKindOfClass:[NSDictionary class]]&&candidate[@"app_name"]){
            header=candidate;report=[NSJSONSerialization JSONObjectWithData:[all subdataWithRange:NSMakeRange(count+1,all.length-count-1)] options:0 error:nil];
        }
    }
    if(!header)report=[NSJSONSerialization JSONObjectWithData:all options:0 error:nil];
    if(![report isKindOfClass:[NSDictionary class]])return nil;
    NSString *process=[NSString stringWithUTF8String:expected];
    if(![report[@"procName"] isKindOfClass:[NSString class]]||![report[@"procName"] isEqual:process])return nil;
    if(header&&![header[@"app_name"] isEqual:process])return nil;
    NSDictionary *bundle=report[@"bundleInfo"];
    if(bundle){if(![bundle isKindOfClass:[NSDictionary class]])return nil;
        NSString *wanted=[process isEqual:@"StreamControl"]?@"com.tlinkauto.streamcontrol":
            [process isEqual:@"TLinkTestHost"]?@"com.tlinkauto.testhost":@"streamd";
        if(bundle[@"CFBundleIdentifier"]&&![bundle[@"CFBundleIdentifier"] isEqual:wanted])return nil;}
    NSMutableDictionary *summary=[@{@"process":process,@"format":@"apple_ips_json",@"contentMode":@"allowlisted_summary",
        @"ownership":@"filename_and_report_metadata_claim",@"identityVerified":@NO,@"rawContentOmitted":@YES} mutableCopy];
    NSDictionary *exception=report[@"exception"];
    if([exception isKindOfClass:[NSDictionary class]]){
        NSSet *types=[NSSet setWithArray:@[@"EXC_BAD_ACCESS",@"EXC_BAD_INSTRUCTION",@"EXC_ARITHMETIC",@"EXC_EMULATION",@"EXC_SOFTWARE",
            @"EXC_BREAKPOINT",@"EXC_CRASH",@"EXC_RESOURCE",@"EXC_GUARD",@"EXC_CORPSE_NOTIFY"]];
        NSSet *signals=[NSSet setWithArray:@[@"SIGABRT",@"SIGSEGV",@"SIGBUS",@"SIGILL",@"SIGFPE",@"SIGTRAP",@"SIGKILL",@"SIGTERM"]];
        if([exception[@"type"] isKindOfClass:[NSString class]]&&[types containsObject:exception[@"type"]])summary[@"exceptionType"]=exception[@"type"];
        if([exception[@"signal"] isKindOfClass:[NSString class]]&&[signals containsObject:exception[@"signal"]])summary[@"signal"]=exception[@"signal"];
    }
    NSDictionary *termination=report[@"termination"];
    if([termination isKindOfClass:[NSDictionary class]]){
        NSSet *names=[NSSet setWithArray:@[@"SIGNAL",@"CODESIGNING",@"FRONTBOARD",@"RUNNINGBOARD",@"JETSAM",@"LIBSYSTEM",@"DYLD"]];
        if([termination[@"namespace"] isKindOfClass:[NSString class]]&&[names containsObject:termination[@"namespace"]])summary[@"terminationNamespace"]=termination[@"namespace"];
        uint64_t n=0;if(TLinkDiagnosticLogInteger(termination[@"code"],0,UINT32_MAX,n))summary[@"terminationCode"]=@(n);
    }
    if([report[@"threads"] isKindOfClass:[NSArray class]])summary[@"threadCount"]=@([report[@"threads"] count]);
    uint64_t thread=0;if(TLinkDiagnosticLogInteger(report[@"faultingThread"],0,16384,thread))summary[@"faultingThread"]=@(thread);
    return [summary copy];
}
struct TLinkCrashRecord {
    __strong NSString *identifier=nil;
    std::string filename;
    struct stat file{},root{};
    uint64_t created=0;
};
struct TLinkCrashDirectory {
    DIR *value=nullptr;
    explicit TLinkCrashDirectory(int fd):value(::fdopendir(fd)){if(!value)::close(fd);}
    ~TLinkCrashDirectory(){if(value)::closedir(value);}
    TLinkCrashDirectory(const TLinkCrashDirectory &)=delete;
};
static BOOL TLinkCrashRootStillMatches(const struct stat &expected){
    TLinkDiagnosticCrash::File root(TLinkDiagnosticCrash::directory(TLinkCrashRoot()));struct stat now{};
    return root.get()>=0&&::fstat(root.get(),&now)==0&&TLinkDiagnosticCrash::sameDirectory(expected,now);
}
@interface TLinkDiagnosticCrashReports () {
    std::mutex _catalogMutex;
    std::vector<TLinkCrashRecord> _catalog;
}
@end
@implementation TLinkDiagnosticCrashReports
+ (instancetype)sharedReader{static TLinkDiagnosticCrashReports *reader;static dispatch_once_t once;dispatch_once(&once,^{reader=[self new];});return reader;}
+ (NSDictionary *)capabilities{return @{@"schema":@"diagnostic_crash_capabilities_v1",@"supported":@YES,@"runtime":@"ptios_control_app",
    @"source":@"mobile_crash_reporter",@"permission":@"checked_per_call_no_elevation",@"processes":@[@"StreamControl",@"streamd",@"TLinkTestHost"],
    @"inventorySchema":@"diagnostic_crash_inventory_v1",@"reportSchema":@"diagnostic_crash_report_v1",@"maxReports":@32,@"maxScanEntries":@512,
    @"maxInputBytes":@262144,@"maxReadBytes":@1048576,@"maxBytes":@32768,@"maxTimeoutMs":@2000,@"maxConcurrentRequests":@2,@"selectionTTLms":@60000,
    @"selectionScope":@"reader_instance_latest_successful_inventory",@"readOnly":@YES,@"collectorEnabled":@NO,
    @"formats":@[@"ips_json"],@"contentMode":@"allowlisted_summary",@"rawContentSupported":@NO,@"arbitraryPathSupported":@NO,
    @"remoteTransportSupported":@NO,@"systemWideSupported":@NO,@"redaction":@"allowlisted_crash_summary_v1"};}
- (NSDictionary *)inventoryWithOptions:(NSDictionary *)input{
    using namespace TLinkDiagnosticCrash;
    @try{try{@autoreleasepool{
        Options options;if(!TLinkCrashOptions(input,NO,options,nullptr))return TLinkCrashFailure(@"crash_invalid_options");
        auto parent=TLinkCurrentNativeBudget();auto budget=parent?std::make_shared<TLinkNativeBudget>(TLinkNativeDeadline(double(options.timeout)/1000),parent):
            std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(double(options.timeout)/1000),options.output);
        TLinkNativeBudgetScope scope(budget);if(NSString *stop=TLinkCrashStop())return TLinkCrashFailure(stop);
        Admission admission;if(!admission)return TLinkCrashFailure(@"crash_busy");
        File root(directory(TLinkCrashRoot()));const int openError=errno;struct stat rootInfo{};
        const BOOL absent=root.get()<0&&openError==ENOENT;
        if(root.get()<0&&!absent)return TLinkCrashFailure(openError==EACCES||openError==EPERM?@"crash_permission_denied":@"crash_source_unavailable");
        if(root.get()>=0&&::fstat(root.get(),&rootInfo)!=0)return TLinkCrashFailure(@"crash_source_unavailable");
        NSMutableArray *reports=[NSMutableArray array];std::vector<TLinkCrashRecord> catalog;catalog.reserve(options.reports);
        Work work;size_t rejected=0;BOOL truncated=NO;
        if(!absent){
            TLinkCrashDirectory scan(root.release());if(!scan.value)return TLinkCrashFailure(@"crash_source_unavailable");
            const int fd=::dirfd(scan.value);
            for(;;){@autoreleasepool{
                if(NSString *stop=TLinkCrashStop())return TLinkCrashFailure(stop);
                if(work.visited>=options.scan){truncated=YES;break;}
                errno=0;struct dirent *item=::readdir(scan.value);
                if(!item){if(errno)return TLinkCrashFailure(@"crash_source_unavailable");break;}
                work.visit(options.scan);
                const char *owned=process(item->d_name);if(!owned)continue;
                std::vector<uint8_t> bytes;struct stat observed{};
                const char *failure=read(fd,item->d_name,options.input,work,options.read,[]{return TLinkNativeStopped();},bytes,observed);
                if(failure){if(NSString *stop=TLinkCrashStop())return TLinkCrashFailure(stop);
                    ++rejected;if(std::strcmp(failure,"crash_read_budget")==0){truncated=YES;break;}continue;}
                NSDictionary *summary=TLinkCrashSummary(bytes,owned);if(!summary){++rejected;continue;}
                if(!identity(fd,item->d_name,observed))return TLinkCrashFailure(@"crash_report_changed");
                TLinkCrashRecord record;record.identifier=[NSUUID UUID].UUIDString;record.filename=item->d_name;
                record.file=observed;record.root=rootInfo;record.created=TLinkCrashNowMs();
                NSDictionary *row=@{@"reportId":record.identifier,@"process":[NSString stringWithUTF8String:owned],@"format":@"apple_ips_json",
                    @"fileBytes":[NSString stringWithFormat:@"%llu",(unsigned long long)observed.st_size],@"ownership":@"filename_and_report_metadata_claim"};
                NSData *json=[NSJSONSerialization dataWithJSONObject:reports options:0 error:nil];
                // Fixed row is <512 bytes; keep a 2048-byte result envelope.
                if(!json||json.length+512+2048>options.output){truncated=YES;break;}
                [reports addObject:row];catalog.push_back(std::move(record));
                if(catalog.size()>=options.reports){truncated=YES;break;}
            }}
            if(!TLinkCrashRootStillMatches(rootInfo))return TLinkCrashFailure(@"crash_source_changed");
        }
        NSDictionary *result=@{@"ok":@YES,@"schema":@"diagnostic_crash_inventory_v1",@"version":@1,@"status":@"partial",@"atomic":@NO,
            @"source":@"mobile_crash_reporter",@"availability":absent?@"absent":@"available",@"reports":[reports copy],
            @"truncated":@(truncated||rejected),@"visitedDirectoryEntries":@(work.visited),@"admittedInputBytes":@(work.bytes),@"rejectedCandidates":@(rejected),
            @"order":@"filesystem_scan_order",@"completeness":@"bounded_nonrecursive_scan",@"selectionTTLms":@60000,
            @"redaction":@"allowlisted_crash_summary_v1",@"observedMonoMs":@(TLinkCrashNowMs())};
        NSDictionary *finished=TLinkCrashFinish(result,options.output);if(![finished[@"ok"] boolValue])return finished;
        {std::lock_guard<std::mutex> lock(_catalogMutex);if(NSString *stop=TLinkCrashStop())return TLinkCrashFailure(stop);_catalog.swap(catalog);}
        return finished;
    }}catch(...){return TLinkCrashFailure(@"crash_failed");}}@catch(NSException *exception){(void)exception;return TLinkCrashFailure(@"crash_failed");}
}
- (NSDictionary *)readWithOptions:(NSDictionary *)input{
    using namespace TLinkDiagnosticCrash;
    @try{try{@autoreleasepool{
        Options options;NSString *identifier=nil;if(!TLinkCrashOptions(input,YES,options,&identifier))return TLinkCrashFailure(@"crash_invalid_options");
        auto parent=TLinkCurrentNativeBudget();auto budget=parent?std::make_shared<TLinkNativeBudget>(TLinkNativeDeadline(double(options.timeout)/1000),parent):
            std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(double(options.timeout)/1000),options.output);
        TLinkNativeBudgetScope scope(budget);if(NSString *stop=TLinkCrashStop())return TLinkCrashFailure(stop);
        Admission admission;if(!admission)return TLinkCrashFailure(@"crash_busy");
        TLinkCrashRecord selected;BOOL found=NO;
        {std::lock_guard<std::mutex> lock(_catalogMutex);for(const auto &record:_catalog)if([record.identifier isEqual:identifier]){
            if(!fresh(record.created,TLinkCrashNowMs()))return TLinkCrashFailure(@"crash_selection_expired");selected=record;found=YES;break;}}
        if(!found)return TLinkCrashFailure(@"crash_unknown_selection");
        File root(directory(TLinkCrashRoot()));struct stat rootInfo{};
        if(root.get()<0)return TLinkCrashFailure(errno==EACCES||errno==EPERM?@"crash_permission_denied":@"crash_source_unavailable");
        if(::fstat(root.get(),&rootInfo)!=0||!sameDirectory(selected.root,rootInfo))return TLinkCrashFailure(@"crash_source_changed");
        Work work;std::vector<uint8_t> bytes;struct stat observed{};
        const char *failure=read(root.get(),selected.filename.c_str(),MaxInput,work,MaxInput,[]{return TLinkNativeStopped();},bytes,observed,&selected.file);
        if(NSString *stop=TLinkCrashStop())return TLinkCrashFailure(stop);
        if(failure)return TLinkCrashFailure([NSString stringWithUTF8String:failure]);
        NSDictionary *summary=TLinkCrashSummary(bytes,process(selected.filename.c_str()));if(!summary)return TLinkCrashFailure(@"crash_invalid_report");
        NSDictionary *result=@{@"ok":@YES,@"schema":@"diagnostic_crash_report_v1",@"version":@1,@"status":@"partial",@"atomic":@NO,@"source":@"mobile_crash_reporter",
            @"reportId":identifier,@"report":summary,@"fileBytes":[NSString stringWithFormat:@"%llu",(unsigned long long)bytes.size()],
            @"redaction":@"allowlisted_crash_summary_v1",@"observedMonoMs":@(TLinkCrashNowMs())};
        NSDictionary *finished=TLinkCrashFinish(result,options.output);if(![finished[@"ok"] boolValue])return finished;
        if(!identity(root.get(),selected.filename.c_str(),selected.file)||!TLinkCrashRootStillMatches(selected.root))return TLinkCrashFailure(@"crash_report_changed");
        if(!fresh(selected.created,TLinkCrashNowMs()))return TLinkCrashFailure(@"crash_selection_expired");
        if(NSString *stop=TLinkCrashStop())return TLinkCrashFailure(stop);return finished;
    }}catch(...){return TLinkCrashFailure(@"crash_failed");}}@catch(NSException *exception){(void)exception;return TLinkCrashFailure(@"crash_failed");}
}
@end
