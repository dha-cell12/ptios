#import <Foundation/Foundation.h>
#include "../shared/jsruntime/TLinkJSAppFrontmostDarwin.h"
#include "apple-fixture-main-run-loop.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <thread>
using namespace TLinkJSSDK::App;
namespace Front=TLinkJSSDK::App::Darwin;
static unsigned rootFactories=0,rootFrontmostCalls=0,rootBundleReads=0;
static bool nilBoard=false,nilApp=false,throwProvider=false;
static std::shared_ptr<TLinkNativeCancellation> cancelOnFactory,cancelOnSBS;
static id rootBundle=@"com.example.frontmost";
@interface SDKFrontmostFixtureApp:NSObject
- (id)bundleIdentifier;
@end
@implementation SDKFrontmostFixtureApp
- (id)bundleIdentifier{assert([NSThread isMainThread]);++rootBundleReads;return rootBundle;}
@end
@interface SDKFrontmostFixtureBoard:NSObject
+ (id)sharedApplication;
- (id)_accessibilityFrontMostApplication;
@end
@implementation SDKFrontmostFixtureBoard
+ (id)sharedApplication{assert([NSThread isMainThread]);++rootFactories;if(cancelOnFactory)cancelOnFactory->cancel();return nilBoard?nil:[self new];}
- (id)_accessibilityFrontMostApplication{
    assert([NSThread isMainThread]);++rootFrontmostCalls;
    if(throwProvider)@throw [NSException exceptionWithName:@"fixture" reason:@"private API failed" userInfo:nil];
    return nilApp?nil:[SDKFrontmostFixtureApp new];
}
@end
static unsigned primaryCalls=0,alternativeCalls=0,primaryLookups=0,alternativeLookups=0;
static bool primaryExists=true,alternativeExists=true;
static CFTypeRef primary=nullptr,alternative=nullptr;
static CFStringRef copyPrimary(){++primaryCalls;if(cancelOnSBS)cancelOnSBS->cancel();return primary?(CFStringRef)CFRetain(primary):nullptr;}
static CFStringRef copyAlternative(){++alternativeCalls;return alternative?(CFStringRef)CFRetain(alternative):nullptr;}
static Front::FrontmostCopy resolve(const char *name){
    if(!strcmp(name,"SBSCopyFrontmostApplicationDisplayIdentifier")){++primaryLookups;return primaryExists?copyPrimary:nullptr;}
    assert(!strcmp(name,"SBSCopyFrontmostApplicationDisplayIdentifierForMainDisplay"));
    ++alternativeLookups;return alternativeExists?copyAlternative:nullptr;
}
int main(){@autoreleasepool{
    const std::function<bool()> running=[] {return false;},stopped=[] {return true;};
    const auto factory=SDKFrontmostFixtureBoard.class;
    assert(Front::rootFrontmostSupportForClass(@"com.apple.springboard",factory)==Code::OK);
    assert(Front::rootFrontmostSupportForClass(@"com.example.notSpringBoard",factory)==Code::Unsupported);
    assert(Front::rootFrontmostSupportForClass(@"com.apple.springboard",NSObject.class)==Code::Unsupported);
    assert(!rootFactories&&!rootFrontmostCalls&&!rootBundleReads);
    FrontmostSample value;
    auto readRoot=[&]{return Front::readRootFrontmostWithClass(@"com.apple.springboard",factory,value,running);};
    assert(readRoot()==Code::OK&&value.source==FrontmostSource::RootSpringBoard&&value.observed&&value.bundleId=="com.example.frontmost");
    assert(rootFactories==1&&rootFrontmostCalls==1&&rootBundleReads==1);
    nilApp=true;assert(readRoot()==Code::OK&&!value.observed&&value.bundleId.empty()&&value.source==FrontmostSource::RootSpringBoard);nilApp=false;
    rootBundle=nil;assert(readRoot()==Code::OK&&!value.observed&&value.bundleId.empty());rootBundle=@"";
    assert(readRoot()==Code::OK&&!value.observed&&value.bundleId.empty());
    rootBundle=@"com.example..bad";assert(readRoot()==Code::BackendUnavailable);
    rootBundle=@"com.example.é";assert(readRoot()==Code::BackendUnavailable);
    rootBundle=[@"" stringByPaddingToLength:256 withString:@"a" startingAtIndex:0];assert(readRoot()==Code::BackendUnavailable);
    rootBundle=@123;assert(readRoot()==Code::BackendUnavailable);rootBundle=@"com.example.frontmost";
    nilBoard=true;assert(readRoot()==Code::BackendUnavailable);nilBoard=false;
    throwProvider=true;assert(readRoot()==Code::BackendUnavailable);throwProvider=false;
    const unsigned before=rootFactories;assert(Front::readRootFrontmostWithClass(@"com.apple.springboard",factory,value,stopped)==Code::Cancelled&&rootFactories==before);
    // A worker submits the bounded read to the real process main run loop.
    {TLinkAppleFixtureMainLoop::Completion completion;
        std::thread worker([&]{@autoreleasepool{
            FrontmostSample observed;auto budget=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(5),512);
            {TLinkNativeBudgetScope scope(budget);assert(Front::readRootFrontmostWithClass(@"com.apple.springboard",factory,observed,running)==Code::OK&&observed.observed);}
            completion.signal();
        }});
        completion.wait(10,"SDK frontmost main-thread fixture");worker.join();
    }
    // Deliberately do not pump the main queue while joining the worker.
    // This models a main/worker wait cycle; dispatch_sync never returns here.
    {const unsigned callsBefore=rootFactories;Code observed=Code::OK;
        const auto started=std::chrono::steady_clock::now();
        std::thread worker([&]{@autoreleasepool{
            FrontmostSample result;auto budget=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(.04),512);
            TLinkNativeBudgetScope scope(budget);
            observed=Front::readRootFrontmostWithClass(@"com.apple.springboard",factory,result,running);
        }});
        worker.join();assert(observed==Code::Timeout);
        assert(std::chrono::steady_clock::now()-started<std::chrono::seconds(2));
        // At most one abandoned dispatch can wait on a blocked main queue.
        std::thread contending([&]{@autoreleasepool{
            FrontmostSample result;
            observed=Front::readRootFrontmostWithClass(@"com.apple.springboard",factory,result,running);
        }});
        contending.join();assert(observed==Code::Busy);
        TLinkAppleFixtureMainLoop::Completion drained;
        auto *completion=&drained;
        dispatch_async(dispatch_get_main_queue(),^{completion->signal();});
        drained.wait(5,"abandoned frontmost main delivery");
        assert(rootFactories==callsBefore); // No private getter after expiry.
        assert(!Front::rootFrontmostDispatchPending().load());
    }
    cancelOnFactory=std::make_shared<TLinkNativeCancellation>();const unsigned beforeFrontmost=rootFrontmostCalls;
    {auto budget=std::make_shared<TLinkNativeBudget>(cancelOnFactory,TLinkNativeDeadline(1),512);TLinkNativeBudgetScope scope(budget);
        assert(readRoot()==Code::Cancelled&&rootFrontmostCalls==beforeFrontmost);}
    cancelOnFactory.reset();
    primary=CFSTR("com.example.primary");alternative=CFSTR("com.example.secondary");
    assert(Front::readTrollFrontmostWithResolver(value,running,resolve)==Code::OK&&value.source==FrontmostSource::TrollSBSCopy&&value.bundleId=="com.example.primary");
    assert(primaryCalls==1&&alternativeCalls==0&&alternativeLookups==0);
    cancelOnSBS=std::make_shared<TLinkNativeCancellation>();
    {auto budget=std::make_shared<TLinkNativeBudget>(cancelOnSBS,TLinkNativeDeadline(1),512);TLinkNativeBudgetScope scope(budget);
        assert(Front::readTrollFrontmostWithResolver(value,running,resolve)==Code::Cancelled&&value.bundleId=="com.example.primary"&&alternativeCalls==0);}
    cancelOnSBS.reset();
    primary=nullptr;assert(Front::readTrollFrontmostWithResolver(value,running,resolve)==Code::OK&&!value.observed&&value.bundleId.empty()&&value.source==FrontmostSource::TrollSBSCopy);
    assert(primaryCalls==3&&alternativeLookups==0&&alternativeCalls==0);
    primary=CFSTR("bad..id");assert(Front::readTrollFrontmostWithResolver(value,running,resolve)==Code::BackendUnavailable&&alternativeCalls==0);
    primary=(__bridge CFTypeRef)@7;assert(Front::readTrollFrontmostWithResolver(value,running,resolve)==Code::BackendUnavailable);
    primaryExists=false;
    assert(Front::readTrollFrontmostWithResolver(value,running,resolve)==Code::OK&&value.source==FrontmostSource::TrollSBSMainDisplay&&value.bundleId=="com.example.secondary");
    assert(alternativeCalls==1&&alternativeLookups==1);
    alternative=nullptr;assert(Front::readTrollFrontmostWithResolver(value,running,resolve)==Code::OK&&!value.observed&&value.source==FrontmostSource::TrollSBSMainDisplay);
    alternativeExists=false;assert(Front::readTrollFrontmostWithResolver(value,running,resolve)==Code::Unsupported);
    primaryExists=true;primary=CFSTR("com.example.first");
    const auto selected=Front::selectTrollFrontmost(resolve);
    const unsigned lookupsAfterSelection=primaryLookups+alternativeLookups;
    assert(Front::readTrollFrontmostSelected(value,running,selected)==Code::OK&&value.bundleId=="com.example.first");
    primary=CFSTR("com.example.changed");
    assert(Front::readTrollFrontmostSelected(value,running,selected)==Code::OK&&value.bundleId=="com.example.changed"&&value.source==FrontmostSource::TrollSBSCopy);
    primary=nullptr;assert(Front::readTrollFrontmostSelected(value,running,selected)==Code::OK&&!value.observed);
    assert(primaryLookups+alternativeLookups==lookupsAfterSelection);
    const unsigned queries=primaryLookups+alternativeLookups;assert(Front::readTrollFrontmostWithResolver(value,stopped,resolve)==Code::Cancelled&&primaryLookups+alternativeLookups==queries);
    auto cancellation=std::make_shared<TLinkNativeCancellation>();cancellation->cancel();
    {auto budget=std::make_shared<TLinkNativeBudget>(cancellation,TLinkNativeDeadline(1),512);TLinkNativeBudgetScope scope(budget);
        assert(Front::readRootFrontmostWithClass(@"com.apple.springboard",factory,value,running)==Code::Cancelled);
        assert(Front::readTrollFrontmostWithResolver(value,running,resolve)==Code::Cancelled);}
    std::puts("SDK v2 frontmost Darwin adapter: metadata-only Root capability, actual main-thread dispatch, strict identifiers, one selected SBS Copy symbol, no nil fallback and cancellation PASS.");
}}
