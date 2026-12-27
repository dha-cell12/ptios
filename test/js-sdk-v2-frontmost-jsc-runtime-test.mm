#import <Foundation/Foundation.h>
#import <JavaScriptCore/JavaScriptCore.h>
#include "../shared/jsruntime/TLinkJSAppBindings.h"
#include "../shared/jsruntime/TLinkJSSDKBootstrap.h"
#include <cassert>

namespace A=TLinkJSSDK::App;

static TLinkJSManifest *project(NSString *root,NSString *source,NSArray *required,NSArray *optional=@[]){
    NSString *path=[root stringByAppendingPathComponent:NSUUID.UUID.UUIDString];
    assert([[NSFileManager defaultManager] createDirectoryAtPath:path withIntermediateDirectories:YES attributes:nil error:nil]);
    NSDictionary *manifest=@{@"name":@"Frontmost fixture",@"runtime":@"javascriptcore",@"apiVersion":@2,@"entry":@"main.js",
        @"coordinateSpace":@"native-pixels",@"execution":@"auto",@"profile":@"core",
        @"requiredCapabilities":required,@"optionalCapabilities":optional};
    assert([[NSJSONSerialization dataWithJSONObject:manifest options:0 error:nil] writeToFile:[path stringByAppendingPathComponent:@"manifest.json"] atomically:YES]);
    assert([source writeToFile:[path stringByAppendingPathComponent:@"main.js"] atomically:YES encoding:NSUTF8StringEncoding error:nil]);
    TLinkJSManifest *bundle=[TLinkJSManifest openBundle:path error:nil];assert(bundle);return bundle;
}
static BOOL execute(JSContext *context,TLinkJSManifest *bundle,NSString *platform,NSString *execution=@"native"){
    return TLinkJSSDKRun(context,bundle,platform,execution,@"frontmost-fixture",^NSString *{return nil;},
        ^(NSString *level,NSString *message){(void)level;(void)message;},^BOOL{return YES;});
}
static void verifyValue(JSValue *value,NSString *source,BOOL observed){
    assert([[value[@"schema"] toString] isEqual:@"app_frontmost_v2"]&&[[value[@"status"] toString] isEqual:@"partial"]);
    assert(![value[@"atomic"] toBool]&&![value[@"verified"] toBool]&&![value[@"deviceQualified"] toBool]);
    assert([[value[@"state"] toString] isEqual:(observed?@"foreground_observed":@"unknown")]);
    if(observed){
        assert([[value[@"bundleId"] toString] isEqual:@"test.fixture"]&&[[value[@"source"] toString] isEqual:source]);
        assert([[value[@"consistency"] toString] isEqual:@"endpoint_samples_equal_unverified"]);
    }else{
        assert([value[@"bundleId"] isNull]&&[[value[@"source"] toString] isEqual:source]&&[[value[@"consistency"] toString] isEqual:@"unknown"]);
    }
    for(NSString *key in @[@"pid",@"path",@"raw",@"executable",@"name",@"frame",@"orientation"])
        assert([value[key] isUndefined]);
    const double start=[value[@"startedMonoMs"] toDouble],first=[value[@"firstObservedMonoMs"] toDouble],
        last=[value[@"observedMonoMs"] toDouble],finish=[value[@"completedMonoMs"] toDouble];
    assert(start>=0&&start<=first&&first<=last&&last<=finish);
}
int main(){@autoreleasepool{
    NSString *root=[NSTemporaryDirectory() stringByAppendingPathComponent:NSUUID.UUID.UUIDString];
    assert([[NSFileManager defaultManager] createDirectoryAtPath:root withIntermediateDirectories:YES attributes:nil error:nil]);
    unsigned reads=0,mode=0,phaseReads=0;A::Code gate=A::Code::OK,support=A::Code::OK;
    @try{
        for(NSString *platform in @[@"rootfull",@"trollstore"]){
            const bool rootfull=[platform isEqual:@"rootfull"];
            const auto providerSource=rootfull?A::FrontmostSource::RootSpringBoard:A::FrontmostSource::TrollSBSCopy;
            NSString *source=rootfull?@"springboard_in_process":@"sbs_direct_display_identifier";
            A::Endpoint endpoint;endpoint.platform=rootfull?A::Platform::Rootfull:A::Platform::TrollStore;
            endpoint.authorizeFrontmost=[&]{return gate;};endpoint.frontmostSupport=[&]{return support;};
            endpoint.frontmost=[&,providerSource](A::FrontmostSample &out,const std::function<bool()> &stop){
                assert(TLinkCurrentNativeBudget()&&!stop());++reads;++phaseReads;out={};out.source=providerSource;
                if(mode==1)return A::Code::OK;
                out.observed=true;out.bundleId=mode==2&&phaseReads==2?"test.changed":"test.fixture";
                if(mode==3)gate=A::Code::LicenseRequired;
                return A::Code::OK;
            };
            const unsigned unchanged=reads;A::installEndpoint(std::move(endpoint));
            assert(reads==unchanged);
            NSDictionary *cap=TLinkJSSDKCapabilities(platform,@"native")[@"features"][@"app.frontmost"];
            assert([cap[@"authorized"] boolValue]&&reads==unchanged);
            NSString *body=@"this.executed=true;this.reply=device.app.frontmost();this.invalid=device.app.frontmost({});";
            TLinkJSManifest *bundle=project(root,body,@[@"app.frontmost"]);
            mode=0;phaseReads=0;JSContext *ctx=[JSContext new];assert(execute(ctx,bundle,platform)&&!ctx.exception);
            assert([ctx[@"reply"][@"ok"] toBool]&&[[ctx[@"invalid"][@"code"] toString] isEqual:@"invalid_argument"]&&phaseReads==2);
            assert([ctx[@"reply"][@"raw"] isUndefined]);verifyValue(ctx[@"reply"][@"value"],source,YES);
            JSValue *late=[ctx[@"device"][@"app"] invokeMethod:@"frontmost" withArguments:@[]];
            assert([[late[@"code"] toString] isEqual:@"cancelled"]&&phaseReads==2);
            const auto direct=A::nativeProvider(platform.UTF8String,"native");const A::Stop okay=[] {return A::Code::OK;};
            const unsigned beforeInvalid=reads;
            for(id args in @[@{},@[@1],NSNull.null])assert([A::invokeFrontmost(args,direct,okay)[@"code"] isEqual:@"invalid_argument"]&&reads==beforeInvalid);
            {auto parent=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(2),32);TLinkNativeBudgetScope budget(parent);
                NSDictionary *tooLarge=A::invokeFrontmost(@[],direct,okay);assert([tooLarge[@"code"] isEqual:@"output_limit"]&&!tooLarge[@"value"]);}
            JSContext *missingOwner=[JSContext new];const unsigned beforeOwner=reads;
            assert(!TLinkJSSDKRun(missingOwner,bundle,platform,@"native",@"",^NSString *{return nil;},
                ^(NSString *level,NSString *message){(void)level;(void)message;},^BOOL{return YES;})&&missingOwner.exception);
            assert([missingOwner[@"executed"] isUndefined]&&reads==beforeOwner);
            mode=1;phaseReads=0;JSContext *unknown=[JSContext new];assert(execute(unknown,bundle,platform)&&!unknown.exception);
            assert([unknown[@"reply"][@"ok"] toBool]&&phaseReads==2);verifyValue(unknown[@"reply"][@"value"],source,NO);
            mode=2;phaseReads=0;JSContext *changed=[JSContext new];assert(execute(changed,bundle,platform)&&!changed.exception);
            assert([[changed[@"reply"][@"code"] toString] isEqual:@"context_changed"]&&[changed[@"reply"][@"value"] isUndefined]&&phaseReads==2);
            mode=3;phaseReads=0;JSContext *revoked=[JSContext new];assert(execute(revoked,bundle,platform)&&!revoked.exception);
            assert([[revoked[@"reply"][@"code"] toString] isEqual:@"license_required"]&&[revoked[@"reply"][@"value"] isUndefined]&&phaseReads>=1&&phaseReads<=2);
            mode=0;gate=A::Code::OK;
            const unsigned beforeDenial=reads;
            JSContext *undeclared=[JSContext new];assert(execute(undeclared,project(root,body,@[]),platform)&&!undeclared.exception);
            assert([[undeclared[@"reply"][@"code"] toString] isEqual:@"permission_denied"]&&reads==beforeDenial);
            gate=A::Code::LicenseRequired;JSContext *denied=[JSContext new];assert(!execute(denied,bundle,platform)&&denied.exception);
            assert([denied[@"executed"] isUndefined]&&reads==beforeDenial);gate=A::Code::OK;
            support=A::Code::Unsupported;JSContext *unsupported=[JSContext new];assert(!execute(unsupported,bundle,platform)&&unsupported.exception);
            assert([unsupported[@"executed"] isUndefined]&&reads==beforeDenial);support=A::Code::OK;
            if(rootfull){JSContext *helper=[JSContext new];assert(!execute(helper,bundle,platform,@"helper")&&helper.exception);
                assert([helper[@"executed"] isUndefined]&&reads==beforeDenial);}
        }
    }@finally{
        A::installEndpoint(A::Endpoint{});
        [[NSFileManager defaultManager] removeItemAtPath:root error:nil];
    }
    return 0;
}}
