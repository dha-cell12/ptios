#import <Foundation/Foundation.h>
#import <JavaScriptCore/JavaScriptCore.h>
#include "../shared/jsruntime/TLinkJSSDKBootstrap.h"
#include "../shared/jsruntime/TLinkJSContract.h"
#include <cassert>
#include <cstdio>

static NSString *child(NSString *root,NSString *name){return [root stringByAppendingPathComponent:name];}
static NSDictionary *manifest(NSString *execution,NSArray *required,NSArray *optional){
    return @{@"name":@"SDK v2 unavailable capability fixture",@"runtime":@"javascriptcore",@"apiVersion":@2,
        @"entry":@"main.js",@"coordinateSpace":@"native-pixels",@"execution":execution,@"profile":@"rich",
        @"requiredCapabilities":required,@"optionalCapabilities":optional};
}
static void targetManifest(){
    NSMutableDictionary *value=[manifest(@"native",@[@"ui.find"],@[]) mutableCopy];
    value[@"uiTargets"]=@[@"example.one",@"example.two"];
    assert(TLinkJSValidateManifestV2(value,nullptr));
    value[@"uiPublicKeypadTargets"]=@[@"example.one"];
    assert(TLinkJSValidateManifestV2(value,nullptr));
    for(id invalid in @[@[],@[@"example.three"],@[@"example.one",@"example.one"],@[@YES],@"example.one"]){
        value[@"uiPublicKeypadTargets"]=invalid;
        assert(!TLinkJSValidateManifestV2(value,nullptr));
    }
    [value removeObjectForKey:@"uiPublicKeypadTargets"];
    for(id invalid in @[@[],@[@"example.one",@"example.one"],@[@"*"],@[@"com.apple.springboard"],@[@"example.one\n"],@[@YES],@"example.one"]){
        value[@"uiTargets"]=invalid;
        assert(!TLinkJSValidateManifestV2(value,nullptr));
    }
}
static TLinkJSManifest *project(NSString *root,NSDictionary *value,NSData *main,NSData *spec){
    NSString *path=child(root,[NSUUID.UUID.UUIDString stringByAppendingString:@".tl"]);
    NSFileManager *fm=[NSFileManager defaultManager];
    assert([fm createDirectoryAtPath:path withIntermediateDirectories:NO attributes:nil error:nullptr]);
    NSData *encoded=[NSJSONSerialization dataWithJSONObject:value options:0 error:nullptr];assert(encoded);
    assert([encoded writeToFile:child(path,@"manifest.json") atomically:YES]);
    assert([main writeToFile:child(path,@"main.js") atomically:YES]);
    assert([spec writeToFile:child(path,@"blocked.json") atomically:YES]);
    TLinkJSManifest *bundle=[TLinkJSManifest openBundle:path underRoot:root error:nullptr];assert(bundle);
    return bundle;
}
static BOOL execute(JSContext *ctx,TLinkJSManifest *bundle,NSString *platform,NSString *execution,NSMutableArray *logs){
    return TLinkJSSDKRun(ctx,bundle,platform,execution,@"blocked-fixture",^NSString *{return nil;},
        ^(NSString *level,NSString *message){(void)level;[logs addObject:message];},^BOOL{return YES;});
}
static void checkFeature(NSDictionary *feature,NSString *name,NSDictionary *readiness){
    if(!feature||![feature[@"apiAvailable"] isEqual:@NO]||![feature[@"backendAvailable"] isEqual:@NO]||
        ![feature[@"authorized"] isEqual:@NO]||![feature[@"qualification"] isEqual:@"not_run"]||
        ![feature[@"reason"] isEqual:@"provider_not_migrated"]||![feature[@"authorizationCode"] isEqual:@"permission_denied"]||![feature[@"readiness"] isEqual:readiness]){
        fprintf(stderr,"Unexpected native feature state for %s\n",name.UTF8String);assert(false);
    }
}
static void requiredRefusal(NSString *root,NSString *platform,NSString *execution,NSArray *required,
    NSString *blocked,NSData *main,NSData *spec){
    TLinkJSManifest *bundle=project(root,manifest(execution,required,@[]),main,spec);
    NSError *error=nil;
    assert(!TLinkJSSDKPreflight(bundle.manifest,platform,execution,&error));
    assert(error&&[error.userInfo[@"code"] isEqual:@"unsupported"]&&[error.localizedDescription containsString:blocked]);
    JSContext *ctx=[JSContext new];NSMutableArray *logs=[NSMutableArray array];
    assert(!execute(ctx,bundle,platform,execution,logs));
    assert(ctx.exception&&[[ctx.exception toString] containsString:blocked]&&logs.count==0);
    // Native preflight follows descriptor/manifest admission, but rejects
    // before host/bootstrap/user entry execution. No module code ran.
    assert(ctx[@"blockedProbeStarted"].isUndefined&&ctx[@"blockedProbe"].isUndefined&&ctx[@"device"].isUndefined);
}
int main(int argc,char **argv){@autoreleasepool{
        targetManifest();
    assert(argc==3);
    NSData *main=[NSData dataWithContentsOfFile:[NSString stringWithUTF8String:argv[1]]];
    NSData *spec=[NSData dataWithContentsOfFile:[NSString stringWithUTF8String:argv[2]]];assert(main&&spec);
    NSDictionary *data=[NSJSONSerialization JSONObjectWithData:spec options:0 error:nullptr];assert([data isKindOfClass:NSDictionary.class]);
    NSArray *rows=data[@"blocked"],*base=data[@"base"];NSString *unknown=data[@"unknown"],*hard=data[@"hardStop"];
    assert(rows.count==8&&base.count==6&&unknown.length&&[hard isEqual:@"runtime.stop.hard"]);
    NSMutableArray *names=[NSMutableArray array];
    size_t count=0;const auto contracts=TLinkJSSDK::Contracts(count);
    for(NSDictionary *row in rows){
        NSString *name=row[@"capability"];BOOL found=NO;
        for(size_t i=0;i<count;++i){
            if(static_cast<uint16_t>(contracts[i].operation)!=[row[@"id"] unsignedIntValue])continue;
            assert([name isEqual:[NSString stringWithUTF8String:contracts[i].name]]&&
                [name isEqual:[NSString stringWithUTF8String:contracts[i].capability]]);found=YES;break;
        }
        assert(found&&name.length);[names addObject:name];
    }
    assert([NSSet setWithArray:names].count==rows.count);
    NSArray *wired=data[@"wiredUnavailable"];NSMutableArray *wiredNames=[NSMutableArray array];
    assert(wired.count==6&&count==68&&count-names.count==60);
    for(NSDictionary *row in wired){
        NSString *name=row[@"capability"];BOOL found=NO;
        for(size_t i=0;i<count;++i)if(static_cast<uint16_t>(contracts[i].operation)==[row[@"id"] unsignedIntValue]){
            assert([name isEqual:[NSString stringWithUTF8String:contracts[i].name]]&&
                [name isEqual:[NSString stringWithUTF8String:contracts[i].capability]]);found=YES;break;
        }
        assert(found);[wiredNames addObject:name];
    }
    assert(([wiredNames isEqual:@[@"feedback.toast",@"feedback.alert",@"feedback.dialog",@"app.open",@"touch.zoom",@"app.canHandleURL"]]));
    NSArray *requested=[[names arrayByAddingObjectsFromArray:wiredNames] arrayByAddingObject:hard];
    assert([NSSet setWithArray:requested].count==15);
    NSString *root=child(NSTemporaryDirectory(),[NSString stringWithFormat:@"ptios-unavailable-v2-%@",NSUUID.UUID.UUIDString]);
    NSFileManager *fm=[NSFileManager defaultManager];
    assert([fm createDirectoryAtPath:root withIntermediateDirectories:NO attributes:nil error:nullptr]);
    root=[root stringByResolvingSymlinksInPath];
    unsigned refused=0,runs=0,waitRefusals=0;
    @try{
        for(NSArray *identity in @[@[@"rootfull",@"native"],@[@"rootfull",@"helper"],@[@"trollstore",@"native"]]){
            NSString *platform=identity[0],*execution=identity[1];
            NSDictionary *snapshot=TLinkJSSDKCapabilities(platform,execution);assert([snapshot[@"contractVersion"] isEqual:@2]);
            assert([snapshot[@"runtime"] isEqual:platform]&&[snapshot[@"execution"] isEqual:execution]);
            NSDictionary *features=snapshot[@"features"];
            for(NSDictionary *row in rows){
                NSString *name=row[@"capability"];
                checkFeature(features[name],name,row[@"readiness"]);
                requiredRefusal(root,platform,execution,[base arrayByAddingObject:name],name,main,spec);++refused;
            }
            NSString *identityKey=[NSString stringWithFormat:@"%@/%@",platform,execution];
            for(NSDictionary *row in wired){
                NSString *name=row[@"capability"];NSDictionary *feature=features[name];
                assert(feature&&[feature[@"apiAvailable"] isEqual:@YES]&&[feature[@"backendAvailable"] isEqual:@NO]&&
                    [feature[@"authorized"] isEqual:@NO]&&[feature[@"qualification"] isEqual:@"not_run"]&&
                    [feature[@"reason"] isEqual:row[@"reasons"][identityKey]]);
                requiredRefusal(root,platform,execution,[base arrayByAddingObject:name],name,main,spec);++refused;
            }
            NSDictionary *watchdog=features[hard];
            assert(watchdog&&[watchdog[@"apiAvailable"] isEqual:@NO]&&[watchdog[@"backendAvailable"] isEqual:@NO]&&
                [watchdog[@"authorized"] isEqual:@NO]&&[watchdog[@"qualification"] isEqual:@"not_run"]&&
                [watchdog[@"reason"] isEqual:@"actual_runner_watchdog_not_qualified"]);
            requiredRefusal(root,platform,execution,[base arrayByAddingObject:hard],hard,main,spec);++refused;
            requiredRefusal(root,platform,execution,[base arrayByAddingObjectsFromArray:requested],names.firstObject,main,spec);++refused;
            requiredRefusal(root,platform,execution,[base arrayByAddingObject:unknown],unknown,main,spec);++refused;
            for(NSArray *optional in @[@[],requested]){
                TLinkJSManifest *bundle=project(root,manifest(execution,base,optional),main,spec);
                NSError *error=nil;assert(TLinkJSSDKPreflight(bundle.manifest,platform,execution,&error)&&!error);
                JSContext *ctx=[JSContext new];NSMutableArray *logs=[NSMutableArray array];
                const BOOL ok=execute(ctx,bundle,platform,execution,logs);
                if(!ok)fprintf(stderr,"Unavailable fixture %s/%s: %s\n",platform.UTF8String,execution.UTF8String,([ctx.exception toString].UTF8String?:"<no JS exception>"));
                assert(ok&&!ctx.exception&&logs.count==0&&[ctx[@"blockedProbeStarted"] toBool]);
                NSDictionary *result=[ctx[@"blockedProbe"] toDictionary];assert(result);
                assert([result[@"schema"] isEqual:@"sdk_v2_unavailable_component_fixture_v1"]&&[result[@"blockedCount"] isEqual:@8]&&
                    [result[@"blocked"] isEqual:names]&&[result[@"waitRefusals"] isEqual:@15]&&[result[@"sharedWaitControl"] isEqual:@YES]&&[result[@"hardStopBlocked"] isEqual:@YES]&&[result[@"wiredUnavailable"] isEqual:wiredNames]&&
                    [result[@"componentOnly"] isEqual:@YES]&&[result[@"device_verified"] isEqual:@NO]&&[result[@"qualification_complete"] isEqual:@NO]);
                waitRefusals+=[result[@"waitRefusals"] unsignedIntValue];++runs;
            }
        }
        assert(refused==51&&runs==6&&waitRefusals==90);
    }@finally{[fm removeItemAtPath:root error:nullptr];}
    printf("S5i Apple Foundation/JavaScriptCore component: %u required preflight refusals, %u optional/undeclared runs, %u unsupported wait refusals, no device qualification.\n",refused,runs,waitRefusals);
}}
