#ifndef TLINK_APP_QUERIES_BINDINGS_H
#define TLINK_APP_QUERIES_BINDINGS_H
#include "TLinkAppQueriesDarwin.h"

@protocol TLinkAppQueryActor <NSObject>
- (BOOL)running;
- (NSString *)runId;
- (BOOL)isAborted;
@end
static inline NSDictionary *TLinkAppQueryFailure(NSString *code){return @{@"ok":@NO,@"error":code};}
static inline NSDictionary *TLinkAppQueryCapabilities(BOOL exposed){
    return @{@"schema":@"app_query_v1",@"apiAvailable":@(exposed),@"transport":@"local_script_only",@"remoteSupported":@NO,
        @"runningApps":@"dynamic_partial_provider",@"foregroundSupported":@NO,@"urlHandlerSupported":@NO,@"deviceQualified":@NO};
}
// No fallback to a globally active runtime or parent. The actor and license
// checks run under the same bounded parent as the actual provider operation.
static inline NSDictionary *TLinkInvokeAppQuery(NSDictionary *request,const TLinkNativeBudgetPtr &parent,
    const std::function<bool()> &actorStopped,const std::function<bool()> &authorize){
    @try{try{
        if(!parent||!actorStopped||!authorize)return TLinkAppQueryFailure(@"app_query_context_missing");
        auto budget=std::make_shared<TLinkNativeBudget>(TLinkNativeDeadline(0.5),parent);TLinkNativeBudgetScope scope(budget);
        const auto cancelled=std::make_shared<std::atomic_bool>(false);
        const std::function<bool()> stop=[&]{if(cancelled->load()||actorStopped()){cancelled->store(true);return true;}return false;};
        const auto stopped=[&]()->NSString *{
            if(stop())return @"app_query_cancelled";
            switch(budget->reason()){
                case TLinkNativeStop::Cancelled:return @"app_query_cancelled";case TLinkNativeStop::Deadline:return @"app_query_timeout";
                case TLinkNativeStop::OutputLimit:return @"app_query_response_too_large";default:return nil;
            }
        };
        if(NSString *code=stopped())return TLinkAppQueryFailure(code);
        TLinkAppQueries::BindingAdmission admission;if(!admission)return TLinkAppQueryFailure(@"app_query_busy");
        const bool allowed=authorize();
        if(NSString *code=stopped())return TLinkAppQueryFailure(code);
        if(!allowed)return TLinkAppQueryFailure(@"app_query_license_required");
        return TLinkRunAppQuery(request,TLinkDarwinAppQueryProvider(),stop);
    }catch(...){return TLinkAppQueryFailure(@"app_query_failed");}}@catch(NSException *exception){(void)exception;return TLinkAppQueryFailure(@"app_query_failed");}
}
#endif
