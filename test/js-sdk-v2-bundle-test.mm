#import <Foundation/Foundation.h>
#import <JavaScriptCore/JavaScriptCore.h>
#import "../shared/jsruntime/TLinkJSManifest.h"
#import "../shared/jsruntime/TLinkJSSDKBootstrap.h"
#import "../shared/jsruntime/TLinkJSBundleTemplate.h"
#import "../shared/jsruntime/TLinkJSSources.h"
#include "../shared/jsruntime/TLinkJSContract.h"
#include "../shared/jsruntime/TLinkJSSystemInfoBindings.h"
#include "../shared/TLinkNativeBudget.h"
#include <sys/stat.h>
#include <unistd.h>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <stdexcept>

static void check(bool value,const char *message){if(!value){fprintf(stderr,"FAIL: %s\n",message);std::abort();}}
static NSDictionary *validManifest(){return @{@"name":@"Fixture",@"runtime":@"javascriptcore",@"apiVersion":@2,
    @"entry":@"main.js",@"coordinateSpace":@"native-pixels",@"execution":@"auto",@"profile":@"core",
    @"requiredCapabilities":@[],@"optionalCapabilities":@[@"ocr.tesseract"]};}
static void put(NSString *root,NSString *path,NSData *data){
    NSString *target=[root stringByAppendingPathComponent:path];
    [[NSFileManager defaultManager] createDirectoryAtPath:target.stringByDeletingLastPathComponent withIntermediateDirectories:YES attributes:nil error:nil];
    check([data writeToFile:target atomically:YES],"write fixture");
}
static void text(NSString *root,NSString *path,NSString *source){put(root,path,[source dataUsingEncoding:NSUTF8StringEncoding]);}
static void saveManifest(NSString *root,NSDictionary *manifest){put(root,@"manifest.json",[NSJSONSerialization dataWithJSONObject:manifest options:0 error:nil]);}
static void systemInfoCases(){
    using namespace TLinkJSSDK::SystemInfo;
    Sample sample;sample.major=26;sample.logicalCPUs=8;sample.activeCPUs=6;
    sample.physicalMemoryBytes=std::numeric_limits<uint64_t>::max();
    unsigned reads=0,clockReads=0;uint64_t start=100,finish=101;NSString *stopped=nil;
    Reader reader=[&]{++reads;return sample;};Stop stop=[&]{return stopped;};
    Clock clock=[&]{return clockReads++?finish:start;};
    NSDictionary *result=invoke(@[],stop,reader,clock);
    check([result[@"ok"] boolValue]&&reads==1,"system.info one native reader call");
    check([result[@"value"][@"physicalMemoryBytes"] isEqual:@"18446744073709551615"],"uint64 bytes keep decimal precision");
    check(!result[@"raw"]&&!result[@"parts"]&&[result[@"value"] count]==8,"system.info closed result schema");
    check(![result[@"value"][@"atomic"] boolValue],"Foundation getters are non-atomic observations");
    check([NSJSONSerialization dataWithJSONObject:result options:0 error:nil].length<2048,"fixed bounded output");
    for(id arguments in @[@[@1],@{},NSNull.null])
        check([invoke(arguments,stop,reader,clock)[@"code"] isEqual:@"invalid_argument"],"native no-argument schema");
    check(reads==1,"invalid native arguments have no query");
    stopped=@"cancelled";
    check([invoke(@[],stop,reader,clock)[@"code"] isEqual:@"cancelled"]&&reads==1,"cancel before provider");
    stopped=@"timeout";
    check([invoke(@[],stop,reader,clock)[@"code"] isEqual:@"timeout"]&&reads==1,"parent timeout before provider");
    check([invoke(@[],Stop{},reader,clock)[@"code"] isEqual:@"cancelled"]&&reads==1,"missing owner callback fails closed");
    stopped=nil;clockReads=0;
    Reader cancelDuringRead=[&]{++reads;stopped=@"output_limit";return sample;};
    check([invoke(@[],stop,cancelDuringRead,clock)[@"code"] isEqual:@"output_limit"],"parent stop after read overrides data");
    stopped=nil;clockReads=0;finish=start+deadlineMs();
    check([invoke(@[],stop,reader,clock)[@"code"] isEqual:@"timeout"],"registry deadline boundary");
    clockReads=0;finish=start-1;
    check([invoke(@[],stop,reader,clock)[@"code"] isEqual:@"backend_unavailable"],"clock regression rejected");
    clockReads=0;finish=start+1;sample.activeCPUs=9;
    check([invoke(@[],stop,reader,clock)[@"code"] isEqual:@"backend_unavailable"],"invalid native fields rejected");
    Reader cppThrow=[]()->Sample{throw std::runtime_error("fixture");};clockReads=0;
    check([invoke(@[],stop,cppThrow,clock)[@"code"] isEqual:@"backend_unavailable"],"C++ provider exception");
    Reader objcThrow=[]()->Sample{@throw [NSException exceptionWithName:@"fixture" reason:@"read" userInfo:nil];};clockReads=0;
    check([invoke(@[],stop,objcThrow,clock)[@"code"] isEqual:@"backend_unavailable"],"Objective-C provider exception");
    check([invoke(@[],[]{return (NSString *)nil;})[@"ok"] boolValue],"actual Foundation metadata sampler");
}
int main(){@autoreleasepool{
    systemInfoCases();
    size_t count=0;const auto contracts=TLinkJSSDK::Contracts(count);
    check(count>=61 && contracts[0].operation==TLinkJSSDK::Operation::RuntimeInfo,"native registry");
    NSError *error=nil;
    check(TLinkJSValidateManifestV2(validManifest(),&error),"valid v2 manifest");
    check(TLinkJSValidateManifestV2(TLinkJSSDKTemplateManifest(@"Generated"),&error),"actual shared UI template schema");
    check([TLinkJSSDKTemplateManifest(@"Generated")[@"entry"] isEqual:TLinkJSSDKTemplateEntry()] && TLinkJSSDKTemplateSource().length,"UI entry is derived from one source");
    for(id version in @[@1,@3,@YES,@"2",NSNull.null,@2.5]){
        NSMutableDictionary *manifest=[validManifest() mutableCopy];manifest[@"apiVersion"]=version;
        check(!TLinkJSValidateManifestV2(manifest,&error),"strict version type/value");
    }
    for(NSString *entry in @[@"../main.js",@"/main.js",@"lib/../../main.js",@"main.raw",@"main.JS",@"lib\\main.js",@"a//main.js"]){
        NSMutableDictionary *manifest=[validManifest() mutableCopy];manifest[@"entry"]=entry;
        check(!TLinkJSValidateManifestV2(manifest,&error),"entry containment");
    }
    for(NSString *key in validManifest()){
        NSMutableDictionary *manifest=[validManifest() mutableCopy];[manifest removeObjectForKey:key];
        check(!TLinkJSValidateManifestV2(manifest,&error),"required manifest field");
    }
    for(NSString *key in @[@"helperRuntimeEnabled",@"allowAdminRPC",@"permissions",@"runtimeLocation"]){
        NSMutableDictionary *manifest=[validManifest() mutableCopy];manifest[key]=@YES;
        check(!TLinkJSValidateManifestV2(manifest,&error),"manifest cannot grant permissions");
    }
    for(NSArray *capabilities in @[@[@"screen.capture",@"screen.capture"],@[@"screen..capture"],@[@"screen/capture"],@[@1]]){
        NSMutableDictionary *manifest=[validManifest() mutableCopy];manifest[@"requiredCapabilities"]=capabilities;
        check(!TLinkJSValidateManifestV2(manifest,&error),"invalid capability list");
    }
    NSMutableDictionary *overlap=[validManifest() mutableCopy];overlap[@"requiredCapabilities"]=@[@"ocr.tesseract"];
    check(!TLinkJSValidateManifestV2(overlap,&error),"capability overlap");

    NSString *root=[NSTemporaryDirectory() stringByAppendingPathComponent:NSUUID.UUID.UUIDString];
    NSString *outside=[root stringByAppendingString:@"-outside"];
    @try{
        NSString *scoped=[root stringByAppendingPathComponent:@"projects/Demo.tl"];
        saveManifest(scoped,validManifest());text(scoped,@"main.js",@"module.exports = 1;");
        check([TLinkJSManifest openBundle:scoped underRoot:root error:&error]!=nil,"descriptor admission under trusted root");
        check(![TLinkJSManifest openBundle:scoped underRoot:[root stringByAppendingString:@"-sibling"] error:&error],"scripts root prefix boundary");
        check(![TLinkJSManifest openBundle:[root stringByAppendingPathComponent:@"projects/../projects/Demo.tl"] underRoot:root error:&error],"project traversal refused");
        NSString *alias=[root stringByAppendingPathComponent:@"alias"];
        check(symlink([root stringByAppendingPathComponent:@"projects"].fileSystemRepresentation,alias.fileSystemRepresentation)==0,"project symlink fixture");
        check(![TLinkJSManifest openBundle:[alias stringByAppendingPathComponent:@"Demo.tl"] underRoot:root error:&error],"project ancestor symlink refused");
        for(NSArray *identity in @[@[@"rootfull",@"native"],@[@"rootfull",@"helper"],@[@"trollstore",@"native"]]){
            NSString *project=[root stringByAppendingPathComponent:[NSString stringWithFormat:@"%@-%@.tl",identity[0],identity[1]]];
            NSMutableDictionary *manifest=[validManifest() mutableCopy];manifest[@"requiredCapabilities"]=@[@"runtime.info",@"module.require",@"sleep",@"system.info",@"wait.until"];
            saveManifest(project,manifest);
            text(project,@"main.js",@"this.fixtureInfo=device.runtime.info().value; this.fixtureSleep=device.sleep(1); this.fixtureSystem=device.system.info(); this.invalidSystem=device.system.info({}); this.fixtureWait=device.wait.until(function(attempt){return attempt===3;},{timeoutMs:1000,intervalMs:1}); this.zeroWait=device.wait.until(function(){return false;},{timeoutMs:0}); var marker={bug:true}; try{device.wait.until(function(){throw marker;});}catch(e){this.predicateError=(e===marker);} this.afterError=device.wait.until(function(){return true;},{timeoutMs:0}); console.log('Unicode',require('./unicode.json').text,{n:2});");
            text(project,@"unicode.json",@"{\"text\":\"Tiếng Việt 👩🏽‍💻\"}");
            TLinkJSManifest *fixture=[TLinkJSManifest openBundle:project underRoot:root error:&error];
            check(fixture!=nil,"matrix project admission");
            JSContext *ctx=[[JSContext alloc] init];
            __block NSUInteger logCount=0;
            BOOL success=TLinkJSSDKRun(ctx,fixture,identity[0],identity[1],@"fixture",^NSString *{return nil;},
                ^(NSString *level,NSString *message){(void)level;check([message containsString:@"Tiếng Việt"],"shared Unicode console");++logCount;},^BOOL{return YES;});
            check(success && !ctx.exception && logCount==1,"actual Foundation/JSC shared installer matrix");
            check([[ctx[@"fixtureInfo"][@"runtime"] toString] isEqual:identity[0]],"matrix runtime identity");
            check([ctx[@"fixtureSleep"][@"ok"] toBool] && [ctx[@"fixtureSleep"][@"value"][@"requestedMs"] toInt32]==1,"native millisecond sleep");
            check([ctx[@"fixtureSystem"][@"ok"] toBool]&&[[ctx[@"fixtureSystem"][@"value"][@"schema"] toString] isEqual:@"system_info_v2"],"actual JSCore system.info matrix");
            check([[ctx[@"invalidSystem"][@"code"] toString] isEqual:@"invalid_argument"],"JSCore rejects arguments before query");
            check([ctx[@"fixtureWait"][@"ok"] toBool]&&[ctx[@"fixtureWait"][@"value"][@"attempts"] toInt32]==3,"actual native monotonic wait and millisecond polling");
            check([[ctx[@"zeroWait"][@"code"] toString] isEqual:@"timeout"]&&[ctx[@"zeroWait"][@"value"][@"attempts"] toInt32]==1,"zero timeout probes once");
            check([ctx[@"predicateError"] toBool]&&[ctx[@"afterError"][@"ok"] toBool],"predicate exception identity propagates and wait scope unwinds");
            JSValue *latePredicate=[ctx evaluateScript:@"(function(){this.lateProbed=true;return true;})"];
            JSValue *lateWait=[ctx[@"device"][@"wait"] invokeMethod:@"until" withArguments:@[latePredicate]];
            check([[lateWait[@"code"] toString] isEqual:@"cancelled"]&&[ctx[@"lateProbed"] isUndefined],"wait late callback never invokes predicate");
            JSValue *lateSystem=[ctx[@"device"][@"system"] invokeMethod:@"info" withArguments:@[]];
            check([[lateSystem[@"code"] toString] isEqual:@"cancelled"],"system.info closes at run terminal");
            for(NSString *name in @[@"manifest",@"sleep",@"include",@"TLinkauto",@"vpnconf",@"_tlinkautoLog",@"__TLinkJSArguments"])
                check([ctx[name] isUndefined],"no legacy/private globals in v2 context");
            NSDictionary *caps=TLinkJSSDKCapabilities(identity[0],identity[1]);
            check([caps[@"features"][@"system.info"][@"authorized"] boolValue]&&
                [caps[@"features"][@"system.info"][@"qualification"] isEqual:@"not_run"],"local metadata availability does not imply device qualification");
            check(![caps[@"features"][@"screen.capture"][@"apiAvailable"] boolValue],"unmigrated capture not advertised");
            check(![caps[@"features"][@"runtime.stop.hard"][@"backendAvailable"] boolValue],"hard-stop not falsely qualified");
            check([caps[@"features"][@"wait.until"][@"backendAvailable"] boolValue]&&
                [caps[@"features"][@"wait.until"][@"qualification"] isEqual:@"not_run"],"shared wait support is independent of physical qualification");
            JSContext *cancelContext=[[JSContext alloc] init];
            __block BOOL entryCompleted=NO;
            BOOL cancelled=TLinkJSSDKRun(cancelContext,fixture,identity[0],identity[1],@"late-cancel",^NSString *{
                return entryCompleted?@"cancelled":nil;
            },^(NSString *level,NSString *message){(void)level;(void)message;entryCompleted=YES;},^BOOL{return YES;});
            check(!cancelled && entryCompleted && !cancelContext.exception,"stop after entry is failure without a JS exception");
        }
        NSString *budgetProject=[root stringByAppendingPathComponent:@"wait-budget.tl"];
        NSMutableDictionary *waitManifest=[validManifest() mutableCopy];waitManifest[@"requiredCapabilities"]=@[@"wait.until"];
        saveManifest(budgetProject,waitManifest);
        text(budgetProject,@"main.js",@"this.entered=true; this.waitResult=device.wait.until(function(){console.log('cancel-parent');return true;});");
        TLinkJSManifest *budgetBundle=[TLinkJSManifest openBundle:budgetProject error:&error];check(budgetBundle!=nil,"wait budget bundle");
        {auto budget=std::make_shared<TLinkNativeBudget>(nullptr,1,2048);TLinkNativeBudgetScope scope(budget);JSContext *expired=[JSContext new];
            check(!TLinkJSSDKRun(expired,budgetBundle,@"rootfull",@"native",@"expired-wait",^NSString *{return nil;},
                ^(NSString *level,NSString *message){(void)level;(void)message;},^BOOL{return YES;}),"inherited timeout refuses wait run");
            check(expired.exception&&[expired[@"entered"] isUndefined],"expired native budget fails before entry");}
        {auto cancellation=std::make_shared<TLinkNativeCancellation>();
            auto budget=std::make_shared<TLinkNativeBudget>(cancellation,TLinkNativeDeadline(5),2048);TLinkNativeBudgetScope scope(budget);
            JSContext *cancelled=[JSContext new];
            check(!TLinkJSSDKRun(cancelled,budgetBundle,@"rootfull",@"helper",@"cancelled-wait",^NSString *{return nil;},
                ^(NSString *level,NSString *message){(void)level;(void)message;cancellation->cancel();},^BOOL{return YES;}),"inherited native cancellation refuses run completion");
            check(!cancelled.exception&&[[cancelled[@"waitResult"][@"code"] toString] isEqual:@"cancelled"],"cancellation after predicate overrides its true result");}
        check(!TLinkCurrentNativeBudget(),"native wait polling restores caller scope");
        NSMutableDictionary *missing=[validManifest() mutableCopy];missing[@"requiredCapabilities"]=@[@"screen.capture"];
        check(!TLinkJSSDKPreflight(missing,@"rootfull",@"native",&error),"required capability rejected natively");
        check([error.userInfo[@"code"] isEqual:@"unsupported"],"typed native preflight error");
        NSMutableDictionary *helperManifest=[validManifest() mutableCopy];helperManifest[@"execution"]=@"helper";
        check(!TLinkJSSDKPreflight(helperManifest,@"trollstore",@"native",&error),"TrollStore cannot escalate to helper");
        check(TLinkJSSDKPreflight(helperManifest,@"rootfull",@"helper",&error),"helper execution preflight does not grant native policy");
        saveManifest(root,validManifest());text(root,@"main.js",@"module.exports = require('./lib/text.json').text;");
        text(root,@"lib/text.json",@"{\"text\":\"Tiếng Việt 👩🏽‍💻\"}");
        TLinkJSManifest *bundle=[TLinkJSManifest openBundle:root error:&error];
        check(bundle!=nil,"open descriptor-pinned bundle");
        check(bundle.infoMetadata.count==0,"optional plist metadata snapshot");
        check([bundle.manifest[@"apiVersion"] isEqual:@2] && bundle.entrySource.length,"entry snapshot");
        NSString *entrySnapshot=bundle.entrySource;
        text(root,@"main.js",@"throw new Error('replacement must not run');");
        check([[[bundle moduleAtRelativePath:@"main.js"] objectForKey:@"source"] isEqual:entrySnapshot],"entry source cannot be reopened after validation");
        check([[bundle moduleAtRelativePath:@"lib/text.json"][@"ok"] boolValue],"JSON module");
        for(NSString *path in @[@"../outside.js",@"/main.js",@"lib/../main.js",@"main.py",@"lib\\text.json"])
            check(![[bundle moduleAtRelativePath:path][@"ok"] boolValue],"module path rejection");

        // Test the production ES5 loader in actual Apple JSCore. These are
        // component contexts, not claims about any of the three device runners.
        JSContext *context=[[JSContext alloc] init];
        JSValue *factory=[context evaluateScript:TLinkJSModuleLoaderSource()];
        JSValue *reader=[JSValue valueWithObject:^NSDictionary *(NSString *path){return [bundle moduleAtRelativePath:path];} inContext:context];
        JSValue *loader=[factory callWithArguments:@[reader,bundle.manifest[@"entry"],@{}]];
        NSString *value=[[loader invokeMethod:@"run" withArguments:@[]] toString];
        check(!context.exception && [value isEqual:@"Tiếng Việt 👩🏽‍💻"],"actual JSCore module/JSON/Unicode");

        put(root,@"too-large.js",[NSMutableData dataWithLength:512*1024+1]);
        check([[bundle moduleAtRelativePath:@"too-large.js"][@"code"] isEqual:@"output_limit"],"bounded file read");
        const uint8_t malformed[]={0xc3,0x28};put(root,@"invalid.js",[NSData dataWithBytes:malformed length:2]);
        check(![[bundle moduleAtRelativePath:@"invalid.js"][@"ok"] boolValue],"strict UTF-8");
        text(root,@"duplicate.json",@"{\"key\":1,\"k\\u0065y\":2}");
        check(![[bundle moduleAtRelativePath:@"duplicate.json"][@"ok"] boolValue],"decoded duplicate JSON keys");
        text(root,@"malformed.json",@"{not JSON}");
        check(![[bundle moduleAtRelativePath:@"malformed.json"][@"ok"] boolValue],"malformed JSON module");
        text(outside,@"secret.js",@"module.exports='outside';");
        check(symlink(outside.fileSystemRepresentation,[root stringByAppendingPathComponent:@"escape"].fileSystemRepresentation)==0,"symlink fixture");
        check(![[bundle moduleAtRelativePath:@"escape/secret.js"][@"ok"] boolValue],"intermediate symlink refused");
        check(symlink([outside stringByAppendingPathComponent:@"secret.js"].fileSystemRepresentation,[root stringByAppendingPathComponent:@"link.js"].fileSystemRepresentation)==0,"file symlink fixture");
        check(![[bundle moduleAtRelativePath:@"link.js"][@"ok"] boolValue],"leaf symlink refused");
        check(mkfifo([root stringByAppendingPathComponent:@"fifo.js"].fileSystemRepresentation,0600)==0,"FIFO fixture");
        check(![[bundle moduleAtRelativePath:@"fifo.js"][@"ok"] boolValue],"nonblocking FIFO rejection");
        [@{@"Entry":@"other.js"} writeToFile:[root stringByAppendingPathComponent:@"info.plist"] atomically:YES];
        check(![TLinkJSManifest openBundle:root error:&error],"metadata entry mismatch");
        [[NSFileManager defaultManager] removeItemAtPath:[root stringByAppendingPathComponent:@"info.plist"] error:nil];
        NSString *json=[[NSString alloc] initWithData:[NSJSONSerialization dataWithJSONObject:validManifest() options:0 error:nil] encoding:NSUTF8StringEncoding];
        text(root,@"manifest.json",[json stringByReplacingCharactersInRange:NSMakeRange(0,1) withString:@"{\"apiVersion\":1,"]);
        check(![TLinkJSManifest openBundle:root error:&error],"duplicate manifest keys");
        text(root,@"manifest.json",@"{malformed}");
        check(![TLinkJSManifest openBundle:root error:&error],"malformed manifest cannot fall back to main.js");
        [[NSFileManager defaultManager] removeItemAtPath:[root stringByAppendingPathComponent:@"manifest.json"] error:nil];
        check(![TLinkJSManifest openBundle:root error:&error],"missing manifest cannot fall back");
    }@finally{
        [[NSFileManager defaultManager] removeItemAtPath:root error:nil];
        [[NSFileManager defaultManager] removeItemAtPath:outside error:nil];
    }
    puts("SDK v2 Apple Foundation/JSCore component checks PASS; device runners NOT qualified.");
}return 0;}
