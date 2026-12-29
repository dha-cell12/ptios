#import <Foundation/Foundation.h>
#import <JavaScriptCore/JavaScriptCore.h>
#include "../shared/jsruntime/TLinkJSSDKBootstrap.h"
#include "../shared/jsruntime/TLinkJSModalBindings.h"
#include <cassert>
#include <cstdio>
namespace M=TLinkJSSDK::Modal;
static unsigned calls=0;
static M::Code alertAuthority=M::Code::OK,dialogAuthority=M::Code::OK,caller=M::Code::OK;
static int mode=0;
static M::Owner owner;
static M::Plan lastPlan;
static M::Endpoint endpoint(M::Kind kind){
    M::Endpoint value;value.platform=M::Platform::Rootfull;
    value.support=[] {return M::Code::OK;};
    value.authorize=[kind]{return kind==M::Kind::Alert?alertAuthority:dialogAuthority;};
    value.present=[kind](const M::Owner &run,const M::Plan &plan,const M::Stop &stop)->M::Response{
        assert(run.valid()&&M::valid(plan)&&plan.kind==kind&&stop()==M::Code::OK);
        const auto budget=TLinkCurrentNativeBudget();assert(budget&&budget->deadline()&&!budget->stopped());
        ++calls;owner=run;lastPlan=plan;
        if(mode==1)return {M::Code::Busy};
        if(mode==2){caller=M::Code::Cancelled;assert(stop()==M::Code::Cancelled);return {M::Code::Cancelled};}
        if(mode==3){caller=M::Code::Cancelled;return {M::Code::Cancelled,true,M::Decision::None,0,true};}
        if(mode==4)@throw [NSException exceptionWithName:@"fixture" reason:@"native modal commit unknown" userInfo:nil];
        if(mode==5||mode==8){
            auto result=M::serviceReceipt(kind,plan.choices.size(),mode==5?3:256,M::Code::OK);
            result.transport.retirement=M::Retirement::Receipt;result.transport.serviceTTLSeconds=9;
            result.transport.createReturned=true;result.transport.receiveReturned=true;
            result.transport.responseFlagClass=mode==5?3:4;result.transport.receivePolls=180;
            result.transport.elapsedMs=9010;return result;
        }
        if(mode==9||mode==10){
            M::Response result{M::Code::OutcomeUncertain,true};
            result.transport.retirement=mode==9?M::Retirement::Pending:M::Retirement::Quarantined;
            result.transport.stop=M::Code::Cancelled;
            if(mode==10){
                result.transport.serviceTTLSeconds=9;result.transport.createReturned=true;
                result.transport.receiveReturned=true;result.transport.receiveStatus=-123;
                result.transport.receiveFault=true;result.transport.receiveFaultStatus=-123;
                result.transport.cancelAttempted=true;result.transport.cancelReturned=true;
            }
            return result;
        }
        if(mode==6)return {M::Code::OK,true,M::Decision::Cancelled,0,true};
        if(mode==7)return {M::Code::OK,true,M::Decision::Selected,99,true};
        return {M::Code::OK,true,kind==M::Kind::Alert?M::Decision::Confirmed:M::Decision::Selected,
            kind==M::Kind::Alert?0u:1u,true};
    };
    return value;
}
static NSDictionary *options(M::Kind kind){
    if(kind==M::Kind::Alert)return @{@"text":@"Controlled fixture",@"timeoutMs":@10000};
    return @{@"text":@"Controlled fixture",@"choices":@[@"One",@"Two"],@"timeoutMs":@10000};
}
static void nativeCases(){
    M::Plan plan;assert(M::readPlan(M::Kind::Alert,options(M::Kind::Alert),plan)&&plan.kind==M::Kind::Alert&&plan.text=="Controlled fixture");
    assert(M::readPlan(M::Kind::Dialog,options(M::Kind::Dialog),plan)&&plan.choices.size()==2);
    for(id bad in @[@YES,@-1,@1000.5,@30001,[NSDecimalNumber decimalNumberWithString:@"1000.000000000000000001"],@"1000",NSNull.null]){
        NSMutableDictionary *d=[options(M::Kind::Alert) mutableCopy];d[@"timeoutMs"]=bad;assert(!M::readPlan(M::Kind::Alert,d,plan));
    }
    for(id text in @[@"",@"a\nb",@"\u202E",[@"" stringByPaddingToLength:129 withString:@"x" startingAtIndex:0]]){
        NSMutableDictionary *d=[options(M::Kind::Alert) mutableCopy];d[@"text"]=text;assert(!M::readPlan(M::Kind::Alert,d,plan));
    }
    for(id choices in @[@[],@[@"One",@"One"],@[@"a",@"b",@"c"],@[@"a",@"b",@"c",@"d"],@[@YES],@[@"\u2066"],@"One",NSNull.null]){
        NSMutableDictionary *d=[options(M::Kind::Dialog) mutableCopy];d[@"choices"]=choices;assert(!M::readPlan(M::Kind::Dialog,d,plan));
    }
    NSMutableDictionary *extra=[options(M::Kind::Alert) mutableCopy];extra[@"title"]=@"No";assert(!M::readPlan(M::Kind::Alert,extra,plan));
    auto p=M::nativeProvider("rootfull","native","native-modal-fixture");
    assert(p&&M::availability(M::Kind::Alert,p)==M::Code::OK&&calls==0);
    auto stop=[] {return caller;};
    assert([M::invoke(M::Kind::Alert,extra,p,stop)[@"code"] isEqual:@"invalid_argument"]&&calls==0);
    {
        auto parent=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(1),64);
        TLinkNativeBudgetScope scope(parent);
        assert([M::invoke(M::Kind::Dialog,options(M::Kind::Dialog),p,stop)[@"code"] isEqual:@"output_limit"]&&calls==0);
    }
    caller=M::Code::Cancelled;assert([M::invoke(M::Kind::Alert,options(M::Kind::Alert),p,stop)[@"code"] isEqual:@"cancelled"]&&calls==0);
    caller=M::Code::OK;dialogAuthority=M::Code::LicenseRequired;
    assert([M::invoke(M::Kind::Dialog,options(M::Kind::Dialog),p,stop)[@"code"] isEqual:@"license_required"]&&calls==0);
    dialogAuthority=M::Code::OK;NSDictionary *r=M::invoke(M::Kind::Alert,options(M::Kind::Alert),p,stop);
    assert([r[@"ok"] boolValue]&&calls==1&&[r[@"value"][@"schema"] isEqual:@"feedback_alert_v2"]&&
        [r[@"value"][@"status"] isEqual:@"closed"]&&[r[@"value"][@"effect"] isEqual:@"user_response"]&&
        [r[@"value"][@"response"] isEqual:@"confirmed"]&&r[@"value"][@"choiceIndex"]==NSNull.null&&
        ![r[@"value"][@"renderedVerified"] boolValue]&&![r[@"value"][@"deviceQualified"] boolValue]&&[r[@"value"] count]==7);
    assert(owner.runId=="native-modal-fixture"&&owner.sequence==1&&!r[@"value"][@"text"]);
    r=M::invoke(M::Kind::Dialog,options(M::Kind::Dialog),p,stop);
    assert([r[@"ok"] boolValue]&&calls==2&&[r[@"value"][@"response"] isEqual:@"selected"]&&[r[@"value"][@"choiceIndex"] isEqual:@1]&&
        owner.sequence==2&&!r[@"value"][@"choices"]);
    mode=6;r=M::invoke(M::Kind::Dialog,options(M::Kind::Dialog),p,stop);
    assert([r[@"ok"] boolValue]&&[r[@"value"][@"response"] isEqual:@"cancelled"]&&r[@"value"][@"choiceIndex"]==NSNull.null&&calls==3);
    mode=1;r=M::invoke(M::Kind::Alert,options(M::Kind::Alert),p,stop);
    assert([r[@"code"] isEqual:@"busy"]&&[r[@"effect"] isEqual:@"none"]&&calls==4);
    mode=2;r=M::invoke(M::Kind::Alert,options(M::Kind::Alert),p,stop);
    assert([r[@"code"] isEqual:@"cancelled"]&&[r[@"effect"] isEqual:@"none"]&&calls==5);
    caller=M::Code::OK;mode=3;r=M::invoke(M::Kind::Alert,options(M::Kind::Alert),p,stop);
    assert([r[@"code"] isEqual:@"cancelled"]&&[r[@"effect"] isEqual:@"maybe_shown"]&&![r[@"retryable"] boolValue]&&calls==6);
    caller=M::Code::OK;mode=5;__block unsigned logs=0;__block NSString *line=nil;
    r=M::invoke(M::Kind::Dialog,options(M::Kind::Dialog),p,stop,^BOOL{return YES;},
        ^(NSString *level,NSString *message){assert([level isEqual:@"info"]);++logs;line=[message copy];});
    NSDictionary *record=r[@"transport"];
    assert([r[@"code"] isEqual:@"timeout"]&&[r[@"effect"] isEqual:@"maybe_shown"]&&calls==7&&
        ![r[@"retryable"] boolValue]&&!r[@"value"]&&[record[@"schema"] isEqual:@"feedback_modal_transport_v1"]&&
        [record[@"retirement"] isEqual:@"receipt"]&&[record[@"closed"] boolValue]&&[record[@"responseFlagClass"] isEqual:@3]&&
        [record[@"serviceTTLSeconds"] isEqual:@9]&&[record[@"receiveStatus"] isEqual:@0]&&
        record[@"cancelStatus"]==NSNull.null&&record[@"receiveFaultStatus"]==NSNull.null&&logs==1&&
        [line hasPrefix:@"[PTIOS_MODAL_TRANSPORT_V1] "]&&![line containsString:@"Controlled fixture"]&&
        ![line containsString:@"native-modal-fixture"]&&![line containsString:@"One"]);
    assert([NSJSONSerialization dataWithJSONObject:r options:0 error:nil].length<=M::ModalReplyLimit);
    mode=4;r=M::invoke(M::Kind::Dialog,options(M::Kind::Dialog),p,stop);
    assert([r[@"code"] isEqual:@"outcome_uncertain"]&&[r[@"effect"] isEqual:@"maybe_shown"]&&calls==8);
    mode=0;r=M::invoke(M::Kind::Alert,options(M::Kind::Alert),p,stop);
    // An Objective-C throw may cross the C++ failure boundary after an admitted
    // attempt, but the shared quota still accounts for that invocation.
    assert([r[@"code"] isEqual:@"output_limit"]&&calls==8);
    auto fresh=M::nativeProvider("rootfull","native","transport-diagnostic-fixture");
    for(int variant:{8,9,10}){
        mode=variant;r=M::invoke(M::Kind::Dialog,options(M::Kind::Dialog),fresh,stop,^BOOL{return NO;},
            ^(NSString *level,NSString *message){(void)level;(void)message;++logs;});
        assert([r[@"code"] isEqual:@"outcome_uncertain"]&&[r[@"effect"] isEqual:@"maybe_shown"]&&
            ![r[@"retryable"] boolValue]&&!r[@"value"]&&logs==1);
        NSDictionary *transport=r[@"transport"];assert(transport&&
            [transport[@"retirement"] isEqual:(variant==8?@"receipt":variant==9?@"pending":@"quarantined")]&&
            [transport[@"closed"] boolValue]==(variant==8));
        if(variant==8)assert([transport[@"responseFlagClass"] isEqual:@4]);
        else assert([transport[@"responseFlagClass"] isEqual:@-1]);
        if(variant==10)assert([transport[@"receiveFaultStatus"] isEqual:@-123]&&[transport[@"cancelAttempted"] boolValue]);
        assert([NSJSONSerialization dataWithJSONObject:r options:0 error:nil].length<=M::ModalReplyLimit);
    }
    // Worst bounded numeric telemetry remains within the existing envelope.
    M::Response worst{M::Code::OutcomeUncertain,true};
    worst.transport.retirement=M::Retirement::Quarantined;worst.transport.serviceTTLSeconds=30;
    worst.transport.receivePolls=1208;worst.transport.elapsedMs=UINT32_MAX;
    worst.transport.createReturned=worst.transport.receiveReturned=worst.transport.receiveFault=true;
    worst.transport.cancelAttempted=worst.transport.cancelReturned=true;
    worst.transport.createStatus=worst.transport.receiveStatus=worst.transport.receiveFaultStatus=worst.transport.cancelStatus=INT32_MIN;
    worst.transport.stop=M::Code::GeometryTransformUnsupported;
    const auto budget=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(1),M::ModalReplyLimit);
    r=M::transportFailure(worst,budget);
    assert(r[@"transport"]&&[NSJSONSerialization dataWithJSONObject:r options:0 error:nil].length<=M::ModalReplyLimit);
    mode=0;
}
static NSString *child(NSString *root,NSString *name){return [root stringByAppendingPathComponent:name];}
static TLinkJSManifest *project(NSString *root,NSString *execution,NSArray *required,NSArray *optional,NSString *source){
    NSString *path=child(root,[NSUUID.UUID.UUIDString stringByAppendingString:@".tl"]);
    assert([[NSFileManager defaultManager] createDirectoryAtPath:path withIntermediateDirectories:NO attributes:nil error:nullptr]);
    NSDictionary *manifest=@{@"name":@"Modal component fixture",@"runtime":@"javascriptcore",@"apiVersion":@2,
        @"entry":@"main.js",@"coordinateSpace":@"native-pixels",@"execution":execution,@"profile":@"rich",
        @"requiredCapabilities":required,@"optionalCapabilities":optional};
    NSData *encoded=[NSJSONSerialization dataWithJSONObject:manifest options:0 error:nullptr];assert(encoded);
    assert([encoded writeToFile:child(path,@"manifest.json") atomically:YES]);
    assert([[source dataUsingEncoding:NSUTF8StringEncoding] writeToFile:child(path,@"main.js") atomically:YES]);
    TLinkJSManifest *admitted=[TLinkJSManifest openBundle:path underRoot:root error:nullptr];assert(admitted);return admitted;
}
static BOOL run(JSContext *ctx,TLinkJSManifest *bundle,NSString *runtime,NSString *execution,NSString *runID){
    return TLinkJSSDKRun(ctx,bundle,runtime,execution,runID,^NSString *{return nil;},
        ^(NSString *level,NSString *message){(void)level;(void)message;},^BOOL{return YES;});
}
int main(){@autoreleasepool{
    M::installEndpoint(M::Kind::Alert,endpoint(M::Kind::Alert));
    M::installEndpoint(M::Kind::Dialog,endpoint(M::Kind::Dialog));
    nativeCases();
    NSString *root=child(NSTemporaryDirectory(),[NSString stringWithFormat:@"ptios-modal-%@",NSUUID.UUID.UUIDString]);
    NSFileManager *fm=[NSFileManager defaultManager];assert([fm createDirectoryAtPath:root withIntermediateDirectories:NO attributes:nil error:nullptr]);
    root=[root stringByResolvingSymlinksInPath];
    @try{
        NSDictionary *features=TLinkJSSDKCapabilities(@"rootfull",@"native")[@"features"];
        for(NSString *name in @[@"feedback.alert",@"feedback.dialog"]){
            NSDictionary *f=features[name];assert([f[@"apiAvailable"] boolValue]&&[f[@"backendAvailable"] boolValue]&&[f[@"authorized"] boolValue]&&
                [f[@"qualification"] isEqual:@"not_run"]&&![f[@"renderedVerified"] boolValue]&&[f[@"maxTimeoutMs"] isEqual:@30000]&&[f[@"presentationContractVersion"] isEqual:@2]&&
                [f[@"maxChoices"] isEqual:([name isEqual:@"feedback.dialog"]?@2:@0)]);
        }
        const unsigned prior=calls;
        NSArray *required=@[@"runtime.info",@"feedback.alert",@"feedback.dialog"];
        NSString *script=@"this.a=device.feedback.alert({text:'Fixture'});"
            @"this.d=device.feedback.dialog({text:'Pick',choices:['One','Two'],timeoutMs:2000});"
            @"this.invalid=device.feedback.dialog({text:'bad',choices:['same','same']});"
            @"this.third=device.feedback.dialog({text:'bad',choices:['One','Two','Three']});"
            @"this.noRaw=typeof device.alert==='undefined'&&typeof device.dialog==='undefined';";
        TLinkJSManifest *bundle=project(root,@"native",required,@[],script);
        NSError *error=nil;assert(TLinkJSSDKPreflight(bundle.manifest,@"rootfull",@"native",&error)&&!error&&calls==prior);
        JSContext *ctx=[JSContext new];assert(run(ctx,bundle,@"rootfull",@"native",@"sdk-modal-actual")&&!ctx.exception);
        assert([[ctx[@"a"][@"value"][@"response"] toString] isEqual:@"confirmed"]&&
            [[ctx[@"d"][@"value"][@"response"] toString] isEqual:@"selected"]&&[ctx[@"d"][@"value"][@"choiceIndex"] toInt32]==1&&
            [[ctx[@"invalid"][@"code"] toString] isEqual:@"invalid_argument"]&&[[ctx[@"third"][@"code"] toString] isEqual:@"invalid_argument"]&&[ctx[@"noRaw"] toBool]&&calls==prior+2);
        assert(owner.runId=="sdk-modal-actual"&&owner.sequence==2&&lastPlan.kind==M::Kind::Dialog&&lastPlan.timeoutMs==2000);
        TLinkJSManifest *undeclared=project(root,@"native",@[@"runtime.info",@"feedback.alert"],@[],
            @"this.denied=device.feedback.dialog({text:'No effect',choices:['No']});");
        JSContext *denied=[JSContext new];assert(run(denied,undeclared,@"rootfull",@"native",@"denied")&&calls==prior+2);
        assert([[denied[@"denied"][@"code"] toString] isEqual:@"permission_denied"]);
        for(NSArray *identity in @[@[@"rootfull",@"helper"],@[@"trollstore",@"native"]]){
            NSString *runtime=identity[0],*execution=identity[1];
            NSDictionary *f=TLinkJSSDKCapabilities(runtime,execution)[@"features"];
            for(NSString *name in @[@"feedback.alert",@"feedback.dialog"]){
                assert([f[name][@"apiAvailable"] boolValue]&&![f[name][@"backendAvailable"] boolValue]&&![f[name][@"authorized"] boolValue]);
            }
            TLinkJSManifest *unavailable=project(root,execution,@[@"runtime.info"],@[@"feedback.alert",@"feedback.dialog"],
                @"this.a=device.feedback.alert({text:'No'});this.d=device.feedback.dialog({text:'No',choices:['No']});");
            JSContext *blocked=[JSContext new];assert(run(blocked,unavailable,runtime,execution,@"unsupported")&&calls==prior+2);
            assert([[blocked[@"a"][@"code"] toString] isEqual:@"unsupported"]&&[[blocked[@"d"][@"code"] toString] isEqual:@"unsupported"]);
        }
        dialogAuthority=M::Code::LicenseRequired;error=nil;
        assert(!TLinkJSSDKPreflight(bundle.manifest,@"rootfull",@"native",&error)&&[error.userInfo[@"code"] isEqual:@"license_required"]&&calls==prior+2);
        dialogAuthority=M::Code::OK;JSContext *badOwner=[JSContext new];
        assert(!run(badOwner,bundle,@"rootfull",@"native",@"")&&badOwner.exception&&calls==prior+2);
    }@finally{[fm removeItemAtPath:root error:nullptr];}
    puts("SDK v2 Apple Foundation/JavaScriptCore modal component: typed alert/dialog, distinct manifest/license gates, owner-bound closed response, cleanup/timeouts, uncertain, no fallback/device qualification.");
}return 0;}
