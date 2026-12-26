#import <Foundation/Foundation.h>
#import <JavaScriptCore/JavaScriptCore.h>
#import "../shared/jsruntime/TLinkJSManifest.h"
#import "../shared/jsruntime/TLinkJSSources.h"
#include "../shared/jsruntime/TLinkJSContract.h"
#include <sys/stat.h>
#include <unistd.h>
#include <cstdio>
#include <cstdlib>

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
int main(){@autoreleasepool{
    size_t count=0;const auto contracts=TLinkJSSDK::Contracts(count);
    check(count>=61 && contracts[0].operation==TLinkJSSDK::Operation::RuntimeInfo,"native registry");
    NSError *error=nil;
    check(TLinkJSValidateManifestV2(validManifest(),&error),"valid v2 manifest");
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
        saveManifest(root,validManifest());text(root,@"main.js",@"module.exports = require('./lib/text.json').text;");
        text(root,@"lib/text.json",@"{\"text\":\"Tiếng Việt 👩🏽‍💻\"}");
        TLinkJSManifest *bundle=[TLinkJSManifest openBundle:root error:&error];
        check(bundle!=nil,"open descriptor-pinned bundle");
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
