#import <Foundation/Foundation.h>
#include "../shared/jsruntime/TLinkJSAppBindings.h"
#include <cassert>
#include <cstdio>
using namespace TLinkJSSDK::App;
namespace Q=TLinkAppQueries;
static void boolReply(NSDictionary *reply,bool matched){
    assert([reply[@"ok"] boolValue]&&[reply[@"code"] isEqual:@"ok"]&&reply.count==3);
    id value=reply[@"value"];assert([value isKindOfClass:NSNumber.class]&&CFGetTypeID((__bridge CFTypeRef)value)==CFBooleanGetTypeID()&&[value boolValue]==matched);
    NSData *encoded=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];
    NSString *json=[[NSString alloc] initWithData:encoded encoding:NSUTF8StringEncoding];
    assert(encoded.length<=MaxWaitAppProbeReplyBytes&&![json containsString:@"com.example"]&&![json containsString:@"pid"]&&![json containsString:@"MonoMs"]);
}
static void errorReply(NSDictionary *reply,NSString *code){assert(![reply[@"ok"] boolValue]&&[reply[@"code"] isEqual:code]&&!reply[@"value"]);}
int main(){@autoreleasepool{
    using TLinkJSSDK::Operation;
    unsigned states=0,fronts=0,other=0;Code stateGate=Code::OK,frontGate=Code::OK;
    bool running=true,observed=true,otherBundle=false,drift=false,wrongState=false,cancelDuring=false;
    uint64_t expectedCeiling=0,firstBudgetDeadline=0;std::shared_ptr<TLinkNativeCancellation> cancel;
    const std::string target="com.example.target";
    Endpoint endpoint;endpoint.platform=Platform::Rootfull;
    endpoint.authorizeState=[&]{return stateGate;};endpoint.authorizeFrontmost=[&]{return frontGate;};
    endpoint.support=[](Operation op){assert(op==Operation::AppState);return Code::OK;};endpoint.frontmostSupport=[] {return Code::OK;};
    const auto budgetCheck=[&]{
        const auto budget=TLinkCurrentNativeBudget();assert(budget&&budget->deadline()&&budget->deadline()<=TLinkNativeDeadline(.5)&&Q::bindingPending()==1&&Q::pending()==1);
        if(expectedCeiling)assert(budget->deadline()<=expectedCeiling);
        if(!firstBudgetDeadline)firstBudgetDeadline=budget->deadline();
        else assert(firstBudgetDeadline==budget->deadline());
        if(cancelDuring&&cancel)cancel->cancel();
    };
    endpoint.state=[&](const std::string &bid,State &out,const std::function<bool()> &stop){
        assert(bid==target&&!stop());++states;budgetCheck();if(stop())return Code::Cancelled;
        out={wrongState?"com.example.other":target,running,running?101:0};return Code::OK;
    };
    endpoint.frontmost=[&](FrontmostSample &out,const std::function<bool()> &stop){
        assert(!stop());++fronts;budgetCheck();if(stop())return Code::Cancelled;
        out.source=FrontmostSource::RootSpringBoard;out.observed=observed;
        if(observed)out.bundleId=(otherBundle||(drift&&fronts%2==0))?"com.example.other":target;
        return Code::OK;
    };
    endpoint.running=[&](Q::RunningObservation &,const std::function<bool()> &){++other;};
    installEndpoint(std::move(endpoint));auto provider=std::make_shared<Provider>(endpointSnapshot());
    const Stop okay=[] {return Code::OK;};
    auto invoke=[&](id mode,id deadline=@0){firstBudgetDeadline=0;return invokeWaitAppProbe(@"com.example.target",mode,deadline,provider,okay);};
    boolReply(invoke(@"running",[NSDecimalNumber zero]),true);assert(states==1&&!fronts&&firstBudgetDeadline);
    running=false;boolReply(invoke(@"running"),false);assert(states==2&&!fronts);running=true;
    boolReply(invoke(@"foreground"),true);assert(states==2&&fronts==2);
    otherBundle=true;boolReply(invoke(@"foreground"),false);otherBundle=false;
    observed=false;boolReply(invoke(@"foreground"),false);observed=true;assert(states==2&&fronts==6&&!other);
    drift=true;errorReply(invoke(@"foreground"),@"context_changed");drift=false;assert(fronts==8);
    wrongState=true;errorReply(invoke(@"running"),@"context_changed");wrongState=false;assert(states==3);
    stateGate=Code::LicenseRequired;errorReply(invoke(@"running"),@"license_required");assert(states==3);
    boolReply(invoke(@"foreground"),true);stateGate=Code::OK;
    frontGate=Code::PermissionDenied;errorReply(invoke(@"foreground"),@"permission_denied");frontGate=Code::OK;
    const unsigned before=states+fronts;
    NSArray *invalid=@[@YES,@NO,@(-1),@1.5,@(std::numeric_limits<double>::quiet_NaN()),@"0",[NSDecimalNumber decimalNumberWithString:@"0.0000000000000000000000000000000000001"],[NSDecimalNumber decimalNumberWithString:@"1.000000000000000000000000000000001"],@(UINT64_MAX)];
    for(id item in invalid)errorReply(invoke(@"running",item),@"invalid_argument");
    errorReply(invoke(@"front"),@"invalid_argument");errorReply(invoke(@YES),@"invalid_argument");
    errorReply(invokeWaitAppProbe(@"../invalid",@"running",@0,provider,okay),@"invalid_argument");
    errorReply(invokeWaitAppProbe(@"com.example.target",@"running",nil,provider,okay),@"invalid_argument");
    errorReply(invoke(@"running",@(nowMs()-1)),@"timeout");
    errorReply(invoke(@"running",@(nowMs()+301000)),@"invalid_argument");
    assert(states+fronts==before);
    uint64_t deadlineMs=nowMs()+450;expectedCeiling=deadlineMs*1000000;
    boolReply(invoke(@"foreground",[NSDecimalNumber decimalNumberWithMantissa:deadlineMs exponent:0 isNegative:NO]),true);expectedCeiling=0;
    {auto parent=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(.3),512);
        TLinkNativeBudgetScope scope(parent);expectedCeiling=parent->deadline();boolReply(invoke(@"running"),true);expectedCeiling=0;}
    const unsigned beforeCap=states+fronts;
    {auto parent=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(.5),16);
        TLinkNativeBudgetScope scope(parent);errorReply(invoke(@"running"),@"output_limit");assert(states+fronts==beforeCap);}
    cancel=std::make_shared<TLinkNativeCancellation>();cancelDuring=true;
    {auto parent=std::make_shared<TLinkNativeBudget>(cancel,TLinkNativeDeadline(.5),512);TLinkNativeBudgetScope scope(parent);
        errorReply(invoke(@"foreground"),@"cancelled");assert(fronts>0);}
    cancel.reset();cancelDuring=false;
    {Q::BindingAdmission one,two;assert(one&&two);errorReply(invoke(@"foreground"),@"busy");}
    {Q::Admission one,two;assert(one&&two);errorReply(invoke(@"running"),@"busy");}
    assert(!other&&Q::pending()==0&&Q::bindingPending()==0);
    provider->close();errorReply(invoke(@"foreground"),@"cancelled");installEndpoint(Endpoint{});
    std::puts("SDK v2 wait.app Foundation binding PASS: exact native args, bool-only envelope, separate backend route, absolute/parent budget, stop and admission.");
}}
