#pragma once
#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#include "TLinkJSUISelectorCompatCore.h"
#include "TLinkJSUIReadinessBindings.h"
#include "../TLinkAXSelectorPlan.h"

namespace TLinkJSSDK { namespace UISelectorCompat {
inline bool boolValue(id object,bool &out){
    if(![object isKindOfClass:NSNumber.class]||CFGetTypeID((__bridge CFTypeRef)object)!=CFBooleanGetTypeID())return false;
    out=[object boolValue];return true;
}
inline bool textValue(id object,std::string &out){
    if(![object isKindOfClass:NSString.class]||![object length]||[object length]>MaxPublicFieldBytes)return false;
    NSData *data=[object dataUsingEncoding:NSUTF8StringEncoding allowLossyConversion:NO];
    if(!data||!data.length||data.length>MaxPublicFieldBytes)return false;
    out.assign(static_cast<const char *>(data.bytes),data.length);return boundedText(out);
}
inline bool parse(id input,Selector &out){
    if(![input isKindOfClass:NSDictionary.class])return false;
    NSDictionary *values=input;
    if(!values.count||values.count>8)return false;
    Selector parsed;
    for(id key in values){
        if(![key isKindOfClass:NSString.class])return false;
        id value=values[key];
        if([key isEqual:@"text"]){if(!textValue(value,parsed.text))return false;}
        else if([key isEqual:@"identifier"]){if(!textValue(value,parsed.identifier))return false;}
        else if([key isEqual:@"role"]){
            std::string role;if(!textValue(value,role))return false;
            for(int i=int(U::Role::Element);i<=int(U::Role::StaticText);++i){
                const auto item=static_cast<U::Role>(i);
                if(role==U::roleName(item)){parsed.role=item;break;}
            }
            if(parsed.role==U::Role::Invalid)return false;
        }else if([key isEqual:@"match"]){
            if(![value isKindOfClass:NSString.class])return false;
            if([value isEqual:@"contains"])parsed.mode=Mode::Contains;
            else if([value isEqual:@"exact"])parsed.mode=Mode::Exact;
            else if([value isEqual:@"prefix"])parsed.mode=Mode::Prefix;
            else return false;
        }else if([key isEqual:@"caseSensitive"]){if(!boolValue(value,parsed.caseSensitive))return false;}
        else if([key isEqual:@"visibleOnly"]){if(!boolValue(value,parsed.visibleOnly))return false;}
        else if([key isEqual:@"clickableOnly"]){if(!boolValue(value,parsed.clickableOnly))return false;}
        else if([key isEqual:@"index"]){
            if(![value isKindOfClass:NSNumber.class]||CFGetTypeID((__bridge CFTypeRef)value)==CFBooleanGetTypeID())return false;
            const double n=[value doubleValue];
            if(!std::isfinite(n)||n<0||n>=U::MaxRows||std::floor(n)!=n||
                [value compare:@(NSUInteger(n))]!=NSOrderedSame)return false;
            parsed.index=size_t(n);
        }else return false;
    }
    if(!valid(parsed))return false;
    out=std::move(parsed);return true;
}
inline NSString *foundationText(const std::string &text){
    if(text.empty())return @"";
    return [[NSString alloc] initWithBytes:text.data() length:text.size() encoding:NSUTF8StringEncoding];
}
inline NSString *modeName(Mode mode){
    switch(mode){case Mode::Contains:return @"contains";case Mode::Exact:return @"exact";case Mode::Prefix:return @"prefix";}
    return nil;
}
// Both the provider-independent path and the own-app adapter use this exact
// V1 Foundation comparator. Its shared plan is per query, never per run.
struct NativeMatcher {
    TLinkAXSelectorPlan::Mode mode;
    TLinkAXSelectorPlan::Text text,identifier;
    explicit NativeMatcher(const Selector &plan):mode(modeName(plan.mode)),
        text(foundationText(plan.text),mode,plan.caseSensitive),
        identifier(foundationText(plan.identifier),mode,plan.caseSensitive){}
    bool compare(Criterion c,const std::string &value){
        const auto fallback=[](NSString *candidate,NSString *wanted,NSString *kind,BOOL sensitive)->BOOL{
            if(!wanted.length)return YES;
            NSString *left=candidate?:@"",*right=wanted;
            if(!sensitive){left=TLinkAXSelectorPlan::Fold(left);right=TLinkAXSelectorPlan::Fold(right);}
            if([kind isEqual:@"exact"])return [left isEqualToString:right];
            if([kind isEqual:@"prefix"])return [left hasPrefix:right];
            return [left rangeOfString:right].location!=NSNotFound;
        };
        NSString *candidate=foundationText(value);if(!candidate)throw U::Code::InvalidArgument;
        return c==Criterion::Text?text.accepts(candidate,fallback):identifier.accepts(candidate,fallback);
    }
};
inline MatchText nativeMatcher(const Selector &plan){
    auto matcher=std::make_shared<NativeMatcher>(plan);
    return [matcher](Criterion c,const std::string &value){return matcher->compare(c,value);};
}
// Foundation's V1 Unicode matcher is reused, not translated to ASCII or JS.
inline Result findNative(id input,const U::SnapshotPtr &snapshot,const U::Context &expected,
    const U::EndpointPtr &endpoint,const std::vector<Descriptor> &descriptors,const U::Stop &stop,const U::Clock &clock){
    @autoreleasepool{@try{try{
        Selector plan;if(!parse(input,plan))return ::TLinkJSSDK::UISelectorCompat::selectorFailure(U::Code::InvalidArgument);
        return find(snapshot,expected,endpoint,plan,descriptors,nativeMatcher(plan),stop,clock);
    }catch(...){return ::TLinkJSSDK::UISelectorCompat::selectorFailure(U::Code::BackendUnavailable);}}@catch(__unused NSException *e){return ::TLinkJSSDK::UISelectorCompat::selectorFailure(U::Code::BackendUnavailable);}}
}
inline NSDictionary *box(const Result &result,const U::Context &expected,const U::EndpointPtr &endpoint,
    const U::Stop &stop,const U::Clock &clock){
    @autoreleasepool{@try{try{
        if(result.code!=U::Code::OK)return U::failure(result.code);
        U::Guard guard(expected,endpoint,stop,clock);
        auto code=U::rejoin(result.snapshot,expected,endpoint,guard);
        if(code!=U::Code::OK)return U::failure(code);
        const auto &snapshot=*result.snapshot;
        const auto &rows=snapshot.rows();
        if(result.matchCount>rows.size()||(result.countComplete&&!snapshot.complete())||
            (result.selectedRow!=U::MaxRows&&(result.selectedRow>=rows.size()||!result.countComplete||result.state!=State::Present)))
            return U::failure(U::Code::BackendUnavailable);
        if(result.state==State::AbsentInCompleteScope&&!result.countComplete)return U::failure(U::Code::Unverified);
        NSMutableDictionary *value=[@{@"schema":@"ui_selector_observation_v2",
            @"state":result.state==State::Present?@"present":result.state==State::AbsentInCompleteScope?
                @"absent_in_complete_scope":@"unknown",
            @"complete":@(result.countComplete),@"coordinateSpace":@"ui-points",
            @"hitVerified":@NO,@"deviceQualified":@NO} mutableCopy];
        // Count only exact complete matches, not unknown/hidden counts.
        if(result.countComplete)value[@"matchCount"]=@(result.matchCount);
        if(result.selectedRow!=U::MaxRows){
            const auto &row=rows[result.selectedRow];
            if(!U::validRow(row,expected.geometry))return U::failure(U::Code::BackendUnavailable);
            value[@"candidate"]=@{@"index":@(result.selectedRow),
                @"role":[NSString stringWithUTF8String:U::roleName(row.role)],
                @"bounds":@{@"x":@(row.rect.x),@"y":@(row.rect.y),@"width":@(row.rect.width),@"height":@(row.rect.height)}};
        }
        NSDictionary *reply=@{@"ok":@YES,@"code":@"ok",@"value":[value copy]};
        NSData *bytes=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];
        auto budget=TLinkCurrentNativeBudget();
        if(!bytes||bytes.length>U::MaxSnapshotReplyBytes||(budget&&!budget->outputAllowed(bytes.length)))
            return U::failure(U::Code::OutputLimit);
        code=U::rejoin(result.snapshot,expected,endpoint,guard);
        if(code!=U::Code::OK)return U::failure(code);
        if(budget&&budget->stopped()){
            switch(budget->reason()){
                case TLinkNativeStop::Cancelled:return U::failure(U::Code::Cancelled);
                case TLinkNativeStop::Deadline:return U::failure(U::Code::Timeout);
                case TLinkNativeStop::OutputLimit:return U::failure(U::Code::OutputLimit);
                case TLinkNativeStop::None:break;
            }
        }
        return reply;
    }catch(...){return U::failure(U::Code::BackendUnavailable);}}@catch(__unused NSException *e){return U::failure(U::Code::BackendUnavailable);}}
}
}}
