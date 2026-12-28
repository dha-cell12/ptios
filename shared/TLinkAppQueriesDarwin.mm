#include "TLinkAppQueriesDarwin.h"
#include "TLinkAppQueriesProfile.h"
#include "jsruntime/TLinkJSAppInfoDarwin.h"
#include "jsruntime/TLinkJSAppStateDarwin.h"
#include "jsruntime/TLinkJSAppListDarwin.h"
#import <objc/message.h>
#include <sys/sysctl.h>
#include <sys/proc.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <dlfcn.h>
#include <cerrno>
#include <cstring>

namespace TLinkAppQueriesDarwin {
namespace B=TLinkAppQueriesBackend;
namespace A=TLinkAppQueries;
namespace P=TLinkAppQueryProfile;
class FD {
    int value_;
public:
    explicit FD(int value):value_(value){}
    ~FD(){if(value_>=0)::close(value_);}
    int get()const{return value_;}
    FD(const FD &)=delete;FD &operator=(const FD &)=delete;
};
static bool text(id value,size_t cap,std::string &out){
    out.clear();if(![value isKindOfClass:NSString.class]||[value length]==0||[value length]>cap)return false;
    NSData *bytes=[value dataUsingEncoding:NSUTF8StringEncoding allowLossyConversion:NO];
    if(!bytes||bytes.length==0||bytes.length>cap||memchr(bytes.bytes,0,bytes.length))return false;
    out.assign(static_cast<const char *>(bytes.bytes),bytes.length);return true;
}
static B::FileStamp stamp(const struct stat &value){
    return {uint64_t(value.st_dev),uint64_t(value.st_ino),uint64_t(value.st_size),uint64_t(value.st_mtimespec.tv_sec),
        uint64_t(value.st_mtimespec.tv_nsec),uint64_t(value.st_ctimespec.tv_sec),uint64_t(value.st_ctimespec.tv_nsec)};
}
static bool noFlag(id value){return !value||([value isKindOfClass:NSNumber.class]&&[value isEqual:@NO]);}
bool ReadRegistration(NSString *bundleId,NSURL *bundleURL,B::Registration &out,const Stop &stop){
    @autoreleasepool{
    out={};if(!stop||stop())return false;
    std::string bid,path;
    if(!text(bundleId,A::MaxBundle,bid)||!A::bundle(bid)||![bundleURL isKindOfClass:NSURL.class]||!bundleURL.isFileURL||bundleURL.host.length||
        !text(bundleURL.path,A::MaxIdentity,path)||!B::appDirectory(path))return false;
    P::Span io(P::Stage::PlistIO);
    FD directory(::open(path.c_str(),O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC));
    if(directory.get()<0||stop())return false;
    struct stat dirBefore={},infoBefore={},dirAfter={},infoAfter={},namedInfo={},namedDirectory={};
    if(fstat(directory.get(),&dirBefore)!=0||!S_ISDIR(dirBefore.st_mode)||!stamp(dirBefore).valid())return false;
    FD file(::openat(directory.get(),"Info.plist",O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC));
    if(file.get()<0||stop()||fstat(file.get(),&infoBefore)!=0||!S_ISREG(infoBefore.st_mode)||infoBefore.st_nlink!=1||
        infoBefore.st_size<=0||uint64_t(infoBefore.st_size)>B::MaxInfoBytes)return false;
    // One bounded, owned buffer; avoid a second full copy for plist parsing.
    const size_t size=size_t(infoBefore.st_size);
    __attribute__((objc_precise_lifetime)) NSMutableData *data=[NSMutableData dataWithLength:size];
    if(!data||data.length!=size)return false;
    uint8_t *bytes=static_cast<uint8_t *>(data.mutableBytes);if(!bytes)return false;
    size_t total=0;
    for(unsigned calls=0;total<size&&calls<64;++calls){
        if(stop())return false;
        const ssize_t n=::read(file.get(),bytes+total,std::min(size_t(4096),size-total));
        if(n<0&&errno==EINTR)continue;if(n<=0||size_t(n)>size-total)return false;
        total+=size_t(n);P::add(P::Counter::PlistBytes,uint64_t(n));
    }
    if(total!=size||stop()||fstat(file.get(),&infoAfter)!=0||fstat(directory.get(),&dirAfter)!=0||
        fstatat(directory.get(),"Info.plist",&namedInfo,AT_SYMLINK_NOFOLLOW)!=0||lstat(path.c_str(),&namedDirectory)!=0||
        !S_ISREG(namedInfo.st_mode)||infoAfter.st_nlink!=1||namedInfo.st_nlink!=1||!S_ISDIR(namedDirectory.st_mode)||!B::equal(stamp(infoBefore),stamp(infoAfter))||
        !B::equal(stamp(infoBefore),stamp(namedInfo))||!B::equal(stamp(dirBefore),stamp(dirAfter))||!B::equal(stamp(dirBefore),stamp(namedDirectory)))return false;
    io.finish();P::Span parse(P::Stage::PlistParse);
    id info=[NSPropertyListSerialization propertyListWithData:data options:NSPropertyListImmutable format:nullptr error:nil];
    if(stop()||![info isKindOfClass:NSDictionary.class]||![info[@"CFBundlePackageType"] isEqual:@"APPL"]||
        info[@"NSExtension"]||info[@"XPCService"]||!noFlag(info[@"LSBackgroundOnly"])||!noFlag(info[@"LSUIElement"]))return false;
    std::string declared,executable;
    if(!text(info[@"CFBundleIdentifier"],A::MaxBundle,declared)||declared!=bid||!text(info[@"CFBundleExecutable"],A::MaxExecutable,executable)||!A::executable(executable))return false;
    id tags=info[@"SBAppTags"];
    if(tags){if(![tags isKindOfClass:NSArray.class]||[tags count]>32)return false;
        for(id tag in tags)if(![tag isKindOfClass:NSString.class]||[tag length]>64||[tag isEqual:@"hidden"])return false;}
    // Same owned/UI service exclusions already used by the app/AX backend.
    if([@[@"com.apple.assistivetouchd",@"com.apple.AccessibilityUIServer",@"com.apple.UIKitSystem",
        @"com.tlinkauto.streamcontrol.uiservice",@"com.tlinkauto.streamcontrol.TLinkUIService"] containsObject:bundleId])return false;
    out.bundleId=bid;out.directory=path;out.executableName=executable;out.primary=true;
    out.directoryStamp=stamp(dirBefore);out.infoStamp=stamp(infoBefore);return !stop()&&out.valid();
    }
}
static bool birth(int64_t pid,uint64_t &out){
    struct kinfo_proc process={};size_t bytes=sizeof(process);int mib[4]={CTL_KERN,KERN_PROC,KERN_PROC_PID,int(pid)};
    if(sysctl(mib,4,&process,&bytes,nullptr,0)!=0||bytes!=sizeof(process)||process.kp_proc.p_pid!=pid||process.kp_proc.p_stat==SZOMB)return false;
    const auto seconds=process.kp_proc.p_starttime.tv_sec;
    const auto micros=process.kp_proc.p_starttime.tv_usec;
    return B::birthToken(seconds,micros,out);
}
bool ReadProcess(int64_t pid,B::Process &out,const Stop &stop){
    out={};if(!stop||stop()||pid<=0||pid>INT32_MAX)return false;
    using Path=int(*)(int,void *,uint32_t);const auto path=reinterpret_cast<Path>(dlsym(RTLD_DEFAULT,"proc_pidpath"));
    uint64_t before=0,after=0;if(!path||!birth(pid,before)||stop())return false;
    char buffer[4096]={0};const int n=path(int(pid),buffer,sizeof(buffer));
    if(stop()||n<=0||size_t(n)>=sizeof(buffer)||!memchr(buffer,0,sizeof(buffer))||!birth(pid,after)||before!=after||stop())return false;
    const size_t length=strnlen(buffer,sizeof(buffer));if(!length||length>size_t(n)||length>=sizeof(buffer))return false;
    out.pid=pid;out.birth=before;out.path.assign(buffer,length);return out.valid();
}
bool ReadPIDs(std::vector<int64_t> &out,const Stop &stop){
    out.clear();if(!stop||stop())return false;
    int mib[4]={CTL_KERN,KERN_PROC,KERN_PROC_ALL,0};size_t bytes=0;
    if(sysctl(mib,4,nullptr,&bytes,nullptr,0)!=0||stop()||bytes%sizeof(struct kinfo_proc)||bytes/sizeof(struct kinfo_proc)>A::MaxCandidates)return false;
    if(!bytes)return true;
    std::vector<struct kinfo_proc> processes(bytes/sizeof(struct kinfo_proc));const size_t capacity=bytes;
    if(sysctl(mib,4,processes.data(),&bytes,nullptr,0)!=0||stop()||bytes>capacity||bytes%sizeof(struct kinfo_proc))return false;
    for(size_t i=0;i<bytes/sizeof(struct kinfo_proc);++i){if(stop())return false;const pid_t pid=processes[i].kp_proc.p_pid;if(pid>0)out.push_back(pid);}
    return true;
}
static bool objectMethod(id object,SEL selector,bool argument){
    if(!object||![object respondsToSelector:selector])return false;
    NSMethodSignature *signature=[object methodSignatureForSelector:selector];
    if(!signature||signature.numberOfArguments!=(argument?3u:2u))return false;
    const char *type=signature.methodReturnType;while(type&&*type&&strchr("rnNoORV",*type))++type;
    if(!type||*type!='@'||signature.methodReturnLength!=sizeof(id))return false;
    if(argument){type=[signature getArgumentTypeAtIndex:2];while(type&&*type&&strchr("rnNoORV",*type))++type;if(!type||*type!='@')return false;}
    return true;
}
static id object(id target,NSString *name){SEL selector=NSSelectorFromString(name);
    return objectMethod(target,selector,false)?((id(*)(id,SEL))objc_msgSend)(target,selector):nil;}
static id object(id target,NSString *name,id argument){SEL selector=NSSelectorFromString(name);
    return objectMethod(target,selector,true)?((id(*)(id,SEL,id))objc_msgSend)(target,selector,argument):nil;}
bool ReadProxyRegistration(id value,B::Registration &out,const Stop &stop){
    P::Span profile(P::Stage::RegistrationRead);
    out={};if(!stop||stop())return false;id bid=object(value,@"bundleIdentifier"),url=object(value,@"bundleURL");
    return !stop()&&ReadRegistration(bid,url,out,stop);
}
class Backend {
    __strong id workspace_=nil;Class workspaceClass_=Nil,proxy_=Nil;
    bool requireProcesses_=true;
public:
    Backend(Class workspace,Class proxy,bool requireProcesses=true):workspaceClass_(workspace),proxy_(proxy),requireProcesses_(requireProcesses){}
    A::Support registry(std::vector<B::Registration> &out,const Stop &stop){
        P::Span lookup(P::Stage::RegistryLookup);
        if(stop())return A::Support::Unavailable;
        // Existing app backend selectors only. Do not load a new framework,
        // query global URL registrations, or infer support from an empty list.
        if(!objectMethod(proxy_,NSSelectorFromString(@"applicationProxyForIdentifier:"),true)||
            (requireProcesses_&&!dlsym(RTLD_DEFAULT,"proc_pidpath")))return A::Support::Unsupported;
        if(!objectMethod(workspaceClass_,NSSelectorFromString(@"defaultWorkspace"),false))return A::Support::Unsupported;
        workspace_=object(workspaceClass_,@"defaultWorkspace");
        if(stop()||!workspace_)return A::Support::Unavailable;
        NSString *method=objectMethod(workspace_,NSSelectorFromString(@"allApplications"),false)?@"allApplications":@"allInstalledApplications";
        if(!objectMethod(workspace_,NSSelectorFromString(method),false))return A::Support::Unsupported;
        id applications=object(workspace_,method);
        if(stop()||![applications isKindOfClass:NSArray.class]||[applications count]>A::MaxCandidates)return A::Support::Unavailable;
        const size_t count=[applications count];P::add(P::Counter::RegistryCandidates,count);lookup.finish();
        if(out.empty())out.reserve(count);
        for(id candidate in applications){@autoreleasepool{if(stop())return A::Support::Unavailable;
            B::Registration entry;if(ReadProxyRegistration(candidate,entry,stop)){
                out.push_back(std::move(entry));P::add(P::Counter::RegistryAccepted);
            }}}
        return A::Support::Reported;
    }
    bool pids(std::vector<int64_t> &out,const Stop &stop){return ReadPIDs(out,stop);}
    bool process(int64_t pid,B::Process &out,const Stop &stop){return ReadProcess(pid,out,stop);}
    bool registration(const std::string &bid,B::Registration &out,const Stop &stop){
        @autoreleasepool{
        if(stop())return false;NSString *identifier=[NSString stringWithUTF8String:bid.c_str()];
        id value=object(proxy_,@"applicationProxyForIdentifier:",identifier);
        return !stop()&&ReadProxyRegistration(value,out,stop)&&out.bundleId==bid;
        }
    }
};
void ReadRunningWithRegistryClasses(Class workspace,Class proxy,A::RunningObservation &out,const Stop &stop){Backend backend(workspace,proxy);B::collect(backend,out,stop);}
static void running(void *,A::RunningObservation &out,const Stop &stop){
    if(stop())return;ReadRunningWithRegistryClasses(NSClassFromString(@"LSApplicationWorkspace"),NSClassFromString(@"LSApplicationProxy"),out,stop);
}
}
TLinkAppQueryProvider TLinkDarwinAppQueryProvider(void){
    TLinkAppQueryProvider provider;provider.runningSupport=TLinkAppQueries::Support::Reported;provider.running=TLinkAppQueriesDarwin::running;
    // No existing trusted exact-scheme association provider has been bound.
    // A lookup must remain unsupported rather than launching an app to probe.
    return provider;
}

namespace TLinkJSSDK { namespace App { namespace Darwin {
static bool infoField(id proxy,NSString *selector,size_t limit,InfoField &out){
    out={};id value=TLinkAppQueriesDarwin::object(proxy,selector);
    if(!value)return true;
    if(![value isKindOfClass:NSString.class]||[value length]>limit)return false;
    NSData *bytes=[value dataUsingEncoding:NSUTF8StringEncoding allowLossyConversion:NO];
    if(!bytes||bytes.length>limit)return false;
    NSString *roundTrip=[[NSString alloc] initWithData:bytes encoding:NSUTF8StringEncoding];
    if(![roundTrip isEqual:value])return false;
    out.known=true;
    if(bytes.length)out.value.assign(static_cast<const char *>(bytes.bytes),bytes.length);
    return valid(out,limit);
}
static bool metadata(id proxy,const std::string &bundleId,Info &out,const std::function<bool()> &stop){
    out={};out.bundleId=bundleId;
    return !stop()&&infoField(proxy,@"localizedName",1024,out.name)&&!stop()&&
        infoField(proxy,@"shortVersionString",256,out.shortVersion)&&!stop()&&
        infoField(proxy,@"bundleVersion",256,out.bundleVersion)&&!stop();
}
Code readInfoWithProxyClass(Class proxyClass,const std::string &bundleId,Info &out,const std::function<bool()> &stop){
    @autoreleasepool {
    out={};
    if(!TLinkAppQueries::bundle(bundleId))return Code::InvalidArgument;
    if(!stop||stop())return Code::Cancelled;
    const auto reject=[&](Code code){return stop()?Code::Cancelled:code;};
    if(!TLinkAppQueriesDarwin::objectMethod(proxyClass,NSSelectorFromString(@"applicationProxyForIdentifier:"),true))return Code::Unsupported;
    NSString *identifier=[[NSString alloc] initWithBytes:bundleId.data() length:bundleId.size() encoding:NSASCIIStringEncoding];
    id beforeProxy=TLinkAppQueriesDarwin::object(proxyClass,@"applicationProxyForIdentifier:",identifier);
    if(stop())return Code::Cancelled;
    // A missing/filtered registration cannot establish that an app is absent.
    if(!beforeProxy)return reject(Code::BackendUnavailable);
    TLinkAppQueriesBackend::Registration before,after;
    if(!TLinkAppQueriesDarwin::ReadProxyRegistration(beforeProxy,before,stop)||before.bundleId!=bundleId)return reject(Code::BackendUnavailable);
    Info first,second;if(!metadata(beforeProxy,bundleId,first,stop))return reject(Code::BackendUnavailable);
    id afterProxy=TLinkAppQueriesDarwin::object(proxyClass,@"applicationProxyForIdentifier:",identifier);
    if(stop())return Code::Cancelled;
    if(!afterProxy||!TLinkAppQueriesDarwin::ReadProxyRegistration(afterProxy,after,stop)||
        !TLinkAppQueriesBackend::sameRegistration(before,after))return reject(Code::ContextChanged);
    if(!metadata(afterProxy,bundleId,second,stop))return reject(Code::BackendUnavailable);
    if(!equal(first,second))return Code::ContextChanged;
    if(stop())return Code::Cancelled;
    out=std::move(first);return Code::OK;
    }
}
Code readInfo(const std::string &bundleId,Info &out,const std::function<bool()> &stop){
    return readInfoWithProxyClass(NSClassFromString(@"LSApplicationProxy"),bundleId,out,stop);
}
class StateBackend {
    Class proxy_;
    StatePIDReader pids_;
    StateProcessReader process_;
public:
    StateBackend(Class proxy,StatePIDReader pids,StateProcessReader process):proxy_(proxy),pids_(pids),process_(process){}
    TLinkAppQueries::Support registration(const std::string &bundleId,TLinkAppQueriesBackend::Registration &out,const std::function<bool()> &stop){
        using S=TLinkAppQueries::Support;
        if(stop())return S::Unavailable;
        if(!TLinkAppQueriesDarwin::objectMethod(proxy_,NSSelectorFromString(@"applicationProxyForIdentifier:"),true))return S::Unsupported;
        NSString *identifier=[[NSString alloc] initWithBytes:bundleId.data() length:bundleId.size() encoding:NSASCIIStringEncoding];
        id value=TLinkAppQueriesDarwin::object(proxy_,@"applicationProxyForIdentifier:",identifier);
        return !stop()&&value&&TLinkAppQueriesDarwin::ReadProxyRegistration(value,out,stop)&&out.bundleId==bundleId?S::Reported:S::Unavailable;
    }
    bool pids(std::vector<int64_t> &out,const std::function<bool()> &stop){return pids_(out,stop);}
    bool process(int64_t pid,TLinkAppQueriesBackend::Process &out,const std::function<bool()> &stop){return process_(pid,out,stop);}
};
Code supportWithClasses(Operation operation,Class proxy,Class workspace,bool processPathAvailable){
    // Selector metadata only: no workspace/proxy factory or process query runs.
    if(!TLinkAppQueriesDarwin::objectMethod(proxy,NSSelectorFromString(@"applicationProxyForIdentifier:"),true)||
        ![proxy instancesRespondToSelector:NSSelectorFromString(@"bundleIdentifier")]||
        ![proxy instancesRespondToSelector:NSSelectorFromString(@"bundleURL")])return Code::Unsupported;
    if(operation==Operation::AppInfo)return Code::OK;
    if(operation==Operation::AppState)return processPathAvailable?Code::OK:Code::Unsupported;
    if((operation!=Operation::AppRunning&&operation!=Operation::AppList)||(operation==Operation::AppRunning&&!processPathAvailable)||
        !TLinkAppQueriesDarwin::objectMethod(workspace,NSSelectorFromString(@"defaultWorkspace"),false))return Code::Unsupported;
    return [workspace instancesRespondToSelector:NSSelectorFromString(@"allApplications")]||
        [workspace instancesRespondToSelector:NSSelectorFromString(@"allInstalledApplications")]?Code::OK:Code::Unsupported;
}
Code support(Operation operation){
    return supportWithClasses(operation,NSClassFromString(@"LSApplicationProxy"),NSClassFromString(@"LSApplicationWorkspace"),
        dlsym(RTLD_DEFAULT,"proc_pidpath")!=nullptr);
}
Code readStateWithProxyClass(Class proxy,const std::string &bundleId,State &out,const std::function<bool()> &stop,
    StatePIDReader pids,StateProcessReader process){
    @autoreleasepool {
        out={};if(!TLinkAppQueries::bundle(bundleId))return Code::InvalidArgument;
        if(!stop||stop())return Code::Cancelled;
        if(!pids||!process)return Code::BackendUnavailable;
        StateBackend backend(proxy,pids,process);
        switch(observeState(backend,bundleId,out,stop)){
            case StateOutcome::Observed:case StateOutcome::Unobserved:return Code::OK;
            case StateOutcome::Invalid:return Code::InvalidArgument;case StateOutcome::Unsupported:return Code::Unsupported;
            case StateOutcome::Unavailable:return Code::BackendUnavailable;case StateOutcome::Changed:return Code::ContextChanged;
            case StateOutcome::Stopped:return Code::Cancelled;
        }return Code::BackendUnavailable;
    }
}
Code readState(const std::string &bundleId,State &out,const std::function<bool()> &stop){
    return readStateWithProxyClass(NSClassFromString(@"LSApplicationProxy"),bundleId,out,stop,
        TLinkAppQueriesDarwin::ReadPIDs,TLinkAppQueriesDarwin::ReadProcess);
}
Code readListWithClasses(Class workspace,Class proxy,size_t limit,Catalog &out,const std::function<bool()> &stop){
    @autoreleasepool {
        out={};if(limit<1||limit>TLinkAppQueries::MaxItems)return Code::InvalidArgument;
        if(!stop||stop())return Code::Cancelled;
        TLinkAppQueriesDarwin::Backend backend(workspace,proxy,false);
        switch(observeCatalog(backend,limit,out,stop)){
            case CatalogOutcome::Reported:return Code::OK;case CatalogOutcome::Invalid:return Code::InvalidArgument;
            case CatalogOutcome::Unsupported:return Code::Unsupported;case CatalogOutcome::Unavailable:return Code::BackendUnavailable;
            case CatalogOutcome::Changed:return Code::ContextChanged;case CatalogOutcome::Stopped:return Code::Cancelled;
        }return Code::BackendUnavailable;
    }
}
Code readList(size_t limit,Catalog &out,const std::function<bool()> &stop){
    return readListWithClasses(NSClassFromString(@"LSApplicationWorkspace"),NSClassFromString(@"LSApplicationProxy"),limit,out,stop);
}
}}}
