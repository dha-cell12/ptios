#include "../shared/TLinkScreenDescribeNative.h"
#include <cassert>
#include <cstdio>
#include <stdexcept>
struct DescribeFixture {
    unsigned captures=0,releases=0,ocr=0,contexts=0;
    bool live=false,switchApp=false,switchPid=false,rotation=false,incomplete=false,unsupported=false;
    bool timeoutOCR=false,cancelFinal=false,expire=false,largeAX=false,throwCapture=false,throwRetain=false;
    std::shared_ptr<TLinkNativeCancellation> cancellation;
    NSString *screen=@"FRAME A",*stored=nil;
    NSDictionary *invoke(NSString *operation,NSDictionary *arguments,const TLinkNativeBudgetPtr &budget){
        if([operation isEqual:@"capture"]){
            ++captures;live=true;stored=screen;auto lease=TLinkScreenDescribe::takeCapture();assert(lease);lease->set(7);
            if(throwCapture)throw std::runtime_error("after publication");
            return @{@"ok":@YES,@"width":@8,@"height":@8};
        }
        if([operation isEqual:@"retain"]){if(throwRetain)[NSException raise:@"RetainFault" format:@"injected"];return @{@"ok":@YES};}
        if([operation isEqual:@"validate"])return @{@"ok":@YES};
        if([operation isEqual:@"context"]){++contexts;return @{@"ok":@YES,@"bundle_id":switchApp&&contexts>1?@"other":@"testhost",@"pid":switchPid&&contexts>1?@13:@12,@"generation":@1,@"source":largeAX?[@"s" stringByPaddingToLength:160 withString:@"s" startingAtIndex:0]:@"fixture"};}
        if([operation isEqual:@"geometry"]){
            if(arguments[@"frameId"]&&expire&&contexts>1)return TLinkDescribeFailure(@"frame_not_found");
            NSDictionary *geometry=@{@"schema":@"screen_geometry_v2",@"sampleVerified":@YES,@"generation":rotation&&contexts>1?@2:@1,@"verified":@NO,@"orientation":@"unknown",
                @"frameId":arguments[@"frameId"]?:@0,@"pixelsVerified":@(arguments[@"frameId"]!=nil),@"capturePixels":@{@"width":@8,@"height":@8}};
            return @{@"ok":@YES,@"geometry":geometry};
        }
        if([operation isEqual:@"ax"]){
            screen=@"FRAME B";
            if(unsupported)return TLinkDescribeFailure(@"ui_backend_unavailable");
            NSMutableArray *rows=[NSMutableArray array];
            for(unsigned i=0;i<(largeAX?8U:1U);++i)[rows addObject:@{@"label":largeAX?[@"x" stringByPaddingToLength:550 withString:@"x" startingAtIndex:0]:@"FRAME A",@"value":@"fixture",@"frame":@{@"x":@0,@"y":@0,@"width":@8,@"height":@8}}];
            return @{@"ok":@YES,@"bundle_id":@"testhost",@"pid":@12,@"partial":@(incomplete),@"truncated":@NO,@"elements":rows};
        }
        if([operation isEqual:@"ocr"]){
            ++ocr;assert([arguments[@"frameId"] intValue]==7&&live&&[stored isEqual:@"FRAME A"]&&[screen isEqual:@"FRAME B"]);
            if(timeoutOCR){budget->waitNs(100000000);return TLinkDescribeFailure(@"ocr_timeout");}
            if(cancelFinal)cancellation->cancel();
            return @{@"ok":@YES,@"text":stored,@"confidence":@99};
        }
        return TLinkDescribeFailure(@"unsupported");
    }
    NSDictionary *run(NSDictionary *options=@{}){
        cancellation=std::make_shared<TLinkNativeCancellation>();auto parent=std::make_shared<TLinkNativeBudget>(cancellation,TLinkNativeDeadline(5),131072);
        TLinkNativeBudgetScope scope(parent);
        NSDictionary *reply=TLinkDescribeRun(options,@"fixture",[&](NSString *operation,NSDictionary *arguments,const TLinkNativeBudgetPtr &budget){return invoke(operation,arguments,budget);},[&](uint32_t identifier,const std::shared_ptr<const void> &snapshot){
            (void)snapshot;
            assert(identifier==7&&TLinkCurrentNativeBudget()->cleanup()&&!TLinkNativeStopped());live=false;++releases;return true;
        });
        assert(TLinkCurrentNativeBudget()==parent&&!TLinkScreenDescribe::captureSlot());return reply;
    }
};
int main(){@autoreleasepool{
    TLinkScreenDescribe::Options options;NSString *lang=nil;
    for(id invalid in @[@[],@{@"frameId":@1},@{@"timeoutMs":@YES},@{@"maxOutputBytes":@8191},@{@"ocr":@1},@{@"ocrLanguage":@"eng;;bad"},@{@"retainFrame":@"yes"}])assert(!TLinkDescribeOptions(invalid,options,&lang));
    DescribeFixture good;NSDictionary *reply=good.run(@{@"ocr":@YES});
    assert([reply[@"ok"] boolValue]&&[reply[@"ocr"][@"text"] isEqual:@"FRAME A"]&&good.captures==1&&good.ocr==1&&good.releases==1&&!good.live);
    assert(![reply[@"atomic"] boolValue]&&![reply[@"uiStateVerified"] boolValue]&&[reply[@"status"] isEqual:@"partial"]);
    DescribeFixture timeout;timeout.timeoutOCR=true;reply=timeout.run(@{@"ocr":@YES,@"ocrTimeoutMs":@25});
    assert([reply[@"ok"] boolValue]&&[reply[@"capture"][@"ok"] boolValue]&&[reply[@"ax"][@"ok"] boolValue]&&![reply[@"ocr"][@"ok"] boolValue]&&timeout.releases==1);
    for(unsigned fault=0;fault<8;++fault){DescribeFixture fixture;
        fixture.switchApp=fault==0;fixture.switchPid=fault==1;fixture.rotation=fault==2;fixture.incomplete=fault==3;
        fixture.unsupported=fault==4;fixture.expire=fault==5;fixture.throwCapture=fault==6;fixture.cancelFinal=fault==7;
        reply=fixture.run(@{@"ocr":@YES});assert(fixture.releases==1&&!fixture.live);
        if(fault<3)assert([reply[@"status"] isEqual:@"context_changed"]);
        if(fault==3)assert([reply[@"ax"][@"partial"] boolValue]);
        if(fault>=5)assert(![reply[@"ok"] boolValue]);
    }
    DescribeFixture retained;reply=retained.run(@{@"retainFrame":@YES});assert([reply[@"ok"] boolValue]&&retained.live&&retained.releases==0);
    DescribeFixture retainFault;retainFault.throwRetain=true;reply=retainFault.run(@{@"retainFrame":@YES});assert(![reply[@"ok"] boolValue]&&!retainFault.live&&retainFault.releases==1);
    DescribeFixture large;large.largeAX=true;reply=large.run(@{@"maxOutputBytes":@8192});
    assert([reply[@"ok"] boolValue]&&large.releases==1);NSData *encoded=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];assert(encoded.length<=8192&&[reply[@"truncated"] boolValue]);
    assert(!TLinkScreenDescribe::pending().load());
    puts("D1 Foundation passed: actual shared native orchestrator/streaming serializer, one frame A after screen B, optional OCR timeout, app/PID/geometry change, AX partial/unsupported, stop/expiry/throw/retain rollback and bounded output. Providers doubled; device NOT qualified.");
}}
