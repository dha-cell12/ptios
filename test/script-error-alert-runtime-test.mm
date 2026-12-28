#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#include "../shared/TLinkNativeBudget.h"
#include "apple-fixture-main-run-loop.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <condition_variable>
#include <mutex>

static std::mutex alertMutex;
static std::condition_variable alertChanged;
static bool entered=false,released=false,finished=false;
static unsigned creates=0,waits=0,releases=0;
static NSString *observedTitle,*observedMessage;
static CFTimeInterval observedTimeout=0;
static CFUserNotificationRef testCreate(CFAllocatorRef,CFTimeInterval,CFOptionFlags,SInt32 *error,CFDictionaryRef data){
    assert(![NSThread isMainThread]);if(error)*error=0;
    std::unique_lock<std::mutex> lock(alertMutex);++creates;entered=true;alertChanged.notify_all();
    assert(alertChanged.wait_for(lock,std::chrono::seconds(5),[]{return released;}));
    NSDictionary *dictionary=(__bridge NSDictionary *)data;
    observedTitle=[dictionary[(__bridge NSString *)kCFUserNotificationAlertHeaderKey] copy];
    observedMessage=[dictionary[(__bridge NSString *)kCFUserNotificationAlertMessageKey] copy];
    return reinterpret_cast<CFUserNotificationRef>(malloc(1));
}
static SInt32 testReceive(CFUserNotificationRef,CFTimeInterval timeout,CFOptionFlags *response){
    assert(![NSThread isMainThread]);++waits;observedTimeout=timeout;if(response)*response=0;return 0;
}
static void testRelease(CFTypeRef value){
    assert(![NSThread isMainThread]);free(const_cast<void *>(value));
    {std::lock_guard<std::mutex> lock(alertMutex);++releases;finished=true;}alertChanged.notify_all();
}
#define CFUserNotificationCreate testCreate
#define CFUserNotificationReceiveResponse testReceive
#define CFRelease testRelease
#include "ScriptAlertUnderTest.inc"
#undef CFUserNotificationCreate
#undef CFUserNotificationReceiveResponse
#undef CFRelease

int main(){@autoreleasepool{
    NSMutableString *title=[@"JavaScript Error" mutableCopy],*message=[@"app observation unavailable" mutableCopy];
    const auto started=std::chrono::steady_clock::now();
    showAlertBox(title,message,999);
    assert(std::chrono::steady_clock::now()-started<std::chrono::seconds(1));
    {std::unique_lock<std::mutex> lock(alertMutex);
        assert(alertChanged.wait_for(lock,std::chrono::seconds(5),[]{return entered;}));}
    // The notification worker is held here; unrelated main-queue work still runs.
    TLinkAppleFixtureMainLoop::Completion responsive;auto *completion=&responsive;
    dispatch_async(dispatch_get_main_queue(),^{completion->signal();});responsive.wait(2,"script-error UI responsiveness");
    [title setString:@"mutated"];[message setString:@"mutated"];
    {std::lock_guard<std::mutex> lock(alertMutex);released=true;}alertChanged.notify_all();
    {std::unique_lock<std::mutex> lock(alertMutex);
        assert(alertChanged.wait_for(lock,std::chrono::seconds(5),[]{return finished;}));}
    assert(creates==1&&waits==1&&releases==1&&observedTimeout==999);
    assert([observedTitle isEqual:@"JavaScript Error"]&&[observedMessage isEqual:@"app observation unavailable"]);
    std::puts("Production script-error notification PASS: blocking CF wait off main, responsive main run loop, immutable messages and unchanged notification timeout; no real alert shown.");
}}
