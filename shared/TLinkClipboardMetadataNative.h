#ifndef TLINK_CLIPBOARD_METADATA_NATIVE_H
#define TLINK_CLIPBOARD_METADATA_NATIVE_H
#include "TLinkClipboardMetadata.h"
#include "TLinkNativeDispatch.h"
#import <Foundation/Foundation.h>
#include <functional>
#include <cstring>

@protocol TLinkClipboardMetadataBoard<NSObject>
- (NSInteger)changeCount;
- (NSInteger)numberOfItems;
- (NSArray *)pasteboardTypes;
@end
@protocol TLinkClipboardMetadataFactory<NSObject>
+ (id)generalPasteboard;
@end
using TLinkClipboardMetadataPolicy=std::function<TLinkClipboardMetadata::Access()>;
using TLinkClipboardMetadataAcquire=id(*)(void *);
// There is no request-provided permission bit, default foreground assumption,
// daemon fallback or runtime activation. A trusted native policy is mandatory.
static inline bool TLinkClipboardMetadataMethod(id object,SEL selector,const char *encoding){
    if(!object||![object respondsToSelector:selector])return false;
    NSMethodSignature *signature=[object methodSignatureForSelector:selector];
    if(!signature||signature.numberOfArguments!=2)return false;
    const char *type=signature.methodReturnType;while(type&&*type&&strchr("rnNoORV",*type))++type;
    return type&&strcmp(type,encoding)==0;
}
static inline id TLinkClipboardMetadataDefaultBoard(void *){
    Class factory=NSClassFromString(@"UIPasteboard");
    if(!TLinkClipboardMetadataMethod(factory,@selector(generalPasteboard),@encode(id)))return nil;
    return [(Class<TLinkClipboardMetadataFactory>)factory generalPasteboard];
}
static inline TLinkClipboardMetadata::Raw TLinkReadClipboardMetadata(const TLinkClipboardMetadataPolicy &policy,
    const std::function<bool()> &stop,TLinkClipboardMetadataAcquire acquire,void *context){
    using namespace TLinkClipboardMetadata;Raw raw;
    @autoreleasepool{@try{try{
        if(!NSThread.isMainThread||!policy||!stop||!acquire){raw.availability=State::Unsupported;return raw;}
        const auto allowed=[&]{if(stop()){raw.availability=State::Unavailable;return false;}const auto decision=policy();raw.availability=state(decision);
            if(stop()){raw.availability=State::Unavailable;return false;}return decision==Access::Allowed;};
        if(!allowed())return raw;
        id<TLinkClipboardMetadataBoard> board=acquire(context);
        if(!allowed())return raw;
        if(!board){raw.availability=State::Unavailable;return raw;}
        if(!TLinkClipboardMetadataMethod(board,@selector(changeCount),@encode(NSInteger))||
            !TLinkClipboardMetadataMethod(board,@selector(numberOfItems),@encode(NSInteger))||
            !TLinkClipboardMetadataMethod(board,@selector(pasteboardTypes),@encode(id))){raw.availability=State::Unsupported;return raw;}
        if(!allowed())return raw;raw.generationBefore=[board changeCount];
        raw.observed=true;
        if(raw.generationBefore<0){raw.availability=State::Unavailable;return raw;}
        if(!allowed())return raw;raw.itemsBefore=[board numberOfItems];
        if(raw.itemsBefore<0||raw.itemsBefore>MaxItems){raw.availability=State::Unavailable;return raw;}
        if(!allowed())return raw;id representations=[board pasteboardTypes];
        if(!allowed())return raw;
        if(![representations isKindOfClass:NSArray.class]||[representations count]>MaxTypes){raw.availability=State::Unavailable;return raw;}
        raw.typeCount=[representations count];raw.typesKnown=true;
        for(id type in representations){@autoreleasepool{
            if(!allowed())return raw;
            if(![type isKindOfClass:NSString.class]||![type length]){raw.typesKnown=false;break;}
            Kind kind=Other;
            if([type length]<=MaxTypeLength){size_t count=0;const auto entries=types(count);
                for(size_t i=0;i<count;++i)if([type isEqualToString:[NSString stringWithUTF8String:entries[i].identifier]]){kind=entries[i].kind;break;}}
            raw.kinds|=kind;
        }}
        if(!allowed())return raw;raw.itemsAfter=[board numberOfItems];
        if(!allowed())return raw;raw.generationAfter=[board changeCount];raw.generationKnown=true;
        (void)allowed();return raw;
    }catch(...){raw.availability=State::Unavailable;return raw;}}@catch(NSException *exception){(void)exception;raw.availability=State::Unavailable;return raw;}}
}
static inline NSDictionary *TLinkClipboardMetadataResult(const TLinkClipboardMetadata::Raw &raw,uint64_t start,uint64_t finish){
    using namespace TLinkClipboardMetadata;const auto value=normalize(raw);NSMutableArray *kinds=[NSMutableArray array];
    if(value.metadataKnown){size_t count=0;const auto entries=labels(count);for(size_t i=0;i<count;++i)
        if(value.kinds&entries[i].bit)[kinds addObject:[NSString stringWithUTF8String:entries[i].name]];}
    const auto decimal=[](uint64_t number){return [NSString stringWithUTF8String:std::to_string(number).c_str()];};
    return @{@"schema":@"clipboard_info_v1",@"version":@1,@"status":@"partial",@"availability":[NSString stringWithUTF8String:name(value.availability)],
        @"readOnly":@YES,@"complete":@NO,@"atomic":@NO,@"cache":@"none",@"verified":@NO,@"deviceQualified":@NO,@"contentIncluded":@NO,@"rawTypeIdentifiersIncluded":@NO,
        @"source":value.observed?@"UIPasteboard_metadata_only":@"not_observed",@"accessPolicy":@"explicit_native_caller_gate_required",
        @"typeScope":@"first_item",@"representationKinds":kinds,@"representationKindsKnown":@(value.kindsKnown),
        @"changeCount":value.metadataKnown?(id)decimal(value.generation):NSNull.null,@"itemCount":value.metadataKnown?(id)decimal(value.items):NSNull.null,
        @"reportedEmpty":value.metadataKnown?(id)@(value.items==0):NSNull.null,
        @"consistency":value.metadataKnown?@"samples_agree":value.availability==State::Inconsistent?@"inconsistent":@"unknown",
        @"samplesAgree":value.metadataKnown?(id)@YES:value.availability==State::Inconsistent?(id)@NO:NSNull.null,
        @"imageDimensions":@{@"status":@"unsupported",@"value":NSNull.null,@"reason":@"image_content_not_read"},
        @"postWriteVerification":@"not_performed_no_owned_write_receipt",@"startedMonoMs":@(start),@"completedMonoMs":@(finish),
        @"warnings":@[@"change_count_can_be_batched_or_reset",@"stable_metadata_is_not_content_equality",@"first_item_types_only",@"device_qualification_pending"]};
}
static inline NSDictionary *TLinkRunClipboardMetadata(const std::function<bool()> &actorStopped,
    const TLinkClipboardMetadataPolicy &policy={},TLinkClipboardMetadataAcquire acquire=TLinkClipboardMetadataDefaultBoard,void *context=nullptr){
    const auto fail=[](NSString *code){return @{@"ok":@NO,@"error":code};};
    @try{try{
        auto parent=TLinkCurrentNativeBudget();if(!parent||!actorStopped||!acquire)return fail(@"clipboard_info_context_missing");
        auto budget=std::make_shared<TLinkNativeBudget>(TLinkNativeDeadline(0.25),parent);TLinkNativeBudgetScope scope(budget);
        const auto cancelled=std::make_shared<std::atomic_bool>(false);
        const std::function<bool()> stop=[&]{if(cancelled->load()||actorStopped()){cancelled->store(true);return true;}return false;};
        const auto stopped=[&]()->NSString *{
            if(stop())return @"clipboard_info_cancelled";
            switch(budget->reason()){case TLinkNativeStop::Cancelled:return @"clipboard_info_cancelled";case TLinkNativeStop::Deadline:return @"clipboard_info_timeout";
                case TLinkNativeStop::OutputLimit:return @"clipboard_info_response_too_large";default:return nil;}
        };
        if(NSString *code=stopped())return fail(code);
        TLinkClipboardMetadata::Admission admission;if(!admission)return fail(@"clipboard_info_busy");
        const uint64_t start=TLinkNativeNowNs()/1000000;__block TLinkClipboardMetadata::Raw raw;
        if(!policy)raw.availability=TLinkClipboardMetadata::State::Unsupported;
        else {const auto operation=^{raw=TLinkReadClipboardMetadata(policy,[&]{return stop()||budget->stopped();},acquire,context);};
            if(NSThread.isMainThread)operation();else TLinkNativeDispatchSync(dispatch_get_main_queue(),operation);}
        if(NSString *code=stopped())return fail(code);
        const uint64_t finish=TLinkNativeNowNs()/1000000;if(finish<start)return fail(@"clipboard_info_clock_invalid");
        NSDictionary *reply=@{@"ok":@YES,@"clipboardInfo":TLinkClipboardMetadataResult(raw,start,finish)};
        NSData *json=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];
        if(!json||json.length>4096||!budget->outputAllowed(json.length))return fail(@"clipboard_info_response_too_large");
        if(NSString *code=stopped())return fail(code);return reply;
    }catch(...){return fail(@"clipboard_info_failed");}}@catch(NSException *exception){(void)exception;return fail(@"clipboard_info_failed");}
}
#endif
