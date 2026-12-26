#include "../shared/jsruntime/TLinkJSAppInfoDarwin.h"
#include "../shared/jsruntime/TLinkJSAppStateDarwin.h"
#include <cassert>
#include <cstdio>
using namespace TLinkJSSDK::App;
using TLinkJSSDK::Operation;
static NSURL *bundleURL;
static unsigned lookups=0,nameReads=0,mode=0;
static bool cancelled=false;
static unsigned stateMode=0,pidCalls=0,processCalls=0;
static NSDictionary *plist(){return @{@"CFBundleIdentifier":@"test.fixture",@"CFBundleExecutable":@"Fixture",@"CFBundlePackageType":@"APPL"};}
static void writePlist(NSDictionary *value){
    NSData *data=[NSPropertyListSerialization dataWithPropertyList:value format:NSPropertyListBinaryFormat_v1_0 options:0 error:nil];
    assert(data&&[data writeToURL:[bundleURL URLByAppendingPathComponent:@"Info.plist"] options:NSDataWritingAtomic error:nil]);
}
@interface SDKInfoFixtureProxy:NSObject
+ (id)applicationProxyForIdentifier:(NSString *)bundleId;
- (NSString *)bundleIdentifier;
- (NSURL *)bundleURL;
- (id)localizedName;
- (id)shortVersionString;
- (id)bundleVersion;
@end
@implementation SDKInfoFixtureProxy
+ (id)applicationProxyForIdentifier:(NSString *)bundleId{
    ++lookups;if(mode==8)cancelled=true;
    return mode==9||![bundleId isEqual:@"test.fixture"]?nil:[SDKInfoFixtureProxy new];
}
- (NSString *)bundleIdentifier{return @"test.fixture";}
- (NSURL *)bundleURL{return bundleURL;}
- (id)localizedName{
    ++nameReads;
    if(mode==1)return @1;
    if(mode==2)return nameReads==1?@"before":@"after";
    if(mode==3&&nameReads==1){NSMutableDictionary *value=[plist() mutableCopy];value[@"CFBundleVersion"]=@"changed-long-version";writePlist(value);}
    if(mode==4)return [@"x" stringByPaddingToLength:1025 withString:@"x" startingAtIndex:0];
    if(mode==5)return nil;
    if(mode==6){const unichar units[]={0xd800};return [NSString stringWithCharacters:units length:1];}
    if(mode==7){const unichar units[]={'A',0,'B'};return [NSString stringWithCharacters:units length:3];}
    return @"Tiếng Việt 👩🏽‍💻";
}
- (id)shortVersionString{return mode==5?nil:@"1.2-beta";}
- (id)bundleVersion{return nil;}
@end
@interface SDKInfoScalarRegistry:NSObject
+ (int)applicationProxyForIdentifier:(NSString *)bundleId;
@end
@implementation SDKInfoScalarRegistry
+ (int)applicationProxyForIdentifier:(NSString *)bundleId{(void)bundleId;assert(false);return 0;}
@end
static Code observe(Info &out,Class cls=SDKInfoFixtureProxy.class){
    lookups=0;nameReads=0;cancelled=false;
    return Darwin::readInfoWithProxyClass(cls,"test.fixture",out,[]{return cancelled;});
}
static bool fixturePIDs(std::vector<int64_t> &out,const std::function<bool()> &){
    ++pidCalls;out=stateMode==1?std::vector<int64_t>{}:std::vector<int64_t>{12,12};
    if(stateMode==5)out.push_back(13);
    if(stateMode==7)cancelled=true;
    if(stateMode==8)out.resize(TLinkAppQueries::MaxCandidates+1,12);
    return stateMode!=9;
}
static bool fixtureProcess(int64_t pid,TLinkAppQueriesBackend::Process &out,const std::function<bool()> &){
    ++processCalls;out.pid=pid;out.birth=100;
    out.path=[[bundleURL.path stringByAppendingPathComponent:@"Fixture"] UTF8String];
    if(stateMode==2&&processCalls==2)++out.birth;
    if(stateMode==3&&processCalls==3)out.path="/private/Other.app/Fixture";
    if(stateMode==4)out.path="/private/Other.app/Fixture";
    if(stateMode==6&&processCalls==1){NSMutableDictionary *value=[plist() mutableCopy];value[@"CFBundleVersion"]=@"changed-state-version";writePlist(value);}
    return true;
}
static Code observeProcessState(State &out,Class cls=SDKInfoFixtureProxy.class){
    lookups=0;pidCalls=0;processCalls=0;cancelled=false;
    return Darwin::readStateWithProxyClass(cls,"test.fixture",out,[]{return cancelled;},fixturePIDs,fixtureProcess);
}
int main(){@autoreleasepool{
    NSURL *root=[NSURL fileURLWithPath:[NSTemporaryDirectory() stringByAppendingPathComponent:NSUUID.UUID.UUIDString] isDirectory:YES];
    bundleURL=[root URLByAppendingPathComponent:@"Fixture.app" isDirectory:YES];
    @try{
        assert([[NSFileManager defaultManager] createDirectoryAtURL:bundleURL withIntermediateDirectories:YES attributes:nil error:nil]);
        writePlist(plist());Info out;
        assert(Darwin::supportWithClasses(Operation::AppState,SDKInfoFixtureProxy.class,Nil,true)==Code::OK&&lookups==0);
        assert(Darwin::supportWithClasses(Operation::AppState,SDKInfoFixtureProxy.class,Nil,false)==Code::Unsupported&&lookups==0);
        assert(Darwin::supportWithClasses(Operation::AppInfo,SDKInfoFixtureProxy.class,Nil,false)==Code::OK&&lookups==0);
        assert(Darwin::supportWithClasses(Operation::AppRunning,SDKInfoFixtureProxy.class,Nil,true)==Code::Unsupported&&lookups==0);
        assert(Darwin::supportWithClasses(Operation::AppState,Nil,Nil,true)==Code::Unsupported&&lookups==0);
        assert(observe(out)==Code::OK&&lookups==2&&nameReads==2&&out.bundleId=="test.fixture");
        NSString *name=[[NSString alloc] initWithBytes:out.name.value.data() length:out.name.value.size() encoding:NSUTF8StringEncoding];
        assert([name isEqual:@"Tiếng Việt 👩🏽‍💻"]&&out.shortVersion.value=="1.2-beta"&&!out.bundleVersion.known);
        assert(observe(out,Nil)==Code::Unsupported&&lookups==0);
        assert(observe(out,SDKInfoScalarRegistry.class)==Code::Unsupported&&lookups==0);
        mode=1;assert(observe(out)==Code::BackendUnavailable);
        mode=2;assert(observe(out)==Code::ContextChanged);
        mode=3;assert(observe(out)==Code::ContextChanged);writePlist(plist());
        mode=4;assert(observe(out)==Code::BackendUnavailable);
        mode=5;assert(observe(out)==Code::OK&&!out.name.known&&!out.shortVersion.known&&!out.bundleVersion.known);
        mode=6;assert(observe(out)==Code::BackendUnavailable);
        mode=7;assert(observe(out)==Code::BackendUnavailable);
        mode=8;assert(observe(out)==Code::Cancelled&&lookups==1);
        mode=9;assert(observe(out)==Code::BackendUnavailable); // Not evidence of absence.
        mode=0;
        NSMutableDictionary *mismatched=[plist() mutableCopy];mismatched[@"CFBundleIdentifier"]=@"test.other";writePlist(mismatched);
        assert(observe(out)==Code::BackendUnavailable);writePlist(plist());
        unsigned stopped=0;
        assert(Darwin::readInfoWithProxyClass(SDKInfoFixtureProxy.class,"test.fixture",out,[&]{return ++stopped>=3;})==Code::Cancelled);
        lookups=0;
        assert(Darwin::readInfoWithProxyClass(SDKInfoFixtureProxy.class,"../test.fixture",out,[]{return false;})==Code::InvalidArgument&&lookups==0);
        assert(observe(out)==Code::OK); // Failures do not retain a registration or cached fields.
        State state;
        assert(observeProcessState(state)==Code::OK&&state.runningObserved&&state.pid==12&&lookups==2&&pidCalls==1&&processCalls==3);
        assert(observeProcessState(state,Nil)==Code::Unsupported&&pidCalls==0);
        stateMode=1;assert(observeProcessState(state)==Code::OK&&!state.runningObserved&&state.pid==0);
        stateMode=2;assert(observeProcessState(state)==Code::ContextChanged);
        stateMode=3;assert(observeProcessState(state)==Code::ContextChanged);
        stateMode=4;assert(observeProcessState(state)==Code::OK&&!state.runningObserved);
        stateMode=5;assert(observeProcessState(state)==Code::ContextChanged);
        stateMode=6;assert(observeProcessState(state)==Code::ContextChanged);writePlist(plist());
        stateMode=7;assert(observeProcessState(state)==Code::Cancelled&&processCalls==0);
        stateMode=8;assert(observeProcessState(state)==Code::BackendUnavailable&&processCalls==0);
        stateMode=9;assert(observeProcessState(state)==Code::BackendUnavailable);stateMode=0;
        mode=9;assert(observeProcessState(state)==Code::BackendUnavailable&&pidCalls==0);mode=0;
        assert(observeProcessState(state)==Code::OK&&state.runningObserved);
    }@finally{[[NSFileManager defaultManager] removeItemAtURL:root error:nil];bundleURL=nil;}
    puts("SDK v2 app.info actual Darwin reader: owned fixture registration/metadata rechecks and Unicode/fault cases PASS; iOS unqualified.");
}return 0;}
