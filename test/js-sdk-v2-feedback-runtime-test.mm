#import <Foundation/Foundation.h>
#import <JavaScriptCore/JavaScriptCore.h>
#include "../shared/jsruntime/TLinkJSSDKBootstrap.h"
#include "../shared/jsruntime/TLinkJSFeedbackBindings.h"
#include <cassert>
#include <cstdio>
namespace F=TLinkJSSDK::Feedback;
static unsigned calls=0;
static F::Code authority=F::Code::OK,caller=F::Code::OK;
static int mode=0;
static F::Owner owner;
static F::Plan lastPlan;
static F::Endpoint endpoint(){
    F::Endpoint value;value.platform=F::Platform::Rootfull;
    value.support=[] {return F::Code::OK;};
    value.authorize=[] {return authority;};
    value.enqueue=[](const F::Owner &run,const F::Plan &plan,const F::Stop &stop)->F::DispatchResult{
        assert(run.valid()&&F::valid(plan)&&stop()==F::Code::OK);
        const auto budget=TLinkCurrentNativeBudget();assert(budget&&budget->deadline()&&!budget->stopped());
        ++calls;owner=run;lastPlan=plan;
        if(mode==1)return {F::Code::Busy,false};
        if(mode==2){caller=F::Code::Cancelled;assert(stop()==F::Code::Cancelled);return {F::Code::Cancelled,false};}
        if(mode==3){authority=F::Code::LicenseRequired;return {F::Code::OK,true};}
        if(mode==4)@throw [NSException exceptionWithName:@"fixture" reason:@"native commit unknown" userInfo:nil];
        return {F::Code::OK,true};
    };
    return value;
}
static NSDictionary *options(){
    return @{@"text":@"Controlled fixture",@"style":@"success",@"placement":@"top",@"durationMs":@1000,@"fontSize":@20};
}
static void nativeCases(){
    F::Plan plan;assert(F::readPlan(options(),plan)&&plan.text=="Controlled fixture"&&plan.style==F::Style::Success);
    const unichar broken[]={0xd800};
    for(id bad in @[@YES,@-1,@250.5,@5001,[NSDecimalNumber decimalNumberWithString:@"250.0000000000000000001"],@"250",NSNull.null]){
        NSMutableDictionary *d=[options() mutableCopy];d[@"durationMs"]=bad;assert(!F::readPlan(d,plan));
    }
    NSString *unpaired=[[NSString alloc] initWithCharacters:broken length:1];
    if(unpaired){NSMutableDictionary *d=[options() mutableCopy];d[@"text"]=unpaired;assert(!F::readPlan(d,plan));}
    for(id text in @[@"",@"a\nb",[@"" stringByPaddingToLength:129 withString:@"x" startingAtIndex:0]]){
        NSMutableDictionary *d=[options() mutableCopy];d[@"text"]=text;assert(!F::readPlan(d,plan));
    }
    NSMutableDictionary *extra=[options() mutableCopy];extra[@"unknown"]=@1;assert(!F::readPlan(extra,plan));
    auto p=F::nativeProvider("rootfull","native","native-fixture");
    assert(p&&F::availability(p)==F::Code::OK&&calls==0);
    auto stop=[] {return caller;};
    assert([F::invoke(extra,p,stop)[@"code"] isEqual:@"invalid_argument"]&&calls==0);
    {
        auto parent=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(1),64);
        TLinkNativeBudgetScope scope(parent);
        assert([F::invoke(options(),p,stop)[@"code"] isEqual:@"output_limit"]&&calls==0);
    }
    caller=F::Code::Cancelled;assert([F::invoke(options(),p,stop)[@"code"] isEqual:@"cancelled"]&&calls==0);
    caller=F::Code::OK;authority=F::Code::LicenseRequired;
    assert([F::invoke(options(),p,stop)[@"code"] isEqual:@"license_required"]&&calls==0);
    authority=F::Code::OK;NSDictionary *r=F::invoke(options(),p,stop);
    assert([r[@"ok"] boolValue]&&calls==1&&[r[@"value"][@"status"] isEqual:@"queued"]&&[r[@"value"][@"effect"] isEqual:@"queued"]&&
        ![r[@"value"][@"renderedVerified"] boolValue]&&![r[@"value"][@"deviceQualified"] boolValue]&&[r[@"value"][@"durationMs"] isEqual:@1000]);
    assert([r[@"value"] count]==6&&!r[@"value"][@"text"]&&owner.runId=="native-fixture"&&owner.sequence==1);
    mode=1;r=F::invoke(options(),p,stop);assert([r[@"code"] isEqual:@"busy"]&&[r[@"effect"] isEqual:@"none"]&&calls==2);
    mode=2;r=F::invoke(options(),p,stop);assert([r[@"code"] isEqual:@"cancelled"]&&[r[@"effect"] isEqual:@"none"]&&calls==3);
    caller=F::Code::OK;mode=3;r=F::invoke(options(),p,stop);
    assert([r[@"code"] isEqual:@"outcome_uncertain"]&&[r[@"effect"] isEqual:@"maybe_queued"]&&calls==4);
    authority=F::Code::OK;mode=4;r=F::invoke(options(),p,stop);
    assert([r[@"code"] isEqual:@"outcome_uncertain"]&&[r[@"effect"] isEqual:@"maybe_queued"]&&calls==5);
    mode=0;caller=F::Code::OK;
}
static NSString *child(NSString *root,NSString *name){return [root stringByAppendingPathComponent:name];}
static TLinkJSManifest *project(NSString *root,NSString *execution,NSArray *required,NSArray *optional,NSString *source){
    NSString *path=child(root,[NSUUID.UUID.UUIDString stringByAppendingString:@".tl"]);
    assert([[NSFileManager defaultManager] createDirectoryAtPath:path withIntermediateDirectories:NO attributes:nil error:nullptr]);
    NSDictionary *manifest=@{@"name":@"Toast component fixture",@"runtime":@"javascriptcore",@"apiVersion":@2,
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
    F::installEndpoint(endpoint());nativeCases();
    NSString *root=child(NSTemporaryDirectory(),[NSString stringWithFormat:@"ptios-feedback-%@",NSUUID.UUID.UUIDString]);
    NSFileManager *fm=[NSFileManager defaultManager];assert([fm createDirectoryAtPath:root withIntermediateDirectories:NO attributes:nil error:nullptr]);
    root=[root stringByResolvingSymlinksInPath];
    @try{
        NSDictionary *features=TLinkJSSDKCapabilities(@"rootfull",@"native")[@"features"];
        NSDictionary *toast=features[@"feedback.toast"];
        assert([toast[@"apiAvailable"] boolValue]&&[toast[@"backendAvailable"] boolValue]&&[toast[@"authorized"] boolValue]);
        assert([toast[@"qualification"] isEqual:@"not_run"]&&![toast[@"renderedVerified"] boolValue]);
        for(NSString *name in @[@"feedback.alert",@"feedback.dialog"]){
            assert([features[name][@"apiAvailable"] boolValue]&&![features[name][@"backendAvailable"] boolValue]&&
                ![features[name][@"authorized"] boolValue]);
        }
        NSArray *required=@[@"runtime.info",@"feedback.toast"];
        const unsigned prior=calls;
        NSString *script=@"this.toastResult=device.feedback.toast({text:'Fixture \\u0110\\u1ecf',style:'warning',placement:'bottom',durationMs:250,fontSize:12});"
            @"this.admitted=device.runtime.require(['feedback.toast']);this.noOther=typeof device.feedback.alert==='function'&&typeof device.feedback.dialog==='function'&&typeof device.toast==='undefined';";
        TLinkJSManifest *bundle=project(root,@"native",required,@[],script);
        NSError *error=nil;assert(TLinkJSSDKPreflight(bundle.manifest,@"rootfull",@"native",&error)&&!error&&calls==prior);
        JSContext *ctx=[JSContext new];assert(run(ctx,bundle,@"rootfull",@"native",@"sdk-toast-actual")&&!ctx.exception);
        NSDictionary *r=[ctx[@"toastResult"] toDictionary];assert([r[@"ok"] boolValue]&&calls==prior+1&&[ctx[@"noOther"] toBool]&&[ctx[@"admitted"][@"ok"] toBool]);
        assert([r[@"value"][@"schema"] isEqual:@"feedback_toast_v2"]&&![r[@"value"][@"deviceQualified"] boolValue]&&
            owner.runId=="sdk-toast-actual"&&lastPlan.style==F::Style::Warning&&lastPlan.placement==F::Placement::Bottom&&lastPlan.durationMs==250);
        // No declared intent cannot be granted by the native method or shared JS factory.
        TLinkJSManifest *undeclared=project(root,@"native",@[@"runtime.info"],@[],@"this.denied=device.feedback.toast({text:'no effect'});");
        JSContext *denied=[JSContext new];assert(run(denied,undeclared,@"rootfull",@"native",@"denied")&&calls==prior+1);
        assert([[denied[@"denied"][@"code"] toString] isEqual:@"permission_denied"]);
        for(NSArray *identity in @[@[@"rootfull",@"helper"],@[@"trollstore",@"native"]]){
            NSString *runtime=identity[0],*execution=identity[1];
            NSDictionary *f=TLinkJSSDKCapabilities(runtime,execution)[@"features"][@"feedback.toast"];
            assert([f[@"apiAvailable"] boolValue]&&![f[@"backendAvailable"] boolValue]&&![f[@"authorized"] boolValue]);
            TLinkJSManifest *unsupported=project(root,execution,@[@"runtime.info"],@[@"feedback.toast"],
                @"this.denied=device.feedback.toast({text:'no effect'});");
            JSContext *unavailable=[JSContext new];assert(run(unavailable,unsupported,runtime,execution,@"unsupported")&&calls==prior+1);
            assert([[unavailable[@"denied"][@"code"] toString] isEqual:@"unsupported"]);
        }
        authority=F::Code::LicenseRequired;error=nil;
        assert(!TLinkJSSDKPreflight(bundle.manifest,@"rootfull",@"native",&error)&&[error.userInfo[@"code"] isEqual:@"license_required"]&&calls==prior+1);
        authority=F::Code::OK;JSContext *badOwner=[JSContext new];
        assert(!run(badOwner,bundle,@"rootfull",@"native",@"")&&badOwner.exception&&calls==prior+1);
    }@finally{[fm removeItemAtPath:root error:nullptr];}
    puts("SDK v2 Apple Foundation/JavaScriptCore Toast component: typed validation, budget, licensed native invocation, intent/profile/owner, no retry, queued/uncertain, no device qualification.");
}return 0;}

