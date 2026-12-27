#import <Foundation/Foundation.h>
#import <JavaScriptCore/JavaScriptCore.h>
#import "../shared/jsruntime/TLinkJSSDKBootstrap.h"
#include "../tlinkauto-jsd/TLinkJSHelperV2QualificationNative.h"
#include <cassert>
#include <iostream>

using namespace TLinkJSSDK::HelperQualification;
namespace N=TLinkJSSDK::HelperQualification::Native;
static NSString *const Helper=@"01234567-89AB-CDEF-AB12-3456789ABCDE";
static NSString *const Session=@"12345678-89AB-CDEF-AB12-3456789ABCDE";
static NSString *const Run=@"23456789-89AB-CDEF-AB12-3456789ABCDE";
static NSString *const Date=@"[2026-12-27 10:00:00 +0000]";

static NSDictionary *status(NSString *state,BOOL worker,NSString *log,NSString *run=Run,BOOL rpc=NO){
    return @{@"state":state,@"sessionSnapshotContract":@"lifecycle_rpc_owner_v1",@"sessionWorkerActive":@(worker),
        @"pendingNativeRPC":@(rpc),@"licenseHeartbeatActive":@NO,@"activeSessionId":Session,@"runId":run,
        @"exitReason":[state isEqual:@"completed"]?@"normal":@"",@"lastError":@"",@"rpcCount":@0,@"rpcFailedCount":@0,
        @"blockedRpcCount":@0,@"openFileHandles":@0,@"licenseRevocationCount":@3,@"consoleLogPath":log?:@""};
}
static NSDictionary *reply(NSString *command,NSDictionary *payload,NSString *session,NSString *helper=Helper){
    return @{@"ok":@YES,@"response":[TLinkJSHelperProtocol envelopeWithCommand:command helperInstanceId:helper
        sessionId:session requestId:Run payload:payload]};
}
static NSString *summary(){
    NSDictionary *s=@{@"runId":Run,@"state":@"completed",@"exitReason":@"normal",@"lastError":@"",
        @"rpcCount":@0,@"rpcFailedCount":@0,@"blockedRpcCount":@0};
    return [[NSString alloc] initWithData:[NSJSONSerialization dataWithJSONObject:s options:0 error:nullptr] encoding:NSUTF8StringEncoding];
}
static void writeLog(NSString *bundle,NSString *body){
    NSFileManager *fm=[NSFileManager defaultManager];
    NSString *logs=[bundle stringByAppendingPathComponent:@"_logs"];
    if(![fm fileExistsAtPath:logs])assert([fm createDirectoryAtPath:logs withIntermediateDirectories:NO attributes:nil error:nullptr]);
    assert(chmod(logs.fileSystemRepresentation,0700)==0);
    for(NSString *leaf in @[[Run stringByAppendingString:@"-helper.log"],@"latest-helper.log"]){
        NSString *p=[logs stringByAppendingPathComponent:leaf];
        assert([body writeToFile:p atomically:YES encoding:NSUTF8StringEncoding error:nullptr]);
        assert(chmod(p.fileSystemRepresentation,0600)==0);
    }
}
static NSString *exactLog(NSString *name){
    return [NSString stringWithFormat:@"%@ helper run %@ started\n%@[%@][log] %@\n%@[%@][summary] %@\n",
        Date,Run,Date,Run,N::ns(marker(N::text(name),N::text(Run))),Date,Run,summary()];
}
static void assertActualExample(const std::string &root,const std::string &name,N::CaseFiles &files){
    NSError *error=nil;
    TLinkJSManifest *bundle=[TLinkJSManifest openBundle:files.bundlePath() underRoot:N::ns(root) error:&error];
    assert(bundle&&[bundle.manifest isEqual:files.manifest()]);
    JSContext *ctx=[JSContext new];
    NSMutableString *log=[NSMutableString stringWithFormat:@"%@ helper run %@ started\n",Date,Run];
    BOOL ok=TLinkJSSDKRunWithTouch(ctx,bundle,@"rootfull",@"helper",Run,^NSString *{return nil;},
        ^(NSString *level,NSString *message){[log appendFormat:@"%@[%@][%@] %@\n",Date,Run,level,message];},
        ^BOOL{return YES;},TLinkJSSDK::Touch::DriverPtr{});
    if(!ok)std::cerr<<"Example "<<name<<" failed: "<<N::text([ctx.exception toString],4096)<<"\\n";
    assert(ok&&!ctx.exception);
    [log appendFormat:@"%@[%@][summary] %@\n",Date,Run,summary()];
    std::string parsed;
    assert(logEvidence(name,N::text(Run),N::text(log,MaxLogBytes),parsed));
    assert(N::summaryMatches({N::text(Helper),N::text(Session),N::text(Run)},parsed)&&files.verify());
}
static void simulatedClientCases(N::CaseFiles &files){
    NSString *logPath=[files.bundlePath() stringByAppendingPathComponent:[@"_logs/" stringByAppendingString:[Run stringByAppendingString:@"-helper.log"]]];
    writeLog(files.bundlePath(),exactLog(@"Runtime"));
    unsigned starts=0,polls=0,stops=0;
    N::Request send=[&](NSString *command,NSDictionary *payload,NSString *session,NSString *helper,int timeout){
        assert([helper isEqual:Helper]&&timeout>0&&timeout<=RequestTimeoutMs);
        if([command isEqual:kTLinkJSHelperCmdStatus]&&!session)
            return reply(command,status(@"completed",NO,nil),nil);
        if([command isEqual:kTLinkJSHelperCmdStart]){
            ++starts;assert(!session&&payload.count==3&&!payload[@"startReceiptContract"]&&
                [payload[@"manifest"] isEqual:files.manifest()]&&[payload[@"bundlePath"] isEqual:files.bundlePath()]);
            return reply(command,status(@"starting",YES,nil),Session);
        }
        if([command isEqual:kTLinkJSHelperCmdStop]){++stops;assert([session isEqual:Session]);return reply(command,@{},session);}
        assert([command isEqual:kTLinkJSHelperCmdStatus]&&[session isEqual:Session]);++polls;
        return reply(command,status(@"completed",polls==1,logPath),Session);
    };
    NSDictionary *result=N::runCase("Runtime",files,Helper,send,2000);
    assert([result[@"ok"] isEqual:@YES]&&[result[@"apiVersion"] isEqual:@2]&&starts==1&&polls==2&&stops==0);
    // Missing a final exact marker or stale/foreign session/run is not PASS.
    writeLog(files.bundlePath(),[exactLog(@"Wait") copy]);starts=polls=0;
    result=N::runCase("Runtime",files,Helper,send,2000);
    assert([result[@"ok"] isEqual:@NO]&&starts==1&&polls==2&&stops==0);
    writeLog(files.bundlePath(),exactLog(@"Runtime"));
    N::Request stale=[&](NSString *c,NSDictionary *,NSString *session,NSString *,int){
        if([c isEqual:kTLinkJSHelperCmdStatus]&&!session)return reply(c,status(@"completed",NO,nil),nil);
        if([c isEqual:kTLinkJSHelperCmdStart])return reply(c,status(@"starting",YES,nil),Session);
        if([c isEqual:kTLinkJSHelperCmdStop]){++stops;return reply(c,@{},session);}
        return reply(c,status(@"completed",NO,logPath,Helper),Session);
    };
    assert([N::runCase("Runtime",files,Helper,stale,1000)[@"ok"] isEqual:@NO]&&stops==0);
    N::Request pending=[&](NSString *c,NSDictionary *,NSString *session,NSString *,int){
        if([c isEqual:kTLinkJSHelperCmdStatus]&&!session)return reply(c,status(@"completed",NO,nil),nil);
        if([c isEqual:kTLinkJSHelperCmdStart])return reply(c,status(@"starting",YES,nil),Session);
        if([c isEqual:kTLinkJSHelperCmdStop]){++stops;assert([session isEqual:Session]);return reply(c,@{},session);}
        return reply(c,status(@"running",YES,logPath,Run,YES),Session);
    };
    assert([N::runCase("Runtime",files,Helper,pending,1000)[@"ok"] isEqual:@NO]&&stops==1);
    N::Request lostStart=[&](NSString *c,NSDictionary *,NSString *session,NSString *,int){
        if([c isEqual:kTLinkJSHelperCmdStatus]&&!session)return reply(c,status(@"completed",NO,nil),nil);
        assert([c isEqual:kTLinkJSHelperCmdStart]);++starts;return N::failure(@"io_timeout");
    };
    starts=0;assert([N::runCase("Runtime",files,Helper,lostStart,1000)[@"ok"] isEqual:@NO]&&starts==1);
    // Ensure actual reply parser checks request, command, helper, session and strict scalar types.
    NSDictionary *wire=reply(kTLinkJSHelperCmdStatus,status(@"completed",NO,logPath),Session)[@"response"];
    assert(!N::replyError(wire,kTLinkJSHelperCmdStatus,Run,Session,Helper));
    assert(N::replyError(wire,kTLinkJSHelperCmdStatus,Helper,Session,Helper));
    assert(N::replyError(wire,kTLinkJSHelperCmdStart,Run,Session,Helper));
    assert(N::replyError(wire,kTLinkJSHelperCmdStatus,Run,Run,Helper));
    assert(N::replyError(wire,kTLinkJSHelperCmdStatus,Run,Session,Run));
    auto sample=N::snapshot(wire);assert(sample.parsed&&observe(sample.identity,sample,3)==Decision::Completed);
    NSMutableDictionary *malformed=[status(@"completed",NO,logPath) mutableCopy];malformed[@"sessionWorkerActive"]=@0;
    assert(!N::snapshot(reply(kTLinkJSHelperCmdStatus,malformed,Session)[@"response"]).parsed);
    malformed=[status(@"completed",NO,logPath) mutableCopy];malformed[@"blockedRpcCount"]=@"0";
    assert(!N::snapshot(reply(kTLinkJSHelperCmdStatus,malformed,Session)[@"response"]).parsed);
    std::string log;
    assert(!files.readLog(sample.identity,[files.bundlePath() stringByAppendingPathComponent:@"_logs/latest-helper.log"],log));
}
int main(int argc,char **argv){@autoreleasepool{
    assert(argc==2);
    char pattern[]="/private/tmp/ptios-sdk-v2-helper-XXXXXX";char *created=mkdtemp(pattern);assert(created);
    NSString *root=[NSString stringWithUTF8String:created];
    @try{
        NSFileManager *fm=[NSFileManager defaultManager];
        NSString *source=[NSString stringWithUTF8String:argv[1]],*suite=[root stringByAppendingPathComponent:@"SDK v2 Examples"];
        assert([fm createDirectoryAtPath:suite withIntermediateDirectories:NO attributes:nil error:nullptr]);
        assert(chmod(suite.fileSystemRepresentation,0700)==0);
        for(size_t i=0;i<CaseCount;++i){
            const std::string name=caseName(i);NSString *leaf=N::ns(name+".tl");
            NSString *target=[suite stringByAppendingPathComponent:leaf];
            assert([fm copyItemAtPath:[source stringByAppendingPathComponent:leaf] toPath:target error:nullptr]);
            assert(chmod(target.fileSystemRepresentation,0700)==0);
            for(NSString *directory in @[@"storage",@"lib"]){
                NSString *sub=[target stringByAppendingPathComponent:directory];
                if([fm fileExistsAtPath:sub])assert(chmod(sub.fileSystemRepresentation,0700)==0);
            }
            size_t rowCount=0;const auto *rows=TLinkJSSDK::ExamplesImport::rows(rowCount);
            const std::string prefix=name+".tl/";
            for(size_t j=0;j<rowCount;++j){const std::string path=rows[j].path;if(path.compare(0,prefix.size(),prefix)==0){
                NSString *file=[target stringByAppendingPathComponent:N::ns(path.substr(prefix.size()))];
                assert(chmod(file.fileSystemRepresentation,0600)==0);
            }}
            N::CaseFiles files;assert(files.open(N::text(root,4096),name,geteuid(),getegid(),false));
            assertActualExample(N::text(root,4096),name,files);
            if(name=="Runtime")simulatedClientCases(files);
        }
        // Tampering an actual canonical file or linking a log path is rejected.
        N::CaseFiles wrong;assert(!wrong.open(N::text(root,4096),"StorageCreate",geteuid(),getegid(),false));
        N::CaseFiles pinned;assert(pinned.open(N::text(root,4096),"StorageRead",geteuid(),getegid(),false));
        NSString *file=[pinned.bundlePath() stringByAppendingPathComponent:@"storage/message.txt"];
        assert([@"wrong" writeToFile:file atomically:YES encoding:NSUTF8StringEncoding error:nullptr]);assert(!pinned.verify());
        N::CaseFiles changed;assert(!changed.open(N::text(root,4096),"StorageRead",geteuid(),getegid(),false));
        NSString *name=[suite stringByAppendingPathComponent:@"Wait.tl"];NSString *log=[name stringByAppendingPathComponent:@"_logs"];
        assert(symlink(root.fileSystemRepresentation,log.fileSystemRepresentation)==0);
        N::CaseFiles linked;assert(!linked.open(N::text(root,4096),"Wait",geteuid(),getegid(),false));
        assert(unlink(log.fileSystemRepresentation)==0);
    }@finally{[[NSFileManager defaultManager] removeItemAtPath:root error:nullptr];}
    std::cout<<"SDK v2 five actual JSC/Foundation examples and strict helper CLI response/log/file fixtures PASS (no device/socket effects).\\n";
}}
