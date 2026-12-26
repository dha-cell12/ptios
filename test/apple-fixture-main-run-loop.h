#ifndef TLINK_APPLE_FIXTURE_MAIN_RUN_LOOP_H
#define TLINK_APPLE_FIXTURE_MAIN_RUN_LOOP_H

// Test-only driver for Foundation fixtures that require the real process main
// thread. A detached main dispatch queue is not a substitute for that identity.
#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#include "../shared/TLinkNativeBudget.h"
#include <atomic>
#include <cassert>
#include <cstdio>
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
    void wait(double seconds,const char *label="Apple fixture"){
        assert([NSThread isMainThread]&&CFRunLoopGetCurrent()==loop_&&!TLinkCurrentNativeBudget());
        const auto deadline=TLinkNativeDeadline(seconds);
        assert(deadline);
        uint64_t handled=0,timedOut=0,finishedMode=0,stoppedMode=0,other=0;
        while(!finished_.load(std::memory_order_acquire)&&TLinkNativeNowNs()<deadline){@autoreleasepool{
            const SInt32 result=CFRunLoopRunInMode(kCFRunLoopDefaultMode,.01,true);
            switch(result){
                case kCFRunLoopRunHandledSource:++handled;break;
                case kCFRunLoopRunTimedOut:++timedOut;break;
                case kCFRunLoopRunFinished:++finishedMode;break;
                case kCFRunLoopRunStopped:++stoppedMode;break;
                default:++other;break;
            }
        }}
        if(!finished_.load(std::memory_order_acquire)){
            fprintf(stderr,"%s main run loop timed out: %.2f seconds, handled=%llu timedOut=%llu finishedMode=%llu stoppedMode=%llu other=%llu main=%d source=%d\n",
                label,seconds,(unsigned long long)handled,(unsigned long long)timedOut,(unsigned long long)finishedMode,
                (unsigned long long)stoppedMode,(unsigned long long)other,int([NSThread isMainThread]),
                int(CFRunLoopContainsSource(loop_,source_,kCFRunLoopDefaultMode)));
            fflush(stderr);
        }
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
