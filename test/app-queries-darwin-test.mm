#include "../shared/TLinkAppQueriesDarwin.h"
#include "../shared/TLinkAppQueriesProfile.h"
#include <cassert>
#include <cstdio>
#include <stdexcept>
#include <fcntl.h>
#include <unistd.h>
namespace A=TLinkAppQueries;
namespace B=TLinkAppQueriesBackend;
namespace D=TLinkAppQueriesDarwin;
static NSURL *fixtureURL;
static NSString *fixtureExecutable;
static unsigned workspaceMode=0,workspaceCalls=0;
static bool live(){return false;}
@interface TLinkFixtureQueryProxy:NSObject
+ (id)applicationProxyForIdentifier:(NSString *)identifier;
- (NSString *)bundleIdentifier;
- (NSURL *)bundleURL;
@end
@implementation TLinkFixtureQueryProxy
+ (id)applicationProxyForIdentifier:(NSString *)identifier{return [identifier isEqual:@"test.fixture"]?[TLinkFixtureQueryProxy new]:nil;}
- (NSString *)bundleIdentifier{return @"test.fixture";}
- (NSURL *)bundleURL{return fixtureURL;}
@end
@interface TLinkFixtureQueryWorkspace:NSObject
+ (id)defaultWorkspace;
- (id)allApplications;
@end
@implementation TLinkFixtureQueryWorkspace
+ (id)defaultWorkspace{++workspaceCalls;return workspaceMode==1?nil:[TLinkFixtureQueryWorkspace new];}
- (id)allApplications{return workspaceMode==2?(id)@1:@[];}
@end
@interface TLinkFixtureWrongQueryProxy:NSObject
- (NSUInteger)bundleIdentifier;
- (NSURL *)bundleURL;
@end
@implementation TLinkFixtureWrongQueryProxy
- (NSUInteger)bundleIdentifier{return 42;}
- (NSURL *)bundleURL{return fixtureURL;}
@end
static NSDictionary *info(){return @{@"CFBundleIdentifier":@"test.fixture",@"CFBundleExecutable":fixtureExecutable,@"CFBundlePackageType":@"APPL"};}
static NSURL *infoURL(){return [fixtureURL URLByAppendingPathComponent:@"Info.plist"];}
static void write(id dictionary){
    NSData *data=[NSPropertyListSerialization dataWithPropertyList:dictionary format:NSPropertyListBinaryFormat_v1_0 options:0 error:nil];
    assert(data&&[data writeToURL:infoURL() options:NSDataWritingAtomic error:nil]);
}
static unsigned descriptors(){unsigned count=0;for(int fd=0;fd<256;++fd)if(fcntl(fd,F_GETFD)!=-1)++count;return count;}
class LocalBackend {
public:
    A::Support registry(std::vector<B::Registration> &out,const D::Stop &stop){B::Registration r;
        if(!D::ReadRegistration(@"test.fixture",fixtureURL,r,stop))return A::Support::Unavailable;out.push_back(r);return A::Support::Reported;}
    bool pids(std::vector<int64_t> &out,const D::Stop &stop){if(stop())return false;out={getpid()};return true;}
    bool process(int64_t pid,B::Process &out,const D::Stop &stop){return D::ReadProcess(pid,out,stop);}
    bool registration(const std::string &bid,B::Registration &out,const D::Stop &stop){assert(bid=="test.fixture");return D::ReadRegistration(@"test.fixture",fixtureURL,out,stop);}
};
static void current(void *,A::RunningObservation &out,const D::Stop &stop){LocalBackend b;B::collect(b,out,stop);}
static void registry(void *,A::RunningObservation &out,const D::Stop &stop){D::ReadRunningWithRegistryClasses(TLinkFixtureQueryWorkspace.class,TLinkFixtureQueryProxy.class,out,stop);}
static NSDictionary *invoke(TLinkAppQueryProvider provider,NSDictionary *request){
    auto parent=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(5),65536);NSDictionary *reply;
    {TLinkNativeBudgetScope scope(parent);reply=TLinkRunAppQuery(request,provider,live);assert(TLinkCurrentNativeBudget()==parent);}
    assert(!TLinkCurrentNativeBudget()&&!A::pending());return reply;
}
int main(){@autoreleasepool{
    // The checker builds this executable only in its own temp Fixture.app.
    // All fixture writes stay there; no installed app is read or changed.
    B::Process self;assert(D::ReadProcess(getpid(),self,live)&&self.birth);
    NSString *path=[NSString stringWithUTF8String:self.path.c_str()];
    NSString *directory=path.stringByDeletingLastPathComponent;
    assert([directory.lastPathComponent isEqual:@"Fixture.app"]&&[directory.stringByDeletingLastPathComponent.lastPathComponent hasPrefix:@"tlink-app-query-"]);
    fixtureURL=[NSURL fileURLWithPath:directory isDirectory:YES];fixtureExecutable=path.lastPathComponent;write(info());
    B::Registration original;assert(D::ReadRegistration(@"test.fixture",fixtureURL,original,live)&&original.valid());
    assert(original.executablePath()==self.path);
    B::Registration next;
    {
        namespace P=TLinkAppQueryProfile;
        P::Scope profile;
        assert(D::ReadProxyRegistration([TLinkFixtureQueryProxy new],next,live));
        const auto data=profile.finish();
        assert(B::sameRegistration(original,next)&&!P::active());
        assert(data.stages[static_cast<size_t>(P::Stage::RegistrationRead)].calls==1&&
            data.stages[static_cast<size_t>(P::Stage::PlistIO)].calls==1&&data.stages[static_cast<size_t>(P::Stage::PlistParse)].calls==1&&
            data.counters[static_cast<size_t>(P::Counter::PlistBytes)]==original.infoStamp.size);
    }
    assert(!D::ReadProxyRegistration([TLinkFixtureWrongQueryProxy new],next,live)&&!D::ReadProxyRegistration([NSObject new],next,live));
    assert(!D::ReadRegistration(@"test.other",fixtureURL,next,live));
    assert(!D::ReadRegistration(@"test.fixture",[NSURL URLWithString:@"https://invalid.test/Fixture.app"],next,live));
    assert(!D::ReadRegistration(@"test.fixture",fixtureURL,next,[]{return true;}));
    for(NSString *key in @[@"NSExtension",@"XPCService",@"LSBackgroundOnly",@"LSUIElement"]){
        NSMutableDictionary *changed=[info() mutableCopy];changed[key]=@YES;write(changed);assert(!D::ReadRegistration(@"test.fixture",fixtureURL,next,live));
    }
    {NSMutableDictionary *changed=[info() mutableCopy];changed[@"SBAppTags"]=@[@"hidden"];write(changed);assert(!D::ReadRegistration(@"test.fixture",fixtureURL,next,live));}
    {NSMutableDictionary *changed=[info() mutableCopy];changed[@"CFBundlePackageType"]=@"XPC!";write(changed);assert(!D::ReadRegistration(@"test.fixture",fixtureURL,next,live));}
    {NSMutableData *large=[NSMutableData dataWithLength:B::MaxInfoBytes+1];assert([large writeToURL:infoURL() atomically:YES]);assert(!D::ReadRegistration(@"test.fixture",fixtureURL,next,live));}
    assert([[@"malformed" dataUsingEncoding:NSUTF8StringEncoding] writeToURL:infoURL() atomically:YES]);assert(!D::ReadRegistration(@"test.fixture",fixtureURL,next,live));
    write(info());NSString *alias=[directory stringByAppendingPathComponent:@"hardlink.plist"];
    assert(::link(infoURL().fileSystemRepresentation,alias.fileSystemRepresentation)==0);
    assert(!D::ReadRegistration(@"test.fixture",fixtureURL,next,live));assert(::unlink(alias.fileSystemRepresentation)==0);
    NSString *target=[directory stringByAppendingPathComponent:@"target.plist"];
    assert([NSFileManager.defaultManager moveItemAtURL:infoURL() toURL:[NSURL fileURLWithPath:target] error:nil]);
    assert(::symlink(target.fileSystemRepresentation,infoURL().fileSystemRepresentation)==0);
    assert(!D::ReadRegistration(@"test.fixture",fixtureURL,next,live));assert(::unlink(infoURL().fileSystemRepresentation)==0);
    assert([NSFileManager.defaultManager moveItemAtURL:[NSURL fileURLWithPath:target] toURL:infoURL() error:nil]);
    write(info());assert(D::ReadRegistration(@"test.fixture",fixtureURL,next,live)&&!B::sameRegistration(original,next));
    const unsigned baseline=descriptors();
    for(unsigned threshold=1;threshold<16;++threshold){unsigned checks=0;(void)D::ReadRegistration(@"test.fixture",fixtureURL,next,[&]{return ++checks>=threshold;});assert(descriptors()==baseline);}
    for(unsigned threshold=2;threshold<=5;++threshold){unsigned checks=0;bool threw=false;
        try{(void)D::ReadRegistration(@"test.fixture",fixtureURL,next,[&]{if(++checks==threshold)throw std::runtime_error("fixture stop");return false;});}catch(const std::runtime_error &){threw=true;}
        assert(threw&&descriptors()==baseline);
    }
    {unsigned checks=0;bool threw=false;@try{(void)D::ReadRegistration(@"test.fixture",fixtureURL,next,[&]{if(++checks==3)[NSException raise:@"fixture" format:@"stop"];return false;});}
        @catch(NSException *exception){(void)exception;threw=true;}assert(threw&&descriptors()==baseline);}
    assert(!D::ReadProcess(0,self,live)&&!D::ReadProcess(INT64_MAX,self,live));
    std::vector<int64_t> pids;const bool sampled=D::ReadPIDs(pids,live);assert(pids.size()<=A::MaxCandidates);
    if(!sampled)puts("A2b1 live all-PID sample unavailable/capped; no complete inventory inferred.");
    TLinkAppQueryProvider local;local.runningSupport=A::Support::Reported;local.running=current;
    NSDictionary *reply=invoke(local,@{@"operation":@"running"});assert([reply[@"ok"] boolValue]);NSDictionary *query=reply[@"query"];
    assert([query[@"status"] isEqual:@"partial"]&&[query[@"items"] count]==1&&[query[@"items"][0][@"pid"] intValue]==getpid()&&[query[@"items"][0][@"state"] isEqual:@"unknown"]);
    assert(![query[@"complete"] boolValue]&&![query[@"verified"] boolValue]&&![query[@"deviceQualified"] boolValue]);
    NSData *json=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];NSString *serialized=[[NSString alloc] initWithData:json encoding:NSUTF8StringEncoding];assert(![serialized containsString:directory]);
    // The actual factory's discovery/unsupported paths use existing selector
    // names against controlled registry objects, without querying real apps.
    workspaceCalls=0;auto productionProvider=TLinkDarwinAppQueryProvider();assert(!workspaceCalls);
    TLinkAppQueryProvider controlled=productionProvider;controlled.running=registry;
    reply=invoke(controlled,@{@"operation":@"running"});assert([reply[@"ok"] boolValue]&&[reply[@"query"][@"status"] isEqual:@"partial"]&&[reply[@"query"][@"items"] count]==0);
    workspaceMode=1;reply=invoke(controlled,@{@"operation":@"running"});assert([reply[@"query"][@"status"] isEqual:@"unavailable"]);
    workspaceMode=2;reply=invoke(controlled,@{@"operation":@"running"});assert([reply[@"query"][@"status"] isEqual:@"unavailable"]);
    {A::RunningObservation missing;D::ReadRunningWithRegistryClasses(Nil,TLinkFixtureQueryProxy.class,missing,live);assert(missing.support==A::Support::Unsupported);}
    const unsigned calls=workspaceCalls;reply=invoke(productionProvider,@{@"operation":@"urlHandler",@"url":@"demo:private"});
    assert(workspaceCalls==calls&&[reply[@"query"][@"status"] isEqual:@"unsupported"]&&reply[@"query"][@"canHandle"]==NSNull.null);
    puts("A2b1 Darwin fixture passed: exact reader/join/native boundary with real self-process identity and temp app metadata; bounded fixed Info.plist, links/size/helper/generation refusal, descriptor unwind, controlled registry discovery and unsupported handler. Installed-app inventory/Root/TrollStore/device qualification NOT established.");
}}
