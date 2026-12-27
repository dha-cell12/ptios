#pragma once
#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#import <CommonCrypto/CommonDigest.h>
#import "../pccontrol/jsruntime/TLinkJSHelperProtocol.h"
#include "../shared/TLinkHelperRequestDeadline.h"
#include "../shared/TLinkHelperRPCIdentity.h"
#include "../shared/jsruntime/TLinkJSHelperV2Qualification.h"
#include "../shared/jsruntime/TLinkJSExamplesImportPOSIX.h"
#include <memory>

namespace TLinkJSSDK { namespace HelperQualification { namespace Native {
namespace P=TLinkJSSDK::ExamplesImport::POSIX;
namespace I=TLinkJSSDK::ExamplesImport;
using TLinkHelperIO::Deadline;
constexpr char ScriptsRoot[]="/private/var/mobile/Library/TLinkauto/scripts";
constexpr char SocketPath[]="/var/mobile/Library/TLinkauto/run/js-helper.sock";

inline std::string text(id value,size_t max=128){
    if(![value isKindOfClass:NSString.class]||[value length]>max)return {};
    NSData *bytes=[value dataUsingEncoding:NSUTF8StringEncoding];if(!bytes||bytes.length>max||!bytes.length)return {};
    return std::string(static_cast<const char *>(bytes.bytes),bytes.length);
}
inline NSString *ns(const std::string &s){return [[NSString alloc] initWithBytes:s.data() length:s.size() encoding:NSUTF8StringEncoding];}
inline bool boolean(id value,bool &out){
    if(![value isKindOfClass:NSNumber.class]||CFGetTypeID((__bridge CFTypeRef)value)!=CFBooleanGetTypeID())return false;
    out=[value boolValue];return true;
}
inline NSDictionary *failure(NSString *error){return @{@"ok":@NO,@"error":error?:@"qualification_failed"};}
inline NSDictionary *dict(id value){return [value isKindOfClass:NSDictionary.class]?value:nil;}
inline bool number(id value,uint64_t &out){return TLinkHelperWireTime(value,out);}
inline Snapshot snapshot(NSDictionary *reply){
    Snapshot result;
    NSDictionary *p=dict(reply[@"payload"]);
    result.identity={text(reply[@"helperInstanceId"]),text(p[@"activeSessionId"]),text(p[@"runId"])};
    result.state=text(p[@"state"]);result.exitReason=text(p[@"exitReason"]);result.lastError=text(p[@"lastError"],4096);
    result.parsed=result.identity.valid()&&[reply[@"sessionId"] isEqual:p[@"activeSessionId"]]&&
        [p[@"sessionSnapshotContract"] isEqual:@"lifecycle_rpc_owner_v1"]&&
        [p[@"state"] isKindOfClass:NSString.class]&&[p[@"exitReason"] isKindOfClass:NSString.class]&&
        [p[@"lastError"] isKindOfClass:NSString.class]&&[p[@"lastError"] length]<=4096&&
        ([p[@"lastError"] length]==0||!result.lastError.empty())&&
        boolean(p[@"sessionWorkerActive"],result.worker)&&boolean(p[@"pendingNativeRPC"],result.pending)&&
        boolean(p[@"licenseHeartbeatActive"],result.heartbeat)&&!p[@"nativeRPCRequest"]&&
        number(p[@"rpcCount"],result.rpc)&&number(p[@"rpcFailedCount"],result.rpcFailed)&&
        number(p[@"blockedRpcCount"],result.blocked)&&number(p[@"openFileHandles"],result.openHandles)&&
        number(p[@"licenseRevocationCount"],result.revocations);
    return result;
}
inline bool summaryMatches(const Identity &identity,const std::string &json){
    NSData *bytes=[NSData dataWithBytes:json.data() length:json.size()];
    NSDictionary *p=dict([NSJSONSerialization JSONObjectWithData:bytes options:0 error:nullptr]);
    uint64_t r=1,f=1,b=1;
    return p&&[p[@"runId"] isEqual:ns(identity.run)]&&[p[@"state"] isEqual:@"completed"]&&
        [p[@"exitReason"] isEqual:@"normal"]&&[p[@"lastError"] isEqual:@""]&&
        number(p[@"rpcCount"],r)&&number(p[@"rpcFailedCount"],f)&&number(p[@"blockedRpcCount"],b)&&!r&&!f&&!b;
}
inline NSString *replyError(NSDictionary *reply,NSString *command,NSString *requestId,NSString *session,NSString *helper){
    NSString *why=TLinkHelperRPCReplyError(reply,command,requestId,session,helper);
    if(why)return why;
    if(!uuid(text(reply[@"helperInstanceId"])))return @"invalid_helper_id";
    if(![reply[@"command"] isEqual:command]||reply[@"error"]||!dict(reply[@"payload"])){
        NSDictionary *error=dict(reply[@"error"]);return [error[@"message"] isKindOfClass:NSString.class]?error[@"message"]:@"invalid_response";
    }
    return nil;
}
// Separate strict request lane; old CLI remains byte-identical. No receipt or
// native RPC dispatch: this client is not a Root SpringBoard touch owner.
inline NSDictionary *request(NSString *command,NSDictionary *payload,NSString *session,NSString *helper,int timeoutMs){
    using namespace TLinkHelperIO;
    const uint64_t issued=nowMs();const Deadline deadline(issued,timeoutMs);
    if(!deadline.remaining(issued)||issued>MaxWireTime||deadline.end>MaxWireTime)return failure(@"invalid_deadline");
    NSString *requestId=[[NSUUID UUID] UUIDString];
    NSMutableDictionary *envelope=[[TLinkJSHelperProtocol envelopeWithCommand:command helperInstanceId:helper
        sessionId:session requestId:requestId payload:payload] mutableCopy];
    envelope[@"requestDeadline"]=TLinkHelperSenderDeadline(issued,deadline);
    NSData *bytes=[TLinkJSHelperProtocol serializeEnvelope:envelope error:nullptr];if(!bytes)return failure(@"serialize_failed");
    Socket socket(::socket(AF_UNIX,SOCK_STREAM,0));Result io=socket.prepare();
    if(io.ok())io=connectUnix(socket,SocketPath,deadline);
    if(io.ok())io=writeFrame(posixOps(),socket.fd(),static_cast<const uint8_t *>(bytes.bytes),bytes.length,deadline);
    std::vector<uint8_t> frame;FrameBoundary boundary;
    if(io.ok())io=readFrame(posixOps(),socket.fd(),frame,deadline,&boundary);
    if(!io.ok())return failure(TLinkHelperIOError(io));
    if(!boundary.newline||boundary.trailing)return failure(@"invalid_response_frame");
    NSDictionary *reply=[TLinkJSHelperProtocol deserializeEnvelope:[NSData dataWithBytes:frame.data() length:frame.size()] error:nullptr];
    NSString *error=replyError(reply,command,requestId,session,helper);if(error)return failure(error);
    return @{@"ok":@YES,@"response":reply};
}
using Request=std::function<NSDictionary *(NSString *,NSDictionary *,NSString *,NSString *,int)>;

inline bool shaMatches(const unsigned char *bytes,size_t length,const char *expected){
    if(!bytes||length==0||length>I::MaxFileBytes||!I::validDigest(expected))return false;
    unsigned char hash[CC_SHA256_DIGEST_LENGTH];if(!CC_SHA256(bytes,static_cast<CC_LONG>(length),hash))return false;
    constexpr char digits[]="0123456789abcdef";unsigned mismatch=0;
    for(size_t n=0;n<CC_SHA256_DIGEST_LENGTH;++n)mismatch|=static_cast<unsigned>(digits[hash[n]>>4]^expected[2*n])|
        static_cast<unsigned>(digits[hash[n]&15]^expected[2*n+1]);
    return mismatch==0;
}
inline bool allowedLogType(const struct stat &state,const struct stat &bundle,uid_t owner,gid_t group){
    return state.st_dev==bundle.st_dev&&(state.st_uid==0||state.st_uid==owner)&&
        !(state.st_mode&S_IWOTH)&&(!(state.st_mode&S_IWGRP)||state.st_gid==group);
}
inline bool sameDirectory(int parent,const std::string &name,const P::Dir &dir){
    struct stat actual{},entry{};
    return fstat(dir.fd.get(),&actual)==0&&P::directory(actual)&&P::same(actual,dir.state)&&
        P::named(parent,name,entry)&&P::directory(entry)&&P::same(actual,entry)&&
        actual.st_uid==dir.state.st_uid&&entry.st_uid==actual.st_uid&&actual.st_gid==dir.state.st_gid&&
        entry.st_gid==actual.st_gid&&actual.st_mode==dir.state.st_mode&&entry.st_mode==actual.st_mode;
}
// Bounded local lab pre/post snapshots of only the selected fixed inputs.
// Rejoins retained directories and files; not a claim of atomically pinning
// the other process's reads or resisting a hostile same-UID concurrent editor.
class CaseFiles {
    P::Chain scripts_;
    P::Dir suite_,bundle_;
    std::map<std::string,P::Dir> nested_;
    std::map<std::string,const I::Row *> expected_;
    std::map<std::string,struct stat> stamps_;
    std::map<std::string,std::set<std::string>> entries_;
    uid_t owner_=501;gid_t group_=501;
    std::string name_,path_;
    NSDictionary *__strong manifest_=nil;
    int parent(const std::string &directory)const{return directory.empty()?bundle_.fd.get():nested_.at(directory).fd.get();}
    bool canonicalDirectory(const P::Dir &dir)const{
        return dir.state.st_uid==owner_&&dir.state.st_dev==scripts_.leaf().st_dev&&!(dir.state.st_mode&(S_IWGRP|S_IWOTH));
    }
    bool safeLogs(bool required)const{
        struct stat st{};if(!P::named(bundle_.fd.get(),"_logs",st))return !required&&errno==ENOENT;
        P::Dir logs;if(!P::exactNamedDir(bundle_.fd.get(),"_logs",logs)||!allowedLogType(logs.state,bundle_.state,owner_,group_))return false;
        struct stat latest{};
        if(P::named(logs.fd.get(),"latest-helper.log",latest))
            return P::regular(latest)&&allowedLogType(latest,bundle_.state,owner_,group_);
        return !required&&errno==ENOENT;
    }
    bool names()const{
        for(const auto &d:entries_){
            std::set<std::string> actual;if(!P::list(parent(d.first),actual))return false;
            if(d.first.empty())actual.erase("_logs");
            if(actual!=d.second)return false;
        }
        return true;
    }
    bool dirs()const{
        if(!scripts_.verify({})||!sameDirectory(scripts_.fd(),I::DestinationName,suite_)||
            !sameDirectory(suite_.fd.get(),name_+".tl",bundle_))return false;
        for(const auto &d:nested_)if(!sameDirectory(bundle_.fd.get(),d.first,d.second))return false;
        return true;
    }
    bool readNamed(const std::string &path,const I::Row &row,struct stat &st,std::vector<unsigned char> *bytes=nullptr)const{
        const auto parts=P::split(path);P::Entry entry{&row,{}};
        const bool ok=P::readExact(parent(parts.first),parts.second,st,bundle_.state,entry,{},shaMatches,true);
        if(ok&&bytes)*bytes=std::move(entry.data);
        return ok;
    }
public:
    CaseFiles()=default;CaseFiles(const CaseFiles&)=delete;CaseFiles&operator=(const CaseFiles&)=delete;
    bool open(const std::string &root,const std::string &name,uid_t owner=501,gid_t group=501,bool requireManaged=true){
        if(!knownCase(name)||!I::validInventory()||!scripts_.open(root,{})||(requireManaged&&!scripts_.managed(owner,group)))return false;
        owner_=owner;group_=group;name_=name;path_=root+"/"+I::DestinationName+"/"+name+".tl";
        if(!P::exactNamedDir(scripts_.fd(),I::DestinationName,suite_)||!canonicalDirectory(suite_)||
            !P::exactNamedDir(suite_.fd.get(),name+".tl",bundle_)||!canonicalDirectory(bundle_))return false;
        const std::string prefix=name+".tl/";size_t count=0;const I::Row *rows=I::rows(count);
        entries_.emplace("",std::set<std::string>());
        for(size_t i=0;i<count;++i){
            const std::string path=rows[i].path;
            if(path.compare(0,prefix.size(),prefix)!=0)continue;
            const std::string relative=path.substr(prefix.size());const auto parts=P::split(relative);
            if(!P::cleanName(parts.second)||(!parts.first.empty()&&!P::cleanName(parts.first))||expected_.size()>=8)return false;
            if(!parts.first.empty()&&!nested_.count(parts.first)){
                P::Dir d;if(!P::exactNamedDir(bundle_.fd.get(),parts.first,d)||!canonicalDirectory(d))return false;
                nested_.emplace(parts.first,std::move(d));entries_[""].insert(parts.first);
            }
            expected_.emplace(relative,&rows[i]);entries_[parts.first].insert(parts.second);
        }
        if(!expected_.count("main.js")||!expected_.count("manifest.json")||!names()||!safeLogs(false))return false;
        for(const auto &f:expected_){
            struct stat st{};std::vector<unsigned char> bytes;
            if(!readNamed(f.first,*f.second,st,f.first=="manifest.json"?&bytes:nullptr))return false;
            stamps_.emplace(f.first,st);
            if(f.first=="manifest.json")manifest_=dict([NSJSONSerialization JSONObjectWithData:
                [NSData dataWithBytes:bytes.data() length:bytes.size()] options:0 error:nullptr]);
        }
        return manifest_&&[manifest_[@"apiVersion"] isEqual:@2]&&[manifest_[@"runtime"] isEqual:@"javascriptcore"]&&
            [manifest_[@"entry"] isEqual:@"main.js"]&&[manifest_[@"execution"] isEqual:@"auto"]&&
            [manifest_[@"profile"] isEqual:@"core"]&&[manifest_[@"coordinateSpace"] isEqual:@"native-pixels"]&&verify();
    }
    bool verify()const{
        if(!dirs()||!names()||!safeLogs(false))return false;
        for(const auto &f:expected_){struct stat current{};
            if(!readNamed(f.first,*f.second,current)||!P::stamp(stamps_.at(f.first),current))return false;}
        return dirs();
    }
    NSString *bundlePath()const{return ns(path_);}
    NSDictionary *manifest()const{return manifest_;}
    bool readLog(const Identity &identity,NSString *reported,std::string &log)const{
        if(!identity.valid()||!verify()||!safeLogs(true))return false;
        const std::string filename=identity.run+"-helper.log";
        if(![reported isEqual:ns(path_+"/_logs/"+filename)])return false;
        P::Dir logs;if(!P::exactNamedDir(bundle_.fd.get(),"_logs",logs)||!allowedLogType(logs.state,bundle_.state,owner_,group_))return false;
        struct stat initial{},opened{},after{},entry{};
        if(!P::named(logs.fd.get(),filename,initial)||!P::regular(initial)||!allowedLogType(initial,bundle_.state,owner_,group_)||
            initial.st_size<=0||static_cast<uint64_t>(initial.st_size)>MaxLogBytes)return false;
        P::FD fd(openat(logs.fd.get(),filename.c_str(),O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK));
        if(!fd||fstat(fd.get(),&opened)||!P::stamp(initial,opened))return false;
        std::string bytes(static_cast<size_t>(initial.st_size),'\0');size_t n=0;
        while(n<bytes.size()){
            const ssize_t count=read(fd.get(),&bytes[n],bytes.size()-n);
            if(count<0&&errno==EINTR)continue;
            if(count<=0)return false;
            n+=static_cast<size_t>(count);
        }
        if(fstat(fd.get(),&after)||!P::named(logs.fd.get(),filename,entry)||!P::stamp(opened,after)||
            !P::stamp(after,entry)||!sameDirectory(bundle_.fd.get(),"_logs",logs)||!verify())return false;
        log=std::move(bytes);return true;
    }
};
inline NSDictionary *runCase(const std::string &name,CaseFiles &files,NSString *helper,const Request &send,int timeoutMs=CaseTimeoutMs){
    if(!knownCase(name)||!uuid(text(helper))||!send||!files.verify())return failure(@"canonical_fixture_unavailable_or_changed");
    const uint64_t now=TLinkHelperIO::nowMs();const Deadline deadline(now,timeoutMs);
    auto remaining=[&](){return std::min(RequestTimeoutMs,deadline.remaining(TLinkHelperIO::nowMs()));};
    if(!remaining())return failure(@"case_timeout");
    // The license revocation counter is process-lifetime, unlike run RPC counters.
    // Snapshot the idle helper before admission and reject any change for this run.
    NSDictionary *idleReply=send(kTLinkJSHelperCmdStatus,@{},nil,helper,remaining());
    NSDictionary *idleEnvelope=dict(idleReply[@"response"]),*idle=dict(idleEnvelope[@"payload"]);
    bool active=true,pending=true;uint64_t revocationBaseline=0;
    if(![idleReply[@"ok"] isEqual:@YES]||![idleEnvelope[@"helperInstanceId"] isEqual:helper]||
        ![idle[@"sessionSnapshotContract"] isEqual:@"lifecycle_rpc_owner_v1"]||
        !boolean(idle[@"sessionWorkerActive"],active)||active||!boolean(idle[@"pendingNativeRPC"],pending)||pending||
        idle[@"nativeRPCRequest"]||!number(idle[@"licenseRevocationCount"],revocationBaseline)||!remaining())
        return failure(@"helper_busy_or_idle_snapshot_invalid");
    NSDictionary *payload=@{@"scriptPath":[files.bundlePath() stringByAppendingPathComponent:@"main.js"],
        @"bundlePath":files.bundlePath(),@"manifest":files.manifest()};
    // No startReceiptContract. Exact one start, never retry uncertain admission.
    NSDictionary *answer=send(kTLinkJSHelperCmdStart,payload,nil,helper,remaining());
    if(![answer[@"ok"] isEqual:@YES])return @{@"ok":@NO,@"error":answer[@"error"]?:@"start_failed",@"startRetried":@NO,@"startAcknowledged":@NO};
    NSDictionary *response=dict(answer[@"response"]);Snapshot s=snapshot(response);
    const Identity identity=s.identity;
    if(!identity.valid()||identity.helper!=text(helper)||![response[@"sessionId"] isEqual:ns(identity.session)])return failure(@"start_identity_mismatch");
    NSString *session=ns(identity.session);
    auto stopOwn=[&](){
        // One best-effort exact stop for an acknowledged owner; the server
        // rejects replacement sessions/instances. Never stop an unknown start.
        (void)send(kTLinkJSHelperCmdStop,@{},session,helper,RequestTimeoutMs);
    };
    for(;;){
        const Decision decision=observe(identity,s,revocationBaseline);
        if(decision==Decision::Completed){
            if(!deadline.remaining(TLinkHelperIO::nowMs()))return failure(@"case_timeout");
            std::string log,summary;
            if(!files.readLog(identity,dict(response[@"payload"])[@"consoleLogPath"],log)||
                !logEvidence(name,identity.run,log,summary)||!summaryMatches(identity,summary)||
                !deadline.remaining(TLinkHelperIO::nowMs()))return failure(@"run_evidence_invalid_or_changed");
            return @{@"ok":@YES,@"state":@"completed",@"apiVersion":@2,@"execution":@"helper",
                @"helperInstanceId":helper,@"sessionId":ns(identity.session),@"runId":ns(identity.run),
                @"runLogVerified":@YES,@"workerRetired":@YES,@"nativeRPCCount":@0};
        }
        if(decision==Decision::Rejected){
            if(s.identity.equals(identity)&&s.worker)stopOwn();
            return failure(@"run_state_or_identity_invalid");
        }
        if(!remaining()){stopOwn();return failure(@"case_timeout");}
        [NSThread sleepForTimeInterval:std::min(remaining(),50)/1000.0];
        if(!remaining()){stopOwn();return failure(@"case_timeout");}
        answer=send(kTLinkJSHelperCmdStatus,@{},session,helper,remaining());
        if(![answer[@"ok"] isEqual:@YES]){stopOwn();return failure(@"status_failed");}
        response=dict(answer[@"response"]);s=snapshot(response);
    }
}
inline NSDictionary *runSuite(unsigned repeat,const Request &send=request){
    if(!repeat||repeat>MaxRepeat||!send)return failure(@"invalid_repeat");
    std::vector<std::unique_ptr<CaseFiles>> cases;
    for(size_t i=0;i<CaseCount;++i){
        auto files=std::make_unique<CaseFiles>();
        if(!files->open(ScriptsRoot,caseName(i)))return @{@"ok":@NO,@"error":@"canonical_fixture_unavailable_or_changed",
            @"test":ns(caseName(i)),@"hint":@"Import current SDK v2 Examples into a fresh managed folder first. No scripts were started."};
        cases.push_back(std::move(files));
    }
    NSDictionary *handshake=send(kTLinkJSHelperCmdHandshake,@{},nil,nil,RequestTimeoutMs);
    NSDictionary *response=dict(handshake[@"response"]);NSString *helper=response[@"helperInstanceId"];
    NSDictionary *capabilities=dict(dict(response[@"payload"])[@"capabilities"]);
    if(![handshake[@"ok"] isEqual:@YES]||!uuid(text(helper))||![capabilities[@"sessionSnapshotContract"] isEqual:@"lifecycle_rpc_owner_v1"])
        return failure(@"helper_handshake_failed_or_incompatible");
    NSMutableArray *results=[NSMutableArray array];
    bool ok=true;NSUInteger passed=0;
    for(unsigned i=0;i<repeat&&ok;++i)for(size_t n=0;n<CaseCount;++n){
        @autoreleasepool {
            const std::string name=caseName(n);
            NSMutableDictionary *result=[runCase(name,*cases[n],helper,send) mutableCopy];
            result[@"test"]=ns(name);result[@"iteration"]=@(i+1);[results addObject:result];
            if(![result[@"ok"] isEqual:@YES]){ok=false;break;}
            ++passed;
        }
    }
    return @{@"ok":@(ok),@"suite":@"sdk-v2-readonly",@"repeat":@(repeat),@"planned":@(repeat*CaseCount),
        @"attempted":@(results.count),@"passed":@(passed),@"failed":@(results.count-passed),
        @"notRun":@(repeat*CaseCount-results.count),@"results":results,
        @"evidence":@"local_helper_runtime_smoke_not_device_qualification",@"fixtureInventorySHA256":ns(I::InventorySHA256),
        @"deviceQualified":@NO};
}
}}}
