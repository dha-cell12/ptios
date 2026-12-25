#include "../shared/TLinkClipboardMetadataNative.h"
#import <CoreFoundation/CoreFoundation.h>
#include <cassert>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <thread>
namespace C=TLinkClipboardMetadata;
static unsigned probes=0,generations=0,itemReads=0,typeReads=0,contentReads=0,mode=0;
static NSArray *representations;
static std::shared_ptr<TLinkNativeCancellation> cancellation;
static TLinkNativeBudgetPtr expectedParent;
static bool live(){return false;}
static C::Access allowed(){return C::Access::Allowed;}
@interface TLinkFixtureMetadataBoard:NSObject<TLinkClipboardMetadataBoard>
- (NSString *)string;
- (id)image;
- (id)items;
@end
@implementation TLinkFixtureMetadataBoard
- (NSInteger)changeCount{
    assert(NSThread.isMainThread&&TLinkCurrentNativeBudget());++generations;
    if(mode==1&&generations==2)return 8;if(mode==2&&generations==1)return -1;
    if(mode==7&&generations==2)cancellation->cancel();
    return mode==9?NSIntegerMax:7;
}
- (NSInteger)numberOfItems{++itemReads;if(mode==3&&itemReads==2)return 2;if(mode==4)return -1;return mode==8?0:mode==10?C::MaxItems+1:1;}
- (NSArray *)pasteboardTypes{++typeReads;if(mode==5)[NSException raise:@"private" format:@"clipboard payload must not escape"];return representations;}
- (NSString *)string{++contentReads;assert(false);return @"private tiếng Việt 🙂";}
- (id)image{++contentReads;assert(false);return nil;}
- (id)items{++contentReads;assert(false);return nil;}
@end
@interface TLinkFixtureWrongMetadataBoard:NSObject
- (id)changeCount;
- (NSInteger)numberOfItems;
- (NSArray *)pasteboardTypes;
@end
@implementation TLinkFixtureWrongMetadataBoard
- (id)changeCount{++generations;return @7;}
- (NSInteger)numberOfItems{++itemReads;return 1;}
- (NSArray *)pasteboardTypes{++typeReads;return @[];}
@end
static id acquire(void *){
    assert(NSThread.isMainThread&&TLinkCurrentNativeBudget());assert(TLinkCurrentNativeBudget()->deadline()<=expectedParent->deadline());++probes;
    if(mode==6)throw std::runtime_error("private provider detail");
    return mode==11?(id)[TLinkFixtureWrongMetadataBoard new]:(id)[TLinkFixtureMetadataBoard new];
}
static void reset(unsigned value=0){mode=value;probes=generations=itemReads=typeReads=contentReads=0;cancellation.reset();representations=@[@"public.utf8-plain-text"];}
static NSDictionary *run(const TLinkClipboardMetadataPolicy &policy=allowed,const std::function<bool()> &actor=live,size_t output=16384){
    expectedParent=std::make_shared<TLinkNativeBudget>(cancellation,TLinkNativeDeadline(5),output);NSDictionary *reply;
    {TLinkNativeBudgetScope scope(expectedParent);reply=TLinkRunClipboardMetadata(actor,policy,acquire);assert(TLinkCurrentNativeBudget()==expectedParent);}
    assert(!TLinkCurrentNativeBudget()&&!C::pending()&&!contentReads);return reply;
}
static NSDictionary *info(NSDictionary *reply){
    assert([reply[@"ok"] boolValue]);NSDictionary *value=reply[@"clipboardInfo"];
    assert([value[@"schema"] isEqual:@"clipboard_info_v1"]&&[value[@"status"] isEqual:@"partial"]&&![value[@"complete"] boolValue]&&![value[@"verified"] boolValue]&&![value[@"deviceQualified"] boolValue]);
    assert(![value[@"contentIncluded"] boolValue]&&![value[@"rawTypeIdentifiersIncluded"] boolValue]&&[value[@"typeScope"] isEqual:@"first_item"]);
    assert([value[@"imageDimensions"][@"status"] isEqual:@"unsupported"]&&value[@"imageDimensions"][@"value"]==NSNull.null);
    NSData *json=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];assert(json&&json.length<=4096);
    NSString *serialized=[[NSString alloc] initWithData:json encoding:NSUTF8StringEncoding];
    assert(![serialized containsString:@"com.private"]&&![serialized containsString:@"tiếng Việt"]&&![serialized containsString:@"payload must not escape"]);return value;
}
static void hidden(NSDictionary *value){assert(value[@"changeCount"]==NSNull.null&&value[@"itemCount"]==NSNull.null&&value[@"reportedEmpty"]==NSNull.null&&[value[@"representationKinds"] count]==0);}
static void failed(NSDictionary *reply,NSString *error){assert(![reply[@"ok"] boolValue]&&[reply[@"error"] isEqual:error]);}
static void cases(){
    reset();NSDictionary *value=info(run({}));assert([value[@"availability"] isEqual:@"unsupported"]&&!probes);hidden(value);
    value=info(run([]{return C::Access::Denied;}));assert([value[@"availability"] isEqual:@"denied"]&&!probes);hidden(value);
    value=info(run([]{return C::Access::Unavailable;}));assert([value[@"availability"] isEqual:@"unavailable"]&&!probes);hidden(value);
    value=info(run());assert([value[@"availability"] isEqual:@"available"]&&[value[@"changeCount"] isEqual:@"7"]&&[value[@"itemCount"] isEqual:@"1"]);
    assert(probes==1&&generations==2&&itemReads==2&&typeReads==1&&[value[@"representationKinds"] isEqual:@[@"text"]]);
    reset();representations=@[@"public.png",@"public.utf8-plain-text",@"public.url",@"com.private.secret-format",@"public.png"];
    value=info(run());assert(([value[@"representationKinds"] isEqual:@[@"text",@"image",@"url",@"other"]]&&!contentReads));
    reset();representations=@[[NSString stringWithFormat:@"com.private.%@",[@"x" stringByPaddingToLength:4096 withString:@"x" startingAtIndex:0]]];
    value=info(run());assert([value[@"representationKinds"] isEqual:@[@"other"]]);
    reset(8);representations=@[];value=info(run());assert([value[@"reportedEmpty"] boolValue]&&[value[@"representationKindsKnown"] boolValue]);
    reset();representations=@[];value=info(run());assert(![value[@"reportedEmpty"] boolValue]&&![value[@"representationKindsKnown"] boolValue]);
    for(unsigned fault:{1u,3u}){reset(fault);value=info(run());assert([value[@"availability"] isEqual:@"inconsistent"]);hidden(value);}
    for(unsigned fault:{2u,4u,5u,6u,10u}){reset(fault);value=info(run());assert([value[@"availability"] isEqual:@"unavailable"]);hidden(value);if(fault==2||fault==4||fault==10)assert(!typeReads);}
    reset(11);value=info(run());assert([value[@"availability"] isEqual:@"unsupported"]&&!generations&&!itemReads&&!typeReads);hidden(value);
    reset(9);value=info(run());assert(([value[@"changeCount"] isEqual:[NSString stringWithFormat:@"%lld",(long long)NSIntegerMax]]));
    reset();NSMutableArray *many=[NSMutableArray array];for(unsigned n=0;n<65;++n)[many addObject:@"public.text"];representations=many;
    value=info(run());assert([value[@"availability"] isEqual:@"unavailable"]);hidden(value);
    reset();representations=@[(id)NSNull.null];value=info(run());assert([value[@"availability"] isEqual:@"unavailable"]);hidden(value);
    reset();value=info(run([]{return generations>=2?C::Access::Denied:C::Access::Allowed;}));assert([value[@"availability"] isEqual:@"denied"]&&generations==2);hidden(value);
    reset();value=info(run([]{throw std::runtime_error("private policy");return C::Access::Allowed;}));assert([value[@"availability"] isEqual:@"unavailable"]&&!probes);hidden(value);
    reset(7);cancellation=std::make_shared<TLinkNativeCancellation>();failed(run(),@"clipboard_info_cancelled");
    reset();failed(run(allowed,[]{return true;}),@"clipboard_info_cancelled");assert(!probes);
    failed(run(allowed,{},16384),@"clipboard_info_context_missing");assert(!probes);
    failed(run(allowed,live,32),@"clipboard_info_response_too_large");
    {auto parent=std::make_shared<TLinkNativeBudget>(nullptr,1,16384);TLinkNativeBudgetScope scope(parent);
        const unsigned before=probes;failed(TLinkRunClipboardMetadata(live,allowed,acquire),@"clipboard_info_timeout");assert(probes==before);}
    reset();dispatch_semaphore_t entered=dispatch_semaphore_create(0),resume=dispatch_semaphore_create(0);
    dispatch_async(dispatch_get_main_queue(),^{dispatch_semaphore_signal(entered);assert(dispatch_semaphore_wait(resume,dispatch_time(DISPATCH_TIME_NOW,10*NSEC_PER_SEC))==0);});
    assert(dispatch_semaphore_wait(entered,dispatch_time(DISPATCH_TIME_NOW,5*NSEC_PER_SEC))==0);
    auto queued=[]{@autoreleasepool{auto parent=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(5),16384);TLinkNativeBudgetScope scope(parent);
        NSDictionary *reply=TLinkRunClipboardMetadata(live,allowed,acquire);assert([reply[@"ok"] boolValue]||[reply[@"error"] isEqual:@"clipboard_info_timeout"]);}};
    expectedParent=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(5),16384);
    std::thread first(queued),second(queued);const auto until=TLinkNativeDeadline(3);
    while(C::pending()!=2&&TLinkNativeNowNs()<until)std::this_thread::yield();assert(C::pending()==2&&!probes);
    {TLinkNativeBudgetScope scope(expectedParent);failed(TLinkRunClipboardMetadata(live,allowed,acquire),@"clipboard_info_busy");assert(!probes);}
    dispatch_semaphore_signal(resume);first.join();second.join();assert(!C::pending()&&!contentReads);
}
int main(){@autoreleasepool{
    assert(NSThread.isMainThread);
    failed(TLinkRunClipboardMetadata(live),@"clipboard_info_context_missing");
    std::atomic_bool finished{false};
    std::thread worker([&]{@autoreleasepool{cases();}finished.store(true,std::memory_order_release);});
    // Service synchronous main-queue transfers from the actual process main thread.
    // Keep the fixture bounded and join before printing the completion marker.
    const auto deadline=TLinkNativeDeadline(30);
    while(!finished.load(std::memory_order_acquire)&&TLinkNativeNowNs()<deadline){@autoreleasepool{CFRunLoopRunInMode(kCFRunLoopDefaultMode,.01,true);}}
    assert(finished.load(std::memory_order_acquire));worker.join();
    assert(NSThread.isMainThread&&!TLinkCurrentNativeBudget()&&!C::pending());
    puts("C1a Foundation passed: exact candidate metadata reader, same board/main queue/parent, no-policy/denial without probe, first-item categories without payload/raw identifiers, drift/redaction/limits/ABI/provider faults, stop/output/deadline and pre-queue two-slot admission. OS clipboard/device qualification NOT established.");
}}
