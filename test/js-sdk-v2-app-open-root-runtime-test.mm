#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#include <cassert>
#include <cstdio>
#include <stdexcept>
#include <thread>
#include <vector>
#include "../pccontrol/jsruntime/TLinkSDKAppOpenRoot.inc"

namespace Open=TLinkJSSDK::AppOpen;
namespace RootOpen=TLinkSDKRootAppOpen;

// Real adapter source with fixture-only permission provider and launch symbol.
static NSInteger denyTask=0;
static std::vector<NSInteger> tasks;
static int launches=0,resolves=0,returnCode=0,throwMode=0;
BOOL TLinkRootfullLicenseTaskAllowed(NSInteger task,NSString **denial){
    assert(!denial);
    tasks.push_back(task);
    return task!=denyTask;
}
static int launchFixture(CFStringRef identifier,Boolean suspended){
    assert(![NSThread isMainThread]);
    assert(identifier&&!suspended);
    assert([(__bridge NSString *)identifier isEqualToString:@"com.example.fixture"]);
    ++launches;
    if(throwMode==1)throw std::runtime_error("fixture");
    if(throwMode==2)@throw [NSException exceptionWithName:@"LaunchFixture" reason:nil userInfo:nil];
    return returnCode;
}
static const Open::Stop allow=[]{return Open::Code::OK;};
static Open::Result run(const Open::Owner &owner,const Open::Plan &plan,const Open::Stop &check,
    RootOpen::Launch symbol=launchFixture,const Open::Stop &commit=allow){
    Open::Result result;
    std::thread worker([&]{
        result=RootOpen::launchOne(owner,plan,check,commit,[&]{++resolves;return symbol;});
    });
    worker.join();return result;
}
static void reset(){
    denyTask=0;tasks.clear();launches=resolves=returnCode=throwMode=0;
}
static void expect(Open::Result result,Open::Code code,bool attempted,int calls){
    assert(result.code==code&&result.attempted==attempted&&launches==calls);
}
int main(){
    @autoreleasepool{
        const Open::Owner owner{"fixture-run",1};
        const Open::Plan plan{"com.example.fixture"};
        expect(RootOpen::launchOne(owner,plan,allow,allow,[]{++resolves;return launchFixture;}),
            Open::Code::BackendUnavailable,false,0);
        assert(resolves==0&&tasks.empty());
        reset();expect(run(Open::Owner{"",1},plan,allow),Open::Code::OwnerMismatch,false,0);
        assert(resolves==0&&tasks.empty());
        reset();expect(run(owner,Open::Plan{"com.example/fixture"},allow),Open::Code::InvalidArgument,false,0);
        assert(resolves==0&&tasks.empty());
        reset();expect(run(owner,plan,{}),Open::Code::Cancelled,false,0);
        assert(resolves==0&&tasks.empty());
        reset();expect(run(owner,plan,allow,launchFixture,{}),Open::Code::Cancelled,false,0);
        assert(resolves==0&&tasks.empty());
        reset();expect(run(owner,plan,[]{return Open::Code::Timeout;}),Open::Code::Timeout,false,0);
        assert(resolves==0&&tasks.empty());
        reset();expect(run(owner,plan,allow,nullptr),Open::Code::Unsupported,false,0);
        assert(resolves==1&&tasks.empty());
        reset();denyTask=19;expect(run(owner,plan,allow),Open::Code::LicenseRequired,false,0);
        assert(tasks==std::vector<NSInteger>({19}));
        reset();denyTask=11;expect(run(owner,plan,allow),Open::Code::LicenseRequired,false,0);
        assert(tasks==std::vector<NSInteger>({19,11}));
        reset();int stops=0;
        expect(run(owner,plan,[&]{return ++stops==1?Open::Code::OK:Open::Code::Cancelled;}),
            Open::Code::Cancelled,false,0);
        assert(stops==2&&resolves==1&&tasks==std::vector<NSInteger>({19,11}));
        reset();expect(run(owner,plan,[]()->Open::Code{throw std::runtime_error("fixture");}),
            Open::Code::BackendUnavailable,false,0);
        assert(resolves==0&&tasks.empty());
        reset();int commits=0;
        expect(run(owner,plan,allow,launchFixture,[&]{++commits;return Open::Code::Timeout;}),
            Open::Code::Timeout,false,0);
        assert(commits==1&&resolves==1&&tasks==std::vector<NSInteger>({19,11}));
        reset();commits=0;
        expect(run(owner,plan,allow,launchFixture,[&]{++commits;return Open::Code::OK;}),Open::Code::OK,true,1);
        assert(commits==1&&resolves==1&&tasks==std::vector<NSInteger>({19,11}));
        reset();returnCode=1;expect(run(owner,plan,allow),Open::Code::OutcomeUncertain,true,1);
        reset();throwMode=1;expect(run(owner,plan,allow),Open::Code::OutcomeUncertain,true,1);
        reset();throwMode=2;expect(run(owner,plan,allow),Open::Code::OutcomeUncertain,true,1);
        puts("SDK v2 Root native app.open adapter fixture passed (single exact attempt, precommit checks and uncertain failures).");
        return 0;
    }
}
