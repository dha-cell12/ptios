#pragma once
#import <Foundation/Foundation.h>
#import <JavaScriptCore/JavaScriptCore.h>
#include "TLinkJSOwnAppReadSession.h"
#include "TLinkJSUIReadinessBindings.h"
#include "TLinkJSOwnAppUISource.h"

namespace TLinkJSSDK { namespace OwnAppRead {
constexpr size_t MaxReplyBytes=65536;
inline U::Code budgetCode(const std::shared_ptr<TLinkNativeBudget> &budget){
    if(budget){
        switch(budget->reason()){
            case TLinkNativeStop::Cancelled:return U::Code::Cancelled;
            case TLinkNativeStop::Deadline:return U::Code::Timeout;
            case TLinkNativeStop::OutputLimit:return U::Code::OutputLimit;
            case TLinkNativeStop::None:break;
        }
    }
    return U::Code::OK;
}
inline NSString *matchName(U::MatchState s){
    switch(s){case U::MatchState::Candidate:return @"candidate";case U::MatchState::Ambiguous:return @"ambiguous";
        case U::MatchState::NoCandidate:return @"absent_in_complete_registered_scope";default:return @"unknown";}
}
inline NSString *observationName(U::WaitState s){
    switch(s){case U::WaitState::Present:return @"present";case U::WaitState::AbsentInCompletePublicScope:return @"absent_in_complete_registered_scope";
        default:return @"unknown";}
}
inline NSDictionary *dispatch(const std::shared_ptr<Session> &session,int operation,int role,double x,double y){
    @autoreleasepool{@try{try{
        if(!session)return U::failure(U::Code::Cancelled);
        if(operation<1||operation>5||role<0||role>8)return U::failure(U::Code::InvalidArgument);
        static_assert(int(Query::Snapshot)==1&&int(Query::Gone)==5,"own-app query ABI");
        static_assert(int(U::Role::Element)==1&&int(U::Role::Button)==2&&int(U::Role::Link)==3&&int(U::Role::Image)==4&&
            int(U::Role::Heading)==5&&int(U::Role::Adjustable)==6&&int(U::Role::SearchField)==7&&int(U::Role::StaticText)==8,"own-app role ABI");
        Query query=static_cast<Query>(operation);NSDictionary *__strong pending=nil;
        auto budget=TLinkCurrentNativeBudget();
        const auto before=budgetCode(budget);if(before!=U::Code::OK)return U::failure(before);
        const auto code=session->read(query,static_cast<U::Role>(role),{x,y},[&](const Result &r){
            NSMutableDictionary *v=[@{@"schema":@"own_app_public_ui_v1",@"scope":@"registered_visible_controls",
                @"coordinateSpace":@"ui-points",@"complete":@(r.snapshot->complete()),@"truncated":@(r.snapshot->truncated()),
                @"hitVerified":@NO,@"deviceQualified":@NO} mutableCopy];
            if(query==Query::Present||query==Query::Gone){
                v[@"state"]=observationName(r.observation);v[@"satisfied"]=@(r.satisfied);
            }else{
                const auto &rows=r.snapshot->rows();
                if(rows.size()>U::MaxRows||r.indexes.size()>rows.size())return U::Code::OutputLimit;
                const size_t count=query==Query::Snapshot?rows.size():r.indexes.size();
                NSMutableArray *result=[NSMutableArray arrayWithCapacity:count];
                for(size_t i=0;i<count;++i){
                    const size_t index=query==Query::Snapshot?i:r.indexes[i];
                    if(index>=rows.size())return U::Code::BackendUnavailable;
                    const auto &row=rows[index];const auto name=U::roleName(row.role);
                    if(!name)return U::Code::BackendUnavailable;
                    [result addObject:@{@"role":[NSString stringWithUTF8String:name],@"bounds":@{@"x":@(row.rect.x),@"y":@(row.rect.y),
                        @"width":@(row.rect.width),@"height":@(row.rect.height)}}];
                }
                v[@"rows"]=[result copy];
                if(query!=Query::Snapshot)v[@"state"]=matchName(r.match);
            }
            NSDictionary *candidate=@{@"ok":@YES,@"code":@"ok",@"value":[v copy]};
            NSData *data=[NSJSONSerialization dataWithJSONObject:candidate options:0 error:nil];
            if(!data||data.length>MaxReplyBytes||(budget&&!budget->outputAllowed(data.length)))return U::Code::OutputLimit;
            pending=candidate;return U::Code::OK;
        });
        if(code!=U::Code::OK)return U::failure(code);
        const auto after=budgetCode(budget);if(after!=U::Code::OK)return U::failure(after);
        return pending?:U::failure(U::Code::BackendUnavailable);
    }catch(...){return U::failure(U::Code::BackendUnavailable);}}@catch(__unused NSException *e){return U::failure(U::Code::BackendUnavailable);}}
}
// Lending is synchronous and explicit. The fresh isolated context starts with no
// network, file, raw device, script loader or existing product globals. Nothing
// here loads or accepts script text. The app supplies its own trusted consumer.
using Consumer=std::function<bool(JSContext *,JSValue *)>;
inline bool withReadAPI(const std::shared_ptr<UILocalHost::Registry> &registry,const U::Owner &owner,
    const U::EndpointPtr &endpoint,const U::Stop &stop,const U::Clock &clock,uint64_t deadline,const Consumer &use){
    if(!NSThread.isMainThread||!use)return false;
    @autoreleasepool{@try{try{
        auto session=Session::open(registry,owner,endpoint,stop,clock,deadline);if(!session)return false;
        struct Retire {std::shared_ptr<Session> value;~Retire(){value->close();}} retire{session};
        JSContext *js=[JSContext new];if(!js)return false;
        __weak JSContext *weakJS=js;const std::weak_ptr<Session> weak=session;
        NSDictionary *(^invoke)(int,int,double,double)=^NSDictionary *(int q,int r,double x,double y){
            JSContext *bound=weakJS;
            if(!NSThread.isMainThread||!bound||JSContext.currentContext!=bound)return U::failure(U::Code::OwnerMismatch);
            return dispatch(weak.lock(),q,r,x,y);
        };
        JSValue *factory=[js evaluateScript:TLinkJSOwnAppUISource()];
        if(!factory||js.exception)return false;
        JSValue *api=[factory callWithArguments:@[[invoke copy]]];
        if(!api||!api.isObject||js.exception)return false;
        if(!session->live())return false;
        if(!use(js,api)||js.exception)return false;
        return session->live();
    }catch(...){return false;}}@catch(__unused NSException *e){return false;}}
}
}}
