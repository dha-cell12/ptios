#import <Foundation/Foundation.h>
#import <JavaScriptCore/JavaScriptCore.h>
#include "../shared/jsruntime/TLinkJSAppBindings.h"
#include "../shared/jsruntime/TLinkJSAppDarwin.h"
#include "../shared/TLinkAppQueriesDarwin.h"
#include "../shared/TLinkRootfullLicensePolicy.h"
#include "../shared/TLinkLicenseVerifier.h"
#include "../shared/jsruntime/TLinkJSSDKBootstrap.h"
#include <cassert>
#include <cstdio>
#include <stdexcept>
namespace A=TLinkJSSDK::App;
namespace Q=TLinkAppQueries;
static unsigned queries=0,infoQueries=0,licenseCalls=0,mode=0;
static bool licensed=true;
static bool infoLicensed=true;
static A::Code callerStop=A::Code::OK;
BOOL TLinkRootfullLicenseTaskAllowed(NSInteger task,NSString **error){assert(task==25||task==33);(void)error;++licenseCalls;return licensed&&(task==25||infoLicensed);}
BOOL TLinkLicenseFeatureAllowed(NSString *feature,NSString **error){assert([feature isEqual:@"automation"]);(void)error;++licenseCalls;return licensed;}
static void collect(void *,Q::RunningObservation &out,const std::function<bool()> &stop){
    ++queries;assert(TLinkCurrentNativeBudget());assert(!stop());
    if(mode==1)return;
    if(mode==2)@throw [NSException exceptionWithName:@"fixture" reason:@"provider" userInfo:nil];
    if(mode==3)throw std::runtime_error("fixture");
    if(mode==4){callerStop=A::Code::Cancelled;return;}
    if(mode==5){licensed=false;return;}
    for(int i=0;i<2;++i){
        Q::Running r;r.kind=Q::Kind::Application;r.before={i?"test.second":"test.fixture",12+i,100};r.after=r.before;
        r.executableName="Runner";r.registeredBefore=r.registeredAfter=r.observedBefore=r.observedAfter="/private/Fixture.app/Runner";
        assert(out.rows.add(r));
    }
}
TLinkAppQueryProvider TLinkDarwinAppQueryProvider(){TLinkAppQueryProvider provider;provider.runningSupport=Q::Support::Reported;provider.running=collect;return provider;}
namespace TLinkJSSDK { namespace App { namespace Darwin {
Code readInfo(const std::string &bundleId,Info &out,const std::function<bool()> &stop){
    ++infoQueries;if(stop())return Code::Cancelled;
    if(mode==2)@throw [NSException exceptionWithName:@"fixture" reason:@"metadata" userInfo:nil];
    if(mode==3)throw std::runtime_error("fixture");
    if(mode==4){callerStop=Code::Cancelled;return Code::OK;}
    if(mode==5){licensed=false;return Code::OK;}
    out.bundleId=bundleId;out.name={true,"Fixture"};out.shortVersion={true,"1.2"};return Code::OK;
}
}}}
// Generated from the current production registration blocks, not predecessors.
#include "SDKAppRootRegistration.inc"
#include "SDKAppTrollRegistration.inc"
static NSDictionary *query(const A::ProviderPtr &provider,id options=@{@"limit":@64}){
    return A::invoke(options,provider,[]{return callerStop;});
}
int main(){@autoreleasepool{
    assert(!queries&&!infoQueries&&!licenseCalls); // Static registration must never discover/probe apps.
    TLinkRegisterSDKAppRunningRoot();
    auto provider=A::nativeProvider("rootfull","native");assert(provider);
    NSDictionary *metadata=A::invokeInfo(@"test.fixture",provider,[]{return callerStop;});
    assert([metadata[@"ok"] boolValue]&&[metadata[@"value"][@"schema"] isEqual:@"app_info_v2"]&&infoQueries==1);
    assert(metadata[@"value"][@"bundleVersion"]==NSNull.null&&!metadata[@"raw"]&&!metadata[@"parts"]&&!metadata[@"value"][@"state"]);
    for(id bid in @[@1,@YES,@{},NSNull.null,@"../fixture",@"test..fixture",@"test.é"])
        assert([A::invokeInfo(bid,provider,[]{return callerStop;})[@"code"] isEqual:@"invalid_argument"]);
    assert(infoQueries==1);
    infoLicensed=false;assert([A::invokeInfo(@"test.fixture",provider,[]{return callerStop;})[@"code"] isEqual:@"license_required"]&&infoQueries==1);
    assert(provider->availability()==A::Code::OK);infoLicensed=true;
    {auto parent=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(5),32);TLinkNativeBudgetScope scope(parent);
        assert([A::invokeInfo(@"test.fixture",provider,[]{return callerStop;})[@"code"] isEqual:@"output_limit"]);assert(TLinkCurrentNativeBudget()==parent);}
    NSDictionary *reply=query(provider,@{@"limit":@1});
    assert([reply[@"ok"] boolValue]&&queries==1&&[reply[@"value"][@"items"] count]==1);
    assert([reply[@"value"][@"truncated"] boolValue]&&![reply[@"value"][@"complete"] boolValue]);
    assert(!reply[@"raw"]&&!reply[@"parts"]&&!reply[@"value"][@"items"][0][@"path"]);
    assert([reply[@"value"][@"items"][0][@"state"] isEqual:@"unknown"]);
    const unsigned before=queries;
    for(id options in @[@{},@{@"limit":@YES},@{@"limit":@1,@"raw":@25},@{@"limit":@65},@{@"limit":@1.5},
        @{@"limit":[NSDecimalNumber decimalNumberWithString:@"1.000000000000000001"]},NSNull.null])
        assert([query(provider,options)[@"code"] isEqual:@"invalid_argument"]);
    assert(queries==before);
    {auto parent=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(5),32);TLinkNativeBudgetScope scope(parent);
        assert([query(provider)[@"code"] isEqual:@"output_limit"]);assert(TLinkCurrentNativeBudget()==parent);}
    {auto parent=std::make_shared<TLinkNativeBudget>(nullptr,1,32768);TLinkNativeBudgetScope scope(parent);
        const unsigned old=queries;assert([query(provider)[@"code"] isEqual:@"timeout"]&&queries==old);}
    for(unsigned fault:{2u,3u,4u,5u}){
        mode=fault;callerStop=A::Code::OK;licensed=true;reply=query(provider);
        assert([reply[@"code"] isEqual:fault==4?@"cancelled":fault==5?@"license_required":@"backend_unavailable"]);
        assert(!Q::pending()&&!Q::bindingPending()&&!TLinkCurrentNativeBudget());
    }
    for(unsigned fault:{2u,3u,4u,5u}){
        mode=fault;callerStop=A::Code::OK;licensed=true;
        metadata=A::invokeInfo(@"test.fixture",provider,[]{return callerStop;});
        assert([metadata[@"code"] isEqual:fault==4?@"cancelled":fault==5?@"license_required":@"backend_unavailable"]);
        assert(!Q::pending()&&!Q::bindingPending()&&!TLinkCurrentNativeBudget());
    }
    licensed=true;callerStop=A::Code::OK;mode=1;reply=query(provider);
    assert([reply[@"ok"] boolValue]&&![reply[@"value"][@"complete"] boolValue]&&[reply[@"value"][@"items"] count]==0);
    TLinkRegisterSDKAppRunningRoot();assert([query(provider)[@"code"] isEqual:@"context_changed"]);
    NSString *root=[NSTemporaryDirectory() stringByAppendingPathComponent:NSUUID.UUID.UUIDString];
    @try{
        [[NSFileManager defaultManager] createDirectoryAtPath:root withIntermediateDirectories:YES attributes:nil error:nil];
        NSDictionary *manifest=@{@"name":@"App fixture",@"runtime":@"javascriptcore",@"apiVersion":@2,@"entry":@"main.js",
            @"coordinateSpace":@"native-pixels",@"execution":@"auto",@"profile":@"rich",@"requiredCapabilities":@[@"app.running",@"app.info"],@"optionalCapabilities":@[]};
        [[NSJSONSerialization dataWithJSONObject:manifest options:0 error:nil] writeToFile:[root stringByAppendingPathComponent:@"manifest.json"] atomically:YES];
        [@"this.reply=device.app.running({limit:1}); this.metadata=device.app.info('test.fixture'); this.invalid=device.app.running({limit:true});" writeToFile:[root stringByAppendingPathComponent:@"main.js"] atomically:YES encoding:NSUTF8StringEncoding error:nil];
        NSError *error=nil;TLinkJSManifest *bundle=[TLinkJSManifest openBundle:root error:&error];assert(bundle);
        for(NSString *platform in @[@"rootfull",@"trollstore"]){
            if([platform isEqual:@"rootfull"])TLinkRegisterSDKAppRunningRoot();else TLinkRegisterSDKAppRunningTroll();
            mode=0;licensed=true;const unsigned initial=queries,initialInfo=infoQueries;JSContext *context=[JSContext new];
            assert(TLinkJSSDKRun(context,bundle,platform,@"native",@"fixture",^NSString *{return nil;},
                ^(NSString *level,NSString *message){(void)level;(void)message;},^BOOL{return YES;}));
            assert([context[@"reply"][@"ok"] toBool]&&queries==initial+1&&[[context[@"invalid"][@"code"] toString] isEqual:@"invalid_argument"]);
            assert([context[@"metadata"][@"ok"] toBool]&&infoQueries==initialInfo+1&&[context[@"metadata"][@"value"][@"bundleVersion"] isNull]);
            JSValue *late=[context[@"device"][@"app"] invokeMethod:@"running" withArguments:@[]];
            assert([[late[@"code"] toString] isEqual:@"cancelled"]&&queries==initial+1);
            JSValue *lateInfo=[context[@"device"][@"app"] invokeMethod:@"info" withArguments:@[@"test.fixture"]];
            assert([[lateInfo[@"code"] toString] isEqual:@"cancelled"]&&infoQueries==initialInfo+1);
            if([platform isEqual:@"rootfull"]){
                infoLicensed=false;JSContext *infoDenied=[JSContext new];
                assert(!TLinkJSSDKRun(infoDenied,bundle,platform,@"native",@"info-denied",^NSString *{return nil;},
                    ^(NSString *level,NSString *message){(void)level;(void)message;},^BOOL{return YES;}));
                assert(infoDenied.exception&&[infoDenied[@"reply"] isUndefined]&&queries==initial+1&&infoQueries==initialInfo+1);infoLicensed=true;
            }
            licensed=false;JSContext *denied=[JSContext new];
            assert(!TLinkJSSDKRun(denied,bundle,platform,@"native",@"denied",^NSString *{return nil;},
                ^(NSString *level,NSString *message){(void)level;(void)message;},^BOOL{return YES;}));
            assert(denied.exception&&[denied[@"reply"] isUndefined]&&queries==initial+1);licensed=true;
        }
        TLinkRegisterSDKAppRunningRoot();const unsigned initial=queries;
        NSDictionary *feature=TLinkJSSDKCapabilities(@"rootfull",@"helper")[@"features"][@"app.running"];
        assert([feature[@"apiAvailable"] boolValue]&&![feature[@"backendAvailable"] boolValue]&&[feature[@"qualification"] isEqual:@"not_run"]);
        assert(![TLinkJSSDKCapabilities(@"rootfull",@"helper")[@"features"][@"app.info"][@"backendAvailable"] boolValue]);
        JSContext *helper=[JSContext new];
        assert(!TLinkJSSDKRun(helper,bundle,@"rootfull",@"helper",@"no-app-rpc",^NSString *{return nil;},
            ^(NSString *level,NSString *message){(void)level;(void)message;},^BOOL{return YES;}));
        assert(helper.exception&&[helper[@"reply"] isUndefined]&&queries==initial);
        [@"throw new Error('fixture');" writeToFile:[root stringByAppendingPathComponent:@"main.js"] atomically:YES encoding:NSUTF8StringEncoding error:nil];
        TLinkJSManifest *throwing=[TLinkJSManifest openBundle:root error:&error];assert(throwing);
        JSContext *failed=[JSContext new];
        assert(!TLinkJSSDKRun(failed,throwing,@"rootfull",@"native",@"entry-error",^NSString *{return nil;},
            ^(NSString *level,NSString *message){(void)level;(void)message;},^BOOL{return YES;}));
        assert(failed.exception&&queries==initial);
    }@finally{[[NSFileManager defaultManager] removeItemAtPath:root error:nil];}
    assert(!Q::pending()&&!Q::bindingPending()&&!TLinkCurrentNativeBudget());
    puts("SDK v2 app Foundation/JSCore and current Root/Troll registration fixtures PASS; helper unsupported, device unqualified.");
}return 0;}
