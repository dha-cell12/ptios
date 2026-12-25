#import <Foundation/Foundation.h>
#import <dispatch/dispatch.h>
#include "../shared/TLinkDiagnosticLogQueryNative.h"
#include "../shared/TLinkDiagnosticLogStream.h"
#import "../stream-app/app/TLinkLogStore.h"
#include "apple-fixture-main-run-loop.h"
#include <cassert>
#include <cstdio>
static double epoch=1700000000;
static NSDate *fixtureLogDate(){return [NSDate dateWithTimeIntervalSince1970:epoch];}
static unsigned encodeFault=0,captureFault=0;
static std::shared_ptr<TLinkNativeCancellation> cancelDuringEncode;
static NSData *fixtureQueryJSON(id value){
    if(encodeFault==1)[NSException raise:@"query-fixture" format:@"encode"];
    if(encodeFault==2)throw 7;
    if(encodeFault==3)return nil;
    NSData *data=[NSJSONSerialization dataWithJSONObject:value options:0 error:nil];
    if(cancelDuringEncode)cancelDuringEncode->cancel();return data;
}
static NSArray *fixtureQuerySnapshot(NSArray *lines,NSRange range){
    if(captureFault==1)[NSException raise:@"query-fixture" format:@"snapshot"];
    if(captureFault==2)throw 8;
    return [[lines subarrayWithRange:range] copy];
}
#include "DiagnosticLogStoreUnderTest.inc"
#include "DiagnosticLogStoreLegacy.inc"
@interface DiagnosticTextView:NSObject
@property(nonatomic,copy) NSString *text;
@property(nonatomic,assign) NSUInteger assignments;
- (void)scrollRangeToVisible:(NSRange)range;
@end
@implementation DiagnosticTextView
- (void)setText:(NSString *)text{assert([NSThread isMainThread]);_text=[text copy];++_assignments;}
- (void)scrollRangeToVisible:(NSRange)range{assert([NSThread isMainThread]);assert(NSMaxRange(range)<=self.text.length);}
@end
// Foundation stand-in executes the actual production notification/reload methods.
// UIKit layout/rendering itself remains Q3.
@interface TLinkServiceLogViewController:NSObject {
    DiagnosticTextView *_textView;BOOL _reloadScheduled;
}
@property(nonatomic,readonly) DiagnosticTextView *textView;
- (void)logStoreDidChange:(NSNotification *)notification;
- (void)reloadLog:(BOOL)scroll;
@end
@implementation TLinkServiceLogViewController
- (instancetype)init{self=[super init];if(self)_textView=[DiagnosticTextView new];return self;}
- (DiagnosticTextView *)textView{return _textView;}
#include "DiagnosticLogViewUnderTest.inc"
@end
static TLinkLogStore *store;
static LegacyLogStore *legacy;
static NSUInteger currentNotifications=0,legacyNotifications=0;
static id currentObserver,legacyObserver;
static TLinkAppleFixtureMainLoop::Completion *fixtureCompletion=nullptr;
static void later(dispatch_block_t work){dispatch_async(dispatch_get_main_queue(),work);}
static NSDictionary *query(NSDictionary *options=nil){
    NSDictionary *result=[store queryWithOptions:options];assert([result[@"ok"] boolValue]);
    NSData *bytes=[NSJSONSerialization dataWithJSONObject:result options:0 error:nil];
    assert(bytes&&bytes.length<=[result[@"maxBytes"] unsignedIntegerValue]);return result;
}
static void finish(){
    assert([NSThread isMainThread]&&fixtureCompletion&&!TLinkDiagnosticLogQuery::pending()&&!TLinkCurrentNativeBudget());
    [[NSNotificationCenter defaultCenter] removeObserver:currentObserver];[[NSNotificationCenter defaultCenter] removeObserver:legacyObserver];
    fixtureCompletion->signal();
}
static void uiCases(){
    TLinkLogStore *shared=[TLinkLogStore sharedStore];[shared appendLine:@"Bearer hidden-ui-value"];[shared appendLine:@"healthy UI line"];
    later(^{@autoreleasepool{
        TLinkServiceLogViewController *view=[TLinkServiceLogViewController new];
        for(unsigned n=0;n<1000;++n)[view logStoreDidChange:nil];
        assert(!view.textView.assignments);
        TLinkServiceLogViewController *retired=[TLinkServiceLogViewController new];__weak id weakRetired=retired;
        [retired logStoreDidChange:nil];retired=nil;assert(!weakRetired);
        later(^{assert(view.textView.assignments==1&&![view.textView.text containsString:@"hidden-ui-value"]&&[view.textView.text containsString:@"healthy UI line"]);finish();});
    }});
}
static void parallelCases(){
    assert([NSThread isMainThread]);dispatch_group_t group=dispatch_group_create();
    for(unsigned n=0;n<16;++n)dispatch_group_async(group,dispatch_get_global_queue(QOS_CLASS_USER_INITIATED,0),^{@autoreleasepool{
        assert(![NSThread isMainThread]);auto cancellation=std::make_shared<TLinkNativeCancellation>();
        auto parent=std::make_shared<TLinkNativeBudget>(cancellation,TLinkNativeDeadline(2),65536);TLinkNativeBudgetScope scope(parent);
        NSDictionary *result=[store queryWithOptions:@{@"maxLines":@10,@"maxBytes":@4096,@"timeoutMs":@250}];
        assert(TLinkCurrentNativeBudget()==parent);
        if([result[@"ok"] boolValue]){NSData *bytes=[NSJSONSerialization dataWithJSONObject:result options:0 error:nil];assert(bytes.length<=4096);}
        else assert(([@[@"log_query_busy",@"log_query_timeout"] containsObject:result[@"error"]]));
    }});
    dispatch_group_notify(group,dispatch_get_main_queue(),^{assert(!TLinkDiagnosticLogQuery::pending());uiCases();});
}
static void queryCases(){@autoreleasepool{
    using namespace TLinkDiagnosticLogQuery;
    assert([store.allLines isEqual:legacy.allLines]&&store.allLines.count==3&&currentNotifications==5&&legacyNotifications==5);
    for(NSUInteger count:{(NSUInteger)0,(NSUInteger)1,(NSUInteger)3,(NSUInteger)20})assert([[store recentLines:count] isEqual:[legacy recentLines:count]]);
    NSDictionary *result=query();assert([result[@"droppedRetainedEntries"] isEqual:@"2"]&&[result[@"entries"] count]==3);
    assert([[query(@{@"severity":@"error"}) objectForKey:@"entries"] count]==0);
    assert([query(@{@"severity":@"unknown"})[@"entries"] count]==3);
    assert([query(@{@"subsystem":@"ptios",@"category":@"service_ui"})[@"entries"] count]==3);
    assert(![query(@{@"subsystem":@"other"})[@"entries"] count]&&![query(@{@"category":@"other"})[@"entries"] count]);
    assert([query(@{@"sinceMs":@1700000000000,@"untilMs":@1700000000000})[@"entries"] count]==3);
    assert(![query(@{@"sinceMs":@1700000000001})[@"entries"] count]);
    result=query(@{@"maxLines":@1});assert([result[@"entries"] count]==1&&[result[@"truncated"] boolValue]);
    result=query(@{@"maxScanLines":@1});assert([result[@"scannedEntries"] intValue]==1&&[result[@"truncated"] boolValue]);
    for(id invalid in @[@[],@{@"predicate":@"TRUEPREDICATE"},@{@"path":@"/etc"},@{@"source":@"system"},@{@"source":@"testhost"},@{@"severity":@"ERROR"},@{@"subsystem":@"has space"},@{@"category":@1},@{@"sinceMs":@YES},@{@"maxLines":@1.5},@{@"maxBytes":@2047},@{@"maxScanLines":@513},@{@"timeoutMs":@251},@{@"sinceMs":@2,@"untilMs":@1}])
        assert(![[store queryWithOptions:invalid][@"ok"] boolValue]);
    assert(![[store queryWithOptions:@{@"sinceMs":[NSDecimalNumber decimalNumberWithString:@"9007199254740990.5"]}][@"ok"] boolValue]);
    assert([[store queryWithOptions:@{@"source":@"testhost"}][@"error"] isEqual:@"log_query_source_unsupported"]);
    uint64_t time=19;assert(!TLinkDiagnosticLogTime(nil,time)&&time==19);
    assert(!TLinkDiagnosticLogTime([NSDate dateWithTimeIntervalSince1970:-1],time));
    for(NSString *sensitive in @[@"license_key=hidden-value",@"password=hidden-value",@"account hidden-value",@"mật khẩu hidden-value"]){
        bool shortened=false,suppressed=false;NSString *text=TLinkDiagnosticLogText(sensitive,shortened,suppressed);
        assert(suppressed&&![text containsString:@"hidden-value"]);
    }
    {Admission a,b;assert(a&&b);assert([[store queryWithOptions:nil][@"error"] isEqual:@"log_query_busy"]);}
    for(unsigned fault=0;fault<3;++fault){auto cancellation=std::make_shared<TLinkNativeCancellation>();
        auto parent=std::make_shared<TLinkNativeBudget>(cancellation,fault==1?1:TLinkNativeDeadline(2),fault==2?32:65536);TLinkNativeBudgetScope scope(parent);
        if(fault==0)cancellation->cancel();NSDictionary *failure=[store queryWithOptions:nil];
        assert([failure[@"error"] isEqual:fault==0?@"log_query_cancelled":fault==1?@"log_query_timeout":@"log_query_output_limit"]);
        assert(TLinkCurrentNativeBudget()==parent);
    }
    for(unsigned fault=1;fault<=3;++fault){encodeFault=fault;
        NSDictionary *failure=[store queryWithOptions:nil];encodeFault=0;
        assert(![failure[@"ok"] boolValue]&&!pending()&&!TLinkCurrentNativeBudget());
    }
    for(unsigned fault=1;fault<=2;++fault){captureFault=fault;
        NSDictionary *failure=[store queryWithOptions:nil];captureFault=0;
        assert([failure[@"error"] isEqual:@"log_query_unavailable"]&&!pending()&&!TLinkCurrentNativeBudget());
    }
    {cancelDuringEncode=std::make_shared<TLinkNativeCancellation>();
        auto parent=std::make_shared<TLinkNativeBudget>(cancelDuringEncode,TLinkNativeDeadline(2),65536);TLinkNativeBudgetScope scope(parent);
        assert([[store queryWithOptions:nil][@"error"] isEqual:@"log_query_cancelled"]&&TLinkCurrentNativeBudget()==parent);cancelDuringEncode.reset();
    }
    TLinkLogStore *other=[TLinkLogStore new];assert(![[other queryWithOptions:nil][@"entries"] count]);
    [store clear];[legacy clear];
    later(^{assert([store.allLines isEqual:legacy.allLines]&&!store.allLines.count&&currentNotifications==6&&legacyNotifications==6);
        assert([query()[@"clearedEntries"] isEqual:@"3"]);store.maximumLineCount=0;legacy.maximumLineCount=0;
        for(unsigned n=0;n<600;++n){NSString *line=[NSString stringWithFormat:@"%u Lỗi thử nghiệm 🚦",n];[store appendLine:line];[legacy appendLine:line];}
        [store appendLine:@"clipboard=private body"];[store appendLine:@"Bearer hidden-token"];
        [store appendLine:[@"x" stringByPaddingToLength:5000 withString:@"🚦ế" startingAtIndex:0]];
        later(^{@autoreleasepool{
            NSDictionary *bounded=query(@{@"maxLines":@200,@"maxBytes":@65536,@"maxScanLines":@512,@"timeoutMs":@250});
            assert([bounded[@"truncated"] boolValue]&&[bounded[@"redactedEntries"] intValue]==2&&[bounded[@"entries"] count]<=200);
            NSData *json=[NSJSONSerialization dataWithJSONObject:bounded options:0 error:nil];NSString *text=[[NSString alloc] initWithData:json encoding:NSUTF8StringEncoding];
            assert(![text containsString:@"private body"]&&![text containsString:@"hidden-token"]);
            for(NSDictionary *row in bounded[@"entries"]){NSString *message=row[@"message"];assert(message.length<=1024&&[message dataUsingEncoding:NSUTF8StringEncoding]);}
            NSDictionary *minimum=query(@{@"maxBytes":@2048});assert(![minimum[@"entries"] count]&&[minimum[@"truncated"] boolValue]);
            assert(store.allLines.count==603);parallelCases();
        }});
    });
}}
int main(){@autoreleasepool{
    TLinkAppleFixtureMainLoop::Completion completion;fixtureCompletion=&completion;
    store=[TLinkLogStore new];legacy=[LegacyLogStore new];store.maximumLineCount=3;legacy.maximumLineCount=3;
    currentObserver=[[NSNotificationCenter defaultCenter] addObserverForName:TLinkLogStoreDidAppendNotification object:store queue:nil usingBlock:^(NSNotification *note){(void)note;assert([NSThread isMainThread]);++currentNotifications;}];
    legacyObserver=[[NSNotificationCenter defaultCenter] addObserverForName:LegacyLogStoreDidAppendNotification object:legacy queue:nil usingBlock:^(NSNotification *note){(void)note;assert([NSThread isMainThread]);++legacyNotifications;}];
    dispatch_async(dispatch_get_main_queue(),^{
        assert([NSThread isMainThread]);
        for(unsigned n=0;n<5;++n){NSString *line=[NSString stringWithFormat:@"entry-%u",n];[store appendLine:line];[legacy appendLine:line];}
        assert(!store.allLines.count);later(^{queryCases();});
    });
    completion.wait(60);fixtureCompletion=nullptr;
    assert(!TLinkDiagnosticLogQuery::pending()&&!TLinkCurrentNativeBudget());
    puts("L2a Foundation passed: current store/query/UI reload, frozen append/allLines/recent/clear parity, actual JSON byte caps, typed filters, Unicode/sensitive suppression, drop/clear counts, native stop/output/deadline, two-query admission, instance isolation, concurrent main-queue handoff and weak coalesced UI refresh. UIKit/device unqualified.");
}}
