#pragma once
#import <Foundation/Foundation.h>
#include "TLinkJSUIBatchCore.h"
#include <mutex>
#include "TLinkJSUISelectorCompatBindings.h"
#include "TLinkJSAXPublicControlBindings.h"
#include "TLinkJSTouchBindings.h"

namespace TLinkJSSDK { namespace UIBatch {
// Only the authority-owning platform may create this scope. The UI batch
// cannot synthesize a process birth, foreground scene, privacy classification
// epoch, or driver mapping from a script-supplied bundle ID.
struct NativeScope {
    U::Context context;
    std::function<U::Code(U::Context &)> live;
    std::function<U::Code(U::Point,Mapping &)> map;
    U::Stop inputAuthority;
    U::Stop foregroundSceneBinding;
    T::DriverPtr driver;
    std::function<U::Code(RasterObservation &)> raster;
    std::function<U::Code(bool &,SceneStage &)> sceneObservation;
};
using ScopeFactory=std::function<U::Code(const U::Owner &,const std::string &,const U::Stop &,NativeScope &)>;
inline Factory nativeFactory(const ScopeFactory &authorize,bool keypadAllowed=false){
    if(!authorize)return {};
    return [authorize,keypadAllowed](const U::Owner &owner,const std::string &bundle,const U::Stop &stop,Session &out){
        NativeScope scope;
        auto code=authorize(owner,bundle,stop,scope);if(code!=U::Code::OK)return code;
        if(!U::sameOwner(owner,scope.context.owner))return U::Code::OwnerMismatch;
        if(scope.context.target!=bundle)return U::Code::ContextChanged;
        auto source=AXPublicControl::NativeSource::open(scope.context,scope.live,stop,code,keypadAllowed);
        if(!source||code!=U::Code::OK)return code==U::Code::OK?U::Code::Unsupported:code;
        Session ready;ready.context=scope.context;ready.endpoint=source->endpoint();
        ready.descriptor=[source](U::Token token,const U::ClassificationProof &proof,U::Role role,const S::Selector &selector,S::Descriptor &result){
            return source->descriptor(token,proof,role,selector,result);};
        if(source->hasHit())ready.hit=[source](U::Token token,U::Point point,U::HitProof &result){
            return source->verifyHit(token,point,result);};
        ready.map=std::move(scope.map);ready.inputAuthority=std::move(scope.inputAuthority);ready.driver=std::move(scope.driver);
        ready.foregroundSceneBinding=std::move(scope.foregroundSceneBinding);
        ready.raster=std::move(scope.raster);ready.sceneObservation=std::move(scope.sceneObservation);
        out=std::move(ready);return U::Code::OK;
    };
}
// Platform-owned registration only. The shipping default remains empty.
// Registration is not authorization for each target/run; that proof is joined
// by nativeFactory for every observation and every effect.
struct Registered {
    std::string platform;
    ScopeFactory authorize;
    ScopeFactory authorizeEffect; // explicit effect candidate, never a read-route fallback
    std::function<U::Code(Operation)> available;
    // Optional live authority check only, used after the factory has
    // verified and pinned the AXRuntime ABI for this exact observation.
    std::function<U::Code(Operation)> liveAuthority;
};
using RegisteredPtr=std::shared_ptr<const Registered>;
inline std::mutex &registrationMutex(){static std::mutex lock;return lock;}
inline RegisteredPtr &registrationSlot(){static RegisteredPtr slot;return slot;}
inline bool operation(Operation op){
    return op==Operation::UISnapshot||op==Operation::UIFind||op==Operation::UIAt||op==Operation::UITap||
        op==Operation::WaitElement||op==Operation::WaitElementGone;
}
inline void installNativeScope(Registered registration){
    std::lock_guard<std::mutex> lock(registrationMutex());
    registrationSlot()=std::make_shared<const Registered>(std::move(registration));
}
inline RegisteredPtr registered(NSString *platform,NSString *execution){
    if(![execution isEqual:@"native"])return {};
    std::lock_guard<std::mutex> lock(registrationMutex());
    const auto entry=registrationSlot();
    if(!entry||!entry->authorize||!entry->available||entry->platform!=(platform.UTF8String?:""))return {};
    return entry;
}
inline bool liveRegistration(const RegisteredPtr &entry){
    std::lock_guard<std::mutex> lock(registrationMutex());return entry&&entry==registrationSlot();
}
inline U::Code availability(const RegisteredPtr &entry,Operation op){
    if(!operation(op)||!entry||!liveRegistration(entry)||(op==Operation::UITap&&!entry->authorizeEffect))return U::Code::Unsupported;
    try{return entry->available(op);}catch(...){return U::Code::BackendUnavailable;}
}
inline Factory registeredFactory(const RegisteredPtr &entry,Operation op,bool keypadAllowed=false){
    if(!entry||!operation(op))return {};
    return nativeFactory([entry,op](const U::Owner &owner,const std::string &bundle,const U::Stop &stop,NativeScope &out){
        auto code=availability(entry,op);if(code!=U::Code::OK)return code;
        const auto &factory=op==Operation::UITap?entry->authorizeEffect:entry->authorize;
        if(!factory)return U::Code::Unsupported;
        code=factory(owner,bundle,stop,out);if(code!=U::Code::OK)return code;
        auto live=out.live;
        if(!live)return U::Code::Unsupported;
        out.live=[entry,op,live](U::Context &context){
            const auto admitted=[&](){
                if(!liveRegistration(entry))return U::Code::Unsupported;
                return entry->liveAuthority?entry->liveAuthority(op):availability(entry,op);
            };
            auto code=admitted();if(code!=U::Code::OK)return code;
            code=live(context);if(code!=U::Code::OK)return code;
            return admitted();
        };
        return availability(entry,op);
    },keypadAllowed);
}
inline Operation operationForKind(NSString *kind){
    if([kind isEqual:@"snapshot"])return Operation::UISnapshot;
    if([kind isEqual:@"find"])return Operation::UIFind;
    if([kind isEqual:@"at"])return Operation::UIAt;
    if([kind isEqual:@"tap"])return Operation::UITap;
    if([kind isEqual:@"waitElement"])return Operation::WaitElement;
    if([kind isEqual:@"waitElementGone"])return Operation::WaitElementGone;
    return Operation::RuntimeInfo; // not a UI operation; rejected
}
inline U::Code stopName(NSString *code){
    if(!code)return U::Code::OK;
    for(auto candidate:{U::Code::Cancelled,U::Code::Timeout,U::Code::OutputLimit,U::Code::PermissionDenied,
        U::Code::OwnerMismatch,U::Code::ContextChanged,U::Code::BackendUnavailable})
        if([code isEqual:[NSString stringWithUTF8String:U::codeName(candidate)]])return candidate;
    return U::Code::PermissionDenied;
}
inline bool request(NSString *kind,id targetValue,id options,Request &out){
    if(![targetValue isKindOfClass:NSString.class])return false;
    NSString *bundle=targetValue;
    if(!bundle.length||bundle.length>255)return false;
    NSData *bytes=[bundle dataUsingEncoding:NSUTF8StringEncoding];if(!bytes||bytes.length>255)return false;
    Request parsed;parsed.bundle.assign((const char *)bytes.bytes,bytes.length);
    if(!target(parsed.bundle))return false;
    if([kind isEqual:@"snapshot"]){if(options!=nil&&options!=NSNull.null)return false;parsed.kind=Kind::Snapshot;}
    else if([kind isEqual:@"at"]){
        parsed.kind=Kind::At;
        if(![options isKindOfClass:NSDictionary.class]||[options count]!=3||![options[@"space"] isEqual:@"ui-points"]||
            !T::number(options[@"x"],parsed.point.x)||!T::number(options[@"y"],parsed.point.y))return false;
    }else{
        if([kind isEqual:@"find"])parsed.kind=Kind::Find;
        else if([kind isEqual:@"tap"])parsed.kind=Kind::Tap;
        else if([kind isEqual:@"waitElement"])parsed.kind=Kind::WaitElement;
        else if([kind isEqual:@"waitElementGone"])parsed.kind=Kind::WaitElementGone;
        else return false;
        if(!S::parse(options,parsed.selector))return false;
    }
    out=std::move(parsed);return true;
}
inline NSDictionary *rowJSON(const U::PublicRow &row,size_t index){
    return @{@"index":@(index),@"role":[NSString stringWithUTF8String:U::roleName(row.role)],
        @"bounds":@{@"x":@(row.rect.x),@"y":@(row.rect.y),@"width":@(row.rect.width),@"height":@(row.rect.height)}};
}
inline NSArray *coverageReasons(const U::SnapshotPtr &snapshot){
    NSMutableArray *reasons=[NSMutableArray array];
    const auto bits=snapshot->coverage();
    if(bits&U::coverageBit(U::Coverage::Source))[reasons addObject:@"source_end_unverified"];
    if(bits&U::coverageBit(U::Coverage::Classification))[reasons addObject:@"classification_unverified"];
    if(bits&U::coverageBit(U::Coverage::Geometry))[reasons addObject:@"geometry_unverified"];
    if(bits&U::coverageBit(U::Coverage::ExclusionChanged))[reasons addObject:@"exclusion_changed"];
    if(bits&U::coverageBit(U::Coverage::MembershipChanged))[reasons addObject:@"membership_changed"];
    if(bits&U::coverageBit(U::Coverage::Bound))[reasons addObject:@"scan_bound"];
    if(bits&U::coverageBit(U::Coverage::Witness))[reasons addObject:@"positive_witness_only"];
    if(bits&U::coverageBit(U::Coverage::TraitUnavailable))[reasons addObject:@"trait_unavailable"];
    if(bits&U::coverageBit(U::Coverage::UnrecognizedTrait))[reasons addObject:@"trait_unrecognized"];
    if(bits&U::coverageBit(U::Coverage::AmbiguousRole))[reasons addObject:@"role_ambiguous"];
    if(bits&U::coverageBit(U::Coverage::KeypadUnverified))[reasons addObject:@"keypad_unverified"];
    return [reasons copy];
}
inline NSDictionary *box(Kind kind,const Result &result,const U::Stop &stop,const U::Clock &clock){
    if(result.code!=U::Code::OK)return U::failure(result.code);
    // An uncertain already-issued effect must never be replaced with an
    // ordinary observation error or replayed due to a late lifecycle stop.
    if(kind==Kind::Tap)return T::reply(result.effect);
    U::Guard guard(result.context,result.endpoint,stop,clock);
    auto code=U::rejoin(result.snapshot,result.context,result.endpoint,guard);if(code!=U::Code::OK)return U::failure(code);
    const auto &rows=result.snapshot->rows();
    NSMutableDictionary *body=[@{@"schema":@"sdk_v2_ui_observation_v1",@"generation":@(result.generation),
        @"coordinateSpace":@"ui-points",@"scope":result.context.scope==U::Scope::Scene?@"foreground_scene":@"foreground_process",@"deviceQualified":@NO,@"atomic":@NO} mutableCopy];
    body[@"coverageReasons"]=coverageReasons(result.snapshot);
    if(kind==Kind::Snapshot){
        NSMutableArray *items=[NSMutableArray arrayWithCapacity:rows.size()];
        for(size_t i=0;i<rows.size();++i)[items addObject:rowJSON(rows[i],i)];
        body[@"rows"]=[items copy];body[@"completePublicScope"]=@(result.snapshot->complete());
        body[@"truncated"]=@(result.snapshot->truncated());
    }else if(kind==Kind::Find){
        body[@"state"]=result.found.state==S::State::Present?@"present":
            result.found.state==S::State::AbsentInCompleteScope?@"absent_in_complete_scope":@"unknown";
        body[@"complete"]=@(result.found.countComplete);
        body[@"selectorFieldsKnown"]=@(result.found.selectorFieldsKnown);
        if(result.found.countComplete)body[@"matchCount"]=@(result.found.matchCount);
        if(result.found.selectedRow<rows.size())body[@"candidate"]=rowJSON(rows[result.found.selectedRow],result.found.selectedRow);
        else if(result.found.observedRow<rows.size()&&result.found.state==S::State::Present){
            body[@"observedCandidate"]=rowJSON(rows[result.found.observedRow],result.found.observedRow);
            body[@"ordinalVerified"]=@NO;
        }
    }else if(kind==Kind::At){
        body[@"state"]=result.at.state==U::MatchState::Candidate?@"candidate":result.at.state==U::MatchState::Ambiguous?
            @"ambiguous":result.at.state==U::MatchState::NoCandidate?@"absent_in_complete_scope":@"unknown";
        body[@"complete"]=@(result.snapshot->complete());body[@"hitVerified"]=@(result.hitVerified);
        body[@"inputRasterObserved"]=@(result.inputRasterObserved);body[@"inputPointExact"]=@(result.inputPointExact);
        body[@"inputMappingVerified"]=@NO;body[@"sceneObserved"]=@(result.sceneObserved);
        body[@"sceneStage"]=[NSString stringWithUTF8String:sceneStageName(result.sceneStage)];
        if(result.at.state==U::MatchState::Candidate&&result.at.indexes.size()==1&&result.at.indexes[0]<rows.size())
            body[@"candidate"]=rowJSON(rows[result.at.indexes[0]],result.at.indexes[0]);
    }else{
        if(!result.found.snapshot)return U::failure(U::Code::Unverified);
        body[@"state"]=result.wait.state==U::WaitState::Present?@"present":
            result.wait.state==U::WaitState::AbsentInCompletePublicScope?@"absent_in_complete_scope":@"unknown";
        body[@"complete"]=@(result.found.countComplete);
        body[@"selectorFieldsKnown"]=@(result.found.selectorFieldsKnown);
    }
    NSDictionary *reply=@{@"ok":@YES,@"code":@"ok",@"value":[body copy]};
    NSData *data=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];
    auto budget=TLinkCurrentNativeBudget();
    if(!data||data.length>U::MaxSnapshotReplyBytes||!budget||!budget->outputAllowed(data.length))return U::failure(U::Code::OutputLimit);
    code=U::rejoin(result.snapshot,result.context,result.endpoint,guard);
    return code==U::Code::OK?reply:U::failure(code);
}
inline NSDictionary *invoke(NSString *kind,id targetValue,id options,const U::Owner &owner,
    const Factory &factory,const U::Stop &stop,uint64_t absoluteNs=0){
    @autoreleasepool{@try{try{
        Request parsed;if(!request(kind,targetValue,options,parsed))return U::failure(U::Code::InvalidArgument);
        auto parent=TLinkCurrentNativeBudget();
        auto deadline=TLinkNativeDeadline(5);
        if(absoluteNs)deadline=std::min(deadline,absoluteNs);
        auto budget=parent?std::make_shared<TLinkNativeBudget>(deadline,parent):
            std::make_shared<TLinkNativeBudget>(nullptr,deadline,U::MaxSnapshotReplyBytes);
        TLinkNativeBudgetScope bound(budget);
        const U::Stop check=[&](){
            if(!stop)return U::Code::Cancelled;
            const auto code=stop();if(code!=U::Code::OK)return code;
            switch(budget->reason()){
                case TLinkNativeStop::None:return U::Code::OK;case TLinkNativeStop::Cancelled:return U::Code::Cancelled;
                case TLinkNativeStop::Deadline:return U::Code::Timeout;case TLinkNativeStop::OutputLimit:return U::Code::OutputLimit;
            }return U::Code::BackendUnavailable;
        };
        const U::Clock clock=[]{return TLinkNativeNowNs()/1000000;};
        const auto result=run(owner,parsed,factory,S::nativeMatcher(parsed.selector),check,clock);
        return box(parsed.kind,result,check,clock);
    }catch(...){return U::failure(U::Code::BackendUnavailable);}}
    @catch(__unused NSException *e){return U::failure(U::Code::BackendUnavailable);}}
}
}}
