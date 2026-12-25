#ifndef TLINK_APPLE_FIXTURE_MAIN_RUN_LOOP_H
#define TLINK_APPLE_FIXTURE_MAIN_RUN_LOOP_H

// Test-only driver for Foundation fixtures that require the real process main
// thread. A detached main dispatch queue is not a substitute for that identity.
#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#include "../shared/TLinkNativeBudget.h"
#include <atomic>
#include <cassert>
#include <thread>

#ifdef NDEBUG
#error Apple runtime fixtures require assertions
#endif

namespace TLinkAppleFixtureMainLoop {
class Completion {
    CFRunLoopRef loop_;
    CFRunLoopSourceRef source_;
    std::atomic_bool finished_{false};
    static void perform(void *){}
public:
    Completion():loop_(CFRunLoopGetMain()),source_(NULL){
        assert([NSThread isMainThread]&&loop_==CFRunLoopGetCurrent()&&!TLinkCurrentNativeBudget());
        // An explicit source keeps the real run loop live even before a worker
        // has submitted any main-queue work and provides a completion wakeup.
        CFRunLoopSourceContext context{};context.perform=&perform;
        source_=CFRunLoopSourceCreate(kCFAllocatorDefault,0,&context);assert(source_);
        CFRunLoopAddSource(loop_,source_,kCFRunLoopDefaultMode);
    }
    Completion(const Completion &)=delete;
    Completion &operator=(const Completion &)=delete;
    ~Completion(){
        assert([NSThread isMainThread]&&CFRunLoopGetCurrent()==loop_);
        CFRunLoopRemoveSource(loop_,source_,kCFRunLoopDefaultMode);
        CFRunLoopSourceInvalidate(source_);CFRelease(source_);
    }
    void signal(){
        const bool already=finished_.exchange(true,std::memory_order_acq_rel);assert(!already);
        CFRunLoopSourceSignal(source_);CFRunLoopWakeUp(loop_);
    }
    void wait(double seconds){
        assert([NSThread isMainThread]&&CFRunLoopGetCurrent()==loop_&&!TLinkCurrentNativeBudget());
        const auto deadline=TLinkNativeDeadline(seconds);
        assert(deadline);
        while(!finished_.load(std::memory_order_acquire)&&TLinkNativeNowNs()<deadline){@autoreleasepool{
            CFRunLoopRunInMode(kCFRunLoopDefaultMode,.01,true);
        }}
        assert(finished_.load(std::memory_order_acquire)&&"Apple fixture timed out before completion");
        assert([NSThread isMainThread]&&CFRunLoopGetCurrent()==loop_&&!TLinkCurrentNativeBudget());
    }
};
template<class Work>inline void runWorker(Work work,double seconds=30){
    Completion completion;
    std::thread worker([&]{
        @autoreleasepool{assert(![NSThread isMainThread]);work();assert(!TLinkCurrentNativeBudget());}
        completion.signal();
    });
    // Joining first would deadlock the synchronous transfers under test.
    completion.wait(seconds);
    worker.join();
    assert([NSThread isMainThread]&&!TLinkCurrentNativeBudget());
}
}
#endif
