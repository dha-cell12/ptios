#ifndef TLINK_APP_QUERIES_NATIVE_H
#define TLINK_APP_QUERIES_NATIVE_H
#include "TLinkAppQueries.h"
#include "TLinkNativeBudget.h"
#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#include <cmath>
#include <functional>

// Candidate-only provider boundary; no runtime/wire/JS route is registered.
// A provider must use the existing runtime's app backend, obey stop(), bound
// individual strings, stop on rows.add()==false, and corroborate identities.
// It must not launch, scan arbitrary paths/processes or enumerate URL schemes.
// Callbacks are synchronous and must not retain observations, query or stop.
struct TLinkAppQueryProvider {
    void *context=nullptr;
    TLinkAppQueries::Support runningSupport=TLinkAppQueries::Support::Unsupported;
    TLinkAppQueries::Support handlerSupport=TLinkAppQueries::Support::Unsupported;
    void (*running)(void *,TLinkAppQueries::RunningObservation &,const std::function<bool()> &)=nullptr;
    void (*handlers)(void *,const std::string &,TLinkAppQueries::HandlerObservation &,const std::function<bool()> &)=nullptr;
};
// The request contract requires an exact integer, not a decimal fraction
// rounded to an integer by the NSNumber/double bridge.
static inline bool TLinkAppQueryLimit(id value,size_t &out){
    if(![value isKindOfClass:NSNumber.class])return false;
    if([value isKindOfClass:NSDecimalNumber.class]){
        const NSDecimal actual=[(NSDecimalNumber *)value decimalValue];
        if(NSDecimalIsNotANumber(&actual))return false;
        const double number=[value doubleValue];
        if(!std::isfinite(number)||number<1||number>TLinkAppQueries::MaxItems||std::floor(number)!=number)return false;
        const size_t candidate=size_t(number);
        const NSDecimal exact=[[NSDecimalNumber decimalNumberWithMantissa:candidate exponent:0 isNegative:NO] decimalValue];
        if(NSDecimalCompare(&actual,&exact)!=NSOrderedSame)return false;
        out=candidate;return true;
    }
    if(CFGetTypeID((__bridge CFTypeRef)value)==CFBooleanGetTypeID()||
        !std::isfinite([value doubleValue])||[value compare:@1]==NSOrderedAscending||
        [value compare:@(TLinkAppQueries::MaxItems)]==NSOrderedDescending)return false;
    const size_t candidate=[value unsignedIntegerValue];
    if(![value isEqual:@(candidate)])return false;
    out=candidate;return true;
}
static inline NSDictionary *TLinkRunAppQuery(id request,const TLinkAppQueryProvider &provider,const std::function<bool()> &actorStopped){
    using namespace TLinkAppQueries;
    const auto fail=[](NSString *code)->NSDictionary *{return @{@"ok":@NO,@"error":code};};
    @try{try{
        if(![request isKindOfClass:NSDictionary.class]||[request count]>3)return fail(@"app_query_invalid_request");
        id inputOperation=request[@"operation"],limitValue=request[@"limit"];bool lookup=[inputOperation isEqual:@"urlHandler"],inventory=[inputOperation isEqual:@"running"];
        if(![inputOperation isKindOfClass:NSString.class]||(!lookup&&!inventory))return fail(@"app_query_invalid_request");
        NSString *operation=inventory?@"running":@"urlHandler";
        for(id key in request)if(![key isKindOfClass:NSString.class]||![@[@"operation",@"limit",@"url"] containsObject:key])return fail(@"app_query_invalid_request");
        size_t limit=MaxItems;
        if(limitValue&&!TLinkAppQueryLimit(limitValue,limit))return fail(@"app_query_invalid_request");
        std::string query;
        if(lookup){id url=request[@"url"];
            if(![url isKindOfClass:NSString.class]||[url length]==0||[url length]>MaxURL)return fail(@"app_query_invalid_request");
            NSData *bytes=[url dataUsingEncoding:NSASCIIStringEncoding allowLossyConversion:NO];
            if(!bytes||!scheme(std::string(static_cast<const char *>(bytes.bytes),bytes.length),query))return fail(@"app_query_invalid_request");
        }else if(request[@"url"])return fail(@"app_query_invalid_request");
        const auto parent=TLinkCurrentNativeBudget();if(!parent||!actorStopped)return fail(@"app_query_context_missing");
        auto budget=std::make_shared<TLinkNativeBudget>(TLinkNativeDeadline(0.5),parent);TLinkNativeBudgetScope scope(budget);
        const auto actorCancelled=std::make_shared<std::atomic_bool>(false);
        NSString *(^stopCode)(void)=^{
            if(actorCancelled->load()||actorStopped()){actorCancelled->store(true);return @"app_query_cancelled";}
            switch(budget->reason()){
                case TLinkNativeStop::Cancelled:return @"app_query_cancelled";case TLinkNativeStop::Deadline:return @"app_query_timeout";
                case TLinkNativeStop::OutputLimit:return @"app_query_response_too_large";default:return (NSString *)nil;
            }
        };
        if(NSString *code=stopCode())return fail(code);
        Admission admission;if(!admission)return fail(@"app_query_busy");
        const uint64_t start=TLinkNativeNowNs()/1000000;
        auto support=inventory?provider.runningSupport:provider.handlerSupport;
        NSMutableArray *items=[NSMutableArray array];size_t rejected=0,ambiguous=0;bool truncated=false,foregroundStable=false;
        const std::function<bool()> stop=[&]{return stopCode()!=nil;};
        if(support==Support::Reported){
            if(inventory){
                if(!provider.running)return fail(@"app_query_provider_invalid");
                RunningObservation raw;provider.running(provider.context,raw,stop);
                if(NSString *code=stopCode())return fail(code);
                support=raw.support;
                const auto normalized=support==Support::Reported?running(raw,limit):Inventory{};rejected=normalized.rejected;ambiguous=normalized.ambiguous;
                truncated=normalized.truncated;foregroundStable=normalized.foregroundStable;
                for(const auto &app:normalized.apps)[items addObject:@{@"bundleId":[NSString stringWithUTF8String:app.bundleId.c_str()],@"pid":@(app.pid),
                    @"executable":[NSString stringWithUTF8String:app.executableName.c_str()],@"identityStatus":@"corroborated_observation",@"verified":@NO,
                    @"state":app.visibility==Visibility::Foreground?@"foreground_reported":app.visibility==Visibility::Background?@"background_reported":@"unknown"}];
            }else{
                if(!provider.handlers)return fail(@"app_query_provider_invalid");
                HandlerObservation raw;provider.handlers(provider.context,query,raw,stop);
                if(NSString *code=stopCode())return fail(code);
                support=raw.support;
                const auto normalized=support==Support::Reported?handlers(raw,query,limit):Handlers{};rejected=normalized.rejected;truncated=normalized.truncated;
                for(const auto &bid:normalized.bundles)[items addObject:@{@"bundleId":[NSString stringWithUTF8String:bid.c_str()],@"association":@"scheme_reported",@"verified":@NO}];
            }
        }
        const uint64_t finish=TLinkNativeNowNs()/1000000;if(finish<start)return fail(@"app_query_clock_invalid");
        NSMutableDictionary *result=[@{@"schema":@"app_query_v1",@"version":@1,@"operation":operation,
            @"status":support==Support::Reported?@"partial":support==Support::Unavailable?@"unavailable":@"unsupported",
            @"complete":@NO,@"verified":@NO,@"deviceQualified":@NO,@"atomic":@NO,@"cache":@"none",@"readOnly":@YES,
            @"source":support==Support::Reported?@"caller_app_backend_observation":@"no_observation",@"startedMonoMs":@(start),@"completedMonoMs":@(finish),
            @"items":items,@"rejectedCount":@(rejected),@"ambiguousCount":@(ambiguous),@"truncated":@(truncated),
            @"warnings":@[@"incomplete_observation_not_absence",@"identity_checks_are_not_atomic",@"provider_metadata_not_independent_verification",@"device_qualification_pending"]} mutableCopy];
        if(lookup){result[@"scheme"]=[NSString stringWithUTF8String:query.c_str()];result[@"lookupScope"]=@"scheme_only";
            result[@"canHandle"]=items.count?(id)@YES:[NSNull null];result[@"launchability"]=@"unknown";}
        else result[@"foregroundStable"]=@(foregroundStable);
        if(NSString *code=stopCode())return fail(code);
        NSDictionary *reply=@{@"ok":@YES,@"query":result};
        NSData *json=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];
        if(!json||json.length>32768||!budget->outputAllowed(json.length))return fail(@"app_query_response_too_large");
        if(NSString *code=stopCode())return fail(code);
        return reply;
    }catch(...){return fail(@"app_query_failed");}}@catch(NSException *exception){(void)exception;return fail(@"app_query_failed");}
}
#endif
